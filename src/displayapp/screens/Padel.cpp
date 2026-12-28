#include "displayapp/screens/Padel.h"
#include "displayapp/DisplayApp.h"
#include "displayapp/InfiniTimeTheme.h"

#include <cstdio>
#include <cstring>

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

  void ScreenOffTaskCallback(lv_task_t* task) {
    static_cast<Padel*>(task->user_data)->TurnOffScreenIfIdle();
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

bool PadelMatch::Point(PadelScore::Side side) {
  if (Score().MatchOver()) {
    return false;
  }
  const uint8_t next = (current + 1) % size;
  scores[next] = scores[current];
  scores[next].Point(side);
  current = next;
  if (levels < size - 1) {
    levels++;
  }
  return true;
}

bool PadelMatch::Undo() {
  if (levels == 0) {
    return false;
  }
  current = (current + size - 1) % size;
  levels--;
  return true;
}

PadelPointMarker::PadelPointMarker() {
  bar = lv_obj_create(lv_scr_act(), nullptr);
  lv_obj_reset_style_list(bar, LV_OBJ_PART_MAIN);
  lv_obj_set_style_local_bg_color(bar, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, LV_COLOR_WHITE);
  lv_obj_set_click(bar, false);
  lv_obj_set_hidden(bar, true);
}

void PadelPointMarker::Show(PadelScore::Side side, lv_obj_t* score) {
  // The score reads "<we>-<they>": the side's number is the text before or after the dash. Letter
  // positions are relative to the label.
  const char* text = lv_label_get_text(score);
  const char* dash = strchr(text, '-');
  if (dash == nullptr) {
    Hide();
    return;
  }
  const auto dashIndex = static_cast<uint32_t>(dash - text);
  lv_point_t from;
  lv_point_t to;
  if (side == PadelScore::Side::We) {
    lv_label_get_letter_pos(score, 0, &from);
    lv_label_get_letter_pos(score, dashIndex, &to);
  } else {
    lv_label_get_letter_pos(score, dashIndex + 1, &from);
    to.x = lv_obj_get_width(score);
  }

  // The bottom of a digit's glyph box, from the top of the label, as lv_draw_letter places it.
  const lv_font_t* font = lv_obj_get_style_text_font(score, LV_LABEL_PART_MAIN);
  lv_font_glyph_dsc_t digit;
  lv_font_get_glyph_dsc(font, &digit, '0', '\0');
  const lv_coord_t digitBottom = font->line_height - font->base_line - digit.ofs_y;

  lv_obj_set_size(bar, to.x - from.x, thickness);
  lv_obj_set_pos(bar, lv_obj_get_x(score) + from.x, lv_obj_get_y(score) + digitBottom + gap);

  lv_anim_del(bar, nullptr);
  SetOpacity(bar, LV_OPA_COVER);
  lv_obj_set_hidden(bar, false);

  lv_anim_t fade;
  lv_anim_init(&fade);
  lv_anim_set_var(&fade, bar);
  lv_anim_set_exec_cb(&fade, SetOpacity);
  lv_anim_set_values(&fade, LV_OPA_COVER, LV_OPA_TRANSP);
  lv_anim_set_time(&fade, fadeTime);
  lv_anim_set_ready_cb(&fade, FadeEnded);
  lv_anim_start(&fade);
}

void PadelPointMarker::Hide() {
  lv_anim_del(bar, nullptr);
  lv_obj_set_hidden(bar, true);
}

// Called on every animation tick; redraws the bar only when its opacity changes, about every 80 ms.
void PadelPointMarker::SetOpacity(void* bar, lv_anim_value_t opacity) {
  auto* obj = static_cast<lv_obj_t*>(bar);
  if (lv_obj_get_style_bg_opa(obj, LV_OBJ_PART_MAIN) != opacity) {
    lv_obj_set_style_local_bg_opa(obj, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, static_cast<lv_opa_t>(opacity));
  }
}

void PadelPointMarker::FadeEnded(lv_anim_t* fade) {
  lv_obj_set_hidden(static_cast<lv_obj_t*>(fade->var), true);
}

Padel::Padel(DisplayApp* app,
             System::SystemTask& systemTask,
             Controllers::Settings& settingsController)
  : app {app}, settingsController {settingsController}, wakeLock(systemTask) {
  setsLabel = lv_label_create(lv_scr_act(), nullptr);
  lv_obj_set_style_local_text_font(setsLabel, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, &jetbrains_mono_42);
  lv_obj_set_style_local_text_color(setsLabel, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, Colors::orange);

  gamesLabel = lv_label_create(lv_scr_act(), nullptr);
  lv_obj_set_style_local_text_font(gamesLabel, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, &jetbrains_mono_42);

  gameLabel = lv_label_create(lv_scr_act(), nullptr);
  lv_obj_set_style_local_text_font(gameLabel, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, &jetbrains_mono_76);

  // Swipe hints: up for the settings (bottom middle), left to undo (right side, at the same height).
  auto createHint = [](const char* symbol) {
    lv_obj_t* hint = lv_label_create(lv_scr_act(), nullptr);
    lv_obj_set_style_local_text_font(hint, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, &jetbrains_mono_bold_20);
    lv_obj_set_style_local_text_color(hint, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, Colors::lightGray);
    lv_label_set_text_static(hint, symbol);
    return hint;
  };
  lv_obj_t* caretUp = createHint(Symbols::caretUp);
  lv_obj_align(caretUp, nullptr, LV_ALIGN_IN_BOTTOM_MID, 0, 0);
  lv_obj_t* cog = createHint(Symbols::cog);
  lv_obj_align(cog, caretUp, LV_ALIGN_OUT_TOP_MID, 0, 0);
  lv_obj_t* caretLeft = createHint(Symbols::caretLeft);
  lv_obj_align(caretLeft, cog, LV_ALIGN_OUT_RIGHT_MID, 0, 0);
  lv_obj_set_x(caretLeft, LV_HOR_RES - lv_obj_get_width(caretLeft));
  lv_obj_t* undo = createHint(Symbols::arrowRotateLeft);
  lv_obj_align(undo, caretLeft, LV_ALIGN_OUT_LEFT_MID, -4, 0);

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

  screenOffTask = lv_task_create(ScreenOffTaskCallback, 100, LV_TASK_PRIO_MID, this);
}

Padel::~Padel() {
  lv_task_del(screenOffTask);
  SetScreenOff(false);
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
// to sleep. Touches and button presses turn the screen back on.
void Padel::TurnOffScreenIfIdle() {
  if (dimScreen && lv_obj_get_hidden(settingsPage) &&
      lv_disp_get_inactive_time(nullptr) >= pdMS_TO_TICKS(settingsController.GetScreenTimeOut())) {
    SetScreenOff(true);
  }
}

void Padel::SetScreenOff(bool off) {
  if (off == screenOff) {
    return;
  }
  screenOff = off;
  app->SetScreenOff(off);
}

void Padel::OnZoneClicked(lv_obj_t* zone) {
  // A tap on a dark score turns the screen on here: drawing the score needs the LCD awake.
  SetScreenOff(false);
  const PadelScore::Side side = zone == weZone ? PadelScore::Side::We : PadelScore::Side::They;
  if (match.Point(side)) {
    Refresh();
    pointMarker.Show(side, gameLabel);
  }
}

// Returning true makes DisplayApp cancel LVGL's tap. So taps return false, to reach the
// zones and the switch, and other swipes return true, so that a swipe doesn't score or flip
// the switch. On the score, swipe down returns false: it closes the app.
// On a dark score only a tap on a zone (which scores and turns the screen on) and swipe right
// (which only turns the screen on, like the button) do anything; other swipes are ignored.
// Long and double taps reach LVGL as taps, as they do on a lit score: a long tap is one click,
// a double tap two.
bool Padel::OnTouchEvent(TouchEvents event) {
  if (screenOff) {
    switch (event) {
      case TouchEvents::Tap:
      case TouchEvents::LongTap:
      case TouchEvents::DoubleTap:
        return false;
      case TouchEvents::SwipeRight:
        SetScreenOff(false);
        return true;
      default:
        return true;
    }
  }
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
      pointMarker.Hide();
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

// A press on a dark score only turns the screen on. Otherwise, on the settings page the
// button returns to the score; on the score it closes the app.
bool Padel::OnButtonPushed() {
  if (screenOff) {
    SetScreenOff(false);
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
  lv_obj_align(gameLabel, nullptr, LV_ALIGN_CENTER, 0, 0);
}
