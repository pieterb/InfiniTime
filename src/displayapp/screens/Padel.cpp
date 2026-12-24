#include "displayapp/screens/Padel.h"
#include "displayapp/DisplayApp.h"
#include "displayapp/InfiniTimeTheme.h"

#include <cstdio>

using namespace Pinetime::Applications::Screens;

namespace {
  // Static, so the match and the settings survive closing the app; lost when the watch restarts.
  PadelMatch match;
  bool dimScreen = true;

  void ZoneEventHandler(lv_obj_t* obj, lv_event_t event) {
    if (event == LV_EVENT_CLICKED) {
      static_cast<Padel*>(obj->user_data)->OnZoneClicked(obj);
    }
  }

  void DimSwitchEventHandler(lv_obj_t* obj, lv_event_t event) {
    if (event == LV_EVENT_VALUE_CHANGED) {
      static_cast<Padel*>(obj->user_data)->OnDimSwitchChanged();
    }
  }

  void BacklightTaskCallback(lv_task_t* task) {
    static_cast<Padel*>(task->user_data)->ShutOffBacklightIfIdle();
  }
}

void PadelScore::Point(Side side) {
  if (matchOver) {
    return;
  }
  const uint8_t s = Index(side);
  const uint8_t o = 1 - s;
  points[s]++;
  const uint8_t needed = tiebreak ? 7 : 4;
  if (points[s] >= needed && points[s] >= points[o] + 2) {
    WinGame(s);
  }
}

void PadelScore::WinGame(uint8_t winner) {
  const uint8_t o = 1 - winner;
  points = {};
  games[winner]++;
  if (tiebreak || (games[winner] >= 6 && games[winner] >= games[o] + 2)) {
    WinSet(winner);
  } else if (games[winner] == 6 && games[o] == 6) {
    tiebreak = true;
  }
}

void PadelScore::WinSet(uint8_t winner) {
  games = {};
  tiebreak = false;
  sets[winner]++;
  if (sets[winner] == setsToWin) {
    matchOver = true;
  }
}

void PadelScore::FormatGame(char* buffer, size_t size) const {
  if (tiebreak) {
    snprintf(buffer, size, "%u-%u", points[0], points[1]);
    return;
  }
  if (points[0] >= 3 && points[1] >= 3) {
    if (points[0] == points[1]) {
      snprintf(buffer, size, "40-40");
    } else {
      snprintf(buffer, size, points[0] > points[1] ? "AD-40" : "40-AD");
    }
    return;
  }
  static constexpr const char* names[] = {"0", "15", "30", "40"};
  snprintf(buffer, size, "%s-%s", names[points[0]], names[points[1]]);
}

void PadelMatch::Point(PadelScore::Side side) {
  if (Score().MatchOver()) {
    return;
  }
  const uint8_t next = (current + 1) % size;
  scores[next] = scores[current];
  scores[next].Point(side);
  current = next;
  if (levels < size - 1) {
    levels++;
  }
}

bool PadelMatch::Undo() {
  if (levels == 0) {
    return false;
  }
  current = (current + size - 1) % size;
  levels--;
  return true;
}

Padel::Padel(DisplayApp* app,
             System::SystemTask& systemTask,
             Controllers::Settings& settingsController,
             Controllers::BrightnessController& brightnessController)
  : app {app}, settingsController {settingsController}, brightnessController {brightnessController}, wakeLock(systemTask) {
  setsLabel = lv_label_create(lv_scr_act(), nullptr);
  lv_obj_set_style_local_text_font(setsLabel, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, &jetbrains_mono_42);
  lv_obj_set_style_local_text_color(setsLabel, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, Colors::orange);

  gamesLabel = lv_label_create(lv_scr_act(), nullptr);
  lv_obj_set_style_local_text_font(gamesLabel, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, &jetbrains_mono_42);

  gameLabel = lv_label_create(lv_scr_act(), nullptr);
  lv_obj_set_style_local_text_font(gameLabel, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, &jetbrains_mono_76);

  // The side is taken from where LVGL saw the tap: DisplayApp passes a Tap gesture to
  // the screen before the touch position, so OnTouchEvent(x, y) can be a touch behind.
  // Each zone is 45% of the screen wide; the 10% strip between them ignores taps.
  const lv_coord_t zoneWidth = LV_HOR_RES * 45 / 100;
  auto createZone = [this, zoneWidth](lv_coord_t x) {
    lv_obj_t* zone = lv_obj_create(lv_scr_act(), nullptr);
    lv_obj_reset_style_list(zone, LV_OBJ_PART_MAIN); // no theme style: invisible
    lv_obj_set_size(zone, zoneWidth, LV_VER_RES);
    lv_obj_set_pos(zone, x, 0);
    zone->user_data = this;
    lv_obj_set_event_cb(zone, ZoneEventHandler);
    return zone;
  };
  weZone = createZone(0);
  theyZone = createZone(LV_HOR_RES - zoneWidth);

  // Created last, so it lies on top of the zones and takes their taps while shown.
  settingsPage = lv_obj_create(lv_scr_act(), nullptr);
  lv_obj_reset_style_list(settingsPage, LV_OBJ_PART_MAIN);
  lv_obj_set_style_local_bg_color(settingsPage, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, LV_COLOR_BLACK);
  lv_obj_set_style_local_bg_opa(settingsPage, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, LV_OPA_COVER);
  lv_obj_set_size(settingsPage, LV_HOR_RES, LV_VER_RES);

  lv_obj_t* title = lv_label_create(settingsPage, nullptr);
  lv_label_set_text_static(title, "Settings");
  lv_obj_set_style_local_text_color(title, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, Colors::orange);
  lv_obj_align(title, nullptr, LV_ALIGN_IN_TOP_MID, 0, 15);

  lv_obj_t* dimLabel = lv_label_create(settingsPage, nullptr);
  lv_label_set_text_static(dimLabel, "Dim screen");
  lv_obj_align(dimLabel, nullptr, LV_ALIGN_IN_LEFT_MID, 10, -40);

  dimSwitch = lv_switch_create(settingsPage, nullptr);
  lv_obj_set_size(dimSwitch, 70, 40);
  lv_obj_align(dimSwitch, nullptr, LV_ALIGN_IN_RIGHT_MID, -10, -40);
  if (dimScreen) {
    lv_switch_on(dimSwitch, LV_ANIM_OFF);
  } else {
    lv_switch_off(dimSwitch, LV_ANIM_OFF);
  }
  dimSwitch->user_data = this;
  lv_obj_set_event_cb(dimSwitch, DimSwitchEventHandler);

  lv_obj_set_hidden(settingsPage, true);
  wakeLock.Lock();
  Refresh();

  backlightTask = lv_task_create(BacklightTaskCallback, 100, LV_TASK_PRIO_MID, this);
}

Padel::~Padel() {
  lv_task_del(backlightTask);
  SetBacklightOff(false);
  lv_obj_clean(lv_scr_act());
}

// Slides the settings page in from below or out downwards, as ScreenList does with its pages:
// the page covers the whole screen, so hiding or showing it redraws all of it, which the
// full refresh animates. Only the score keeps the watch awake: the settings page sleeps like
// any other screen.
void Padel::ShowSettings(bool show) {
  app->SetFullRefresh(show ? DisplayApp::FullRefreshDirections::Up : DisplayApp::FullRefreshDirections::Down);
  lv_obj_set_hidden(settingsPage, !show);
  if (show) {
    wakeLock.Release();
  } else {
    wakeLock.Lock();
  }
}

void Padel::OnDimSwitchChanged() {
  dimScreen = lv_switch_get_state(dimSwitch);
}

// On the score, with "dim screen" on. The timeout is compared as DisplayApp does when it decides
// to sleep. Touches and button presses turn the backlight back on.
void Padel::ShutOffBacklightIfIdle() {
  if (dimScreen && lv_obj_get_hidden(settingsPage) &&
      lv_disp_get_inactive_time(nullptr) >= pdMS_TO_TICKS(settingsController.GetScreenTimeOut())) {
    SetBacklightOff(true);
  }
}

void Padel::SetBacklightOff(bool off) {
  if (off == backlightOff) {
    return;
  }
  backlightOff = off;
  if (off) {
    brightnessController.Set(Controllers::BrightnessController::Levels::Off);
    return;
  }
  // The brightness chosen in the watch's settings, as DisplayApp::ApplyBrightness() sets it.
  auto level = settingsController.GetBrightness();
  if (level != Controllers::BrightnessController::Levels::Low && level != Controllers::BrightnessController::Levels::Medium &&
      level != Controllers::BrightnessController::Levels::High) {
    level = Controllers::BrightnessController::Levels::High;
  }
  brightnessController.Set(level);
}

void Padel::OnZoneClicked(lv_obj_t* zone) {
  match.Point(zone == weZone ? PadelScore::Side::We : PadelScore::Side::They);
  Refresh();
}

// Returning true makes DisplayApp cancel LVGL's tap. So taps return false, to reach the
// zones and the switch, and other swipes return true, so that a swipe doesn't score or flip
// the switch. On the score, swipe down returns false: it closes the app.
bool Padel::OnTouchEvent(TouchEvents event) {
  // Every touch ends in a gesture that comes here, the middle strip and swipes included. On a
  // dark score it turns the backlight on and is still handled.
  SetBacklightOff(false);
  if (!lv_obj_get_hidden(settingsPage)) {
    switch (event) {
      case TouchEvents::SwipeDown:
      case TouchEvents::SwipeUp:
      case TouchEvents::SwipeLeft:
      case TouchEvents::SwipeRight:
        if (event == TouchEvents::SwipeDown) {
          ShowSettings(false);
        }
        return true;
      default:
        return false;
    }
  }
  switch (event) {
    case TouchEvents::SwipeLeft:
      match.Undo();
      Refresh();
      return true;
    case TouchEvents::SwipeUp:
      ShowSettings(true);
      return true;
    case TouchEvents::SwipeRight:
      return true;
    default:
      return false;
  }
}

// A press on a dark score only turns the backlight on. Otherwise, on the settings page the
// button returns to the score; on the score it closes the app.
bool Padel::OnButtonPushed() {
  if (backlightOff) {
    SetBacklightOff(false);
    return true;
  }
  if (!lv_obj_get_hidden(settingsPage)) {
    ShowSettings(false);
    return true;
  }
  return false;
}

void Padel::Refresh() {
  using Side = PadelScore::Side;
  const PadelScore& score = match.Score();
  lv_label_set_text_fmt(setsLabel, "%u-%u", score.Sets(Side::We), score.Sets(Side::They));
  lv_obj_align(setsLabel, nullptr, LV_ALIGN_IN_TOP_MID, -60, 10);
  lv_label_set_text_fmt(gamesLabel, "%u-%u", score.Games(Side::We), score.Games(Side::They));
  lv_obj_align(gamesLabel, nullptr, LV_ALIGN_IN_TOP_MID, 60, 10);

  char game[8];
  score.FormatGame(game, sizeof(game));
  lv_label_set_text(gameLabel, game);
  lv_obj_align(gameLabel, nullptr, LV_ALIGN_CENTER, 0, 20);
}
