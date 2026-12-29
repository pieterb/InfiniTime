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
  this->pointScoredBy = side;
  const uint8_t s = SideToIndex(side);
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
    snprintf(buffer, size, "%2u-%-2u", points[0], points[1]);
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
  snprintf(buffer, size, "%2s-%-2s", names[points[0]], names[points[1]]);
}

bool PadelMatch::Point(PadelScore::Side side) {
  if (Score().MatchOver()) {
    return false;
  }
  PadelScore next = Score();
  next.Point(side);
  Push(next);
  return true;
}

bool PadelMatch::NewMatch() {
  if (!Score().MatchOver()) {
    return false;
  }
  PadelScore next;
  next.pointScoredBy = Score().pointScoredBy;
  Push(next);
  return true;
}

void PadelMatch::Push(const PadelScore& score) {
  current = (current + 1) % undoBufferSize;
  scores[current] = score;
  if (levels < undoBufferSize - 1) {
    levels++;
  }
}

bool PadelMatch::Undo() {
  if (levels == 0) {
    return false;
  }
  current = (current + undoBufferSize - 1) % undoBufferSize;
  levels--;
  return true;
}

PadelPointMarker::PadelPointMarker() {
  bar = lv_obj_create(lv_scr_act(), nullptr);
  lv_obj_reset_style_list(bar, LV_OBJ_PART_MAIN);
  lv_obj_set_style_local_bg_color(bar, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, LV_COLOR_WHITE);
  lv_obj_set_style_local_bg_opa(bar, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, LV_OPA_COVER);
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
  // The numbers are padded with spaces to two characters (see FormatGame): the line skips them.
  const auto dashIndex = static_cast<uint32_t>(dash - text);
  const auto length = static_cast<uint32_t>(strlen(text));
  uint32_t first = side == PadelScore::Side::We ? 0 : dashIndex + 1;
  uint32_t end = side == PadelScore::Side::We ? dashIndex : length; // one past the last character
  while (first < end && text[first] == ' ') {
    first++;
  }
  while (end > first && text[end - 1] == ' ') {
    end--;
  }
  lv_point_t from;
  lv_point_t to;
  lv_label_get_letter_pos(score, first, &from);
  if (end < length) {
    lv_label_get_letter_pos(score, end, &to);
  } else {
    to.x = lv_obj_get_width(score);
  }

  // The bottom of a digit's glyph box, from the top of the label, as lv_draw_letter places it.
  const lv_font_t* font = lv_obj_get_style_text_font(score, LV_LABEL_PART_MAIN);
  lv_font_glyph_dsc_t digit;
  lv_font_get_glyph_dsc(font, &digit, '0', '\0');
  const lv_coord_t digitBottom = font->line_height - font->base_line - digit.ofs_y;

  // The shrink animates the inset: how far each end has moved in. SetInset finds the full line in
  // the bar's user data, its left end and width packed as (left << 16) | width.
  const lv_coord_t width = to.x - from.x;
  const lv_coord_t left = lv_obj_get_x(score) + from.x;
  lv_obj_set_user_data(bar, reinterpret_cast<lv_obj_user_data_t>((static_cast<uintptr_t>(left) << 16) | static_cast<uintptr_t>(width)));
  lv_obj_set_y(bar, lv_obj_get_y(score) + digitBottom + gap);
  lv_obj_set_height(bar, thickness);

  lv_anim_del(bar, nullptr);
  SetInset(bar, 0);
  lv_obj_set_hidden(bar, false);

  lv_anim_t shrink;
  lv_anim_init(&shrink);
  lv_anim_set_var(&shrink, bar);
  lv_anim_set_exec_cb(&shrink, SetInset);
  lv_anim_set_values(&shrink, 0, width / 2);
  lv_anim_set_time(&shrink, shrinkTime);
  lv_anim_set_ready_cb(&shrink, ShrinkEnded);
  lv_anim_start(&shrink);
}

void PadelPointMarker::Hide() {
  lv_anim_del(bar, nullptr);
  lv_obj_set_hidden(bar, true);
}

// Called on every animation tick. Both ends move in by the same inset, so the line loses a pixel at
// each end at once. LVGL redraws the bar only when the inset changes (every 220 ms for two
// digits): its setters do nothing for an unchanged value.
void PadelPointMarker::SetInset(void* bar, lv_anim_value_t inset) {
  auto* obj = static_cast<lv_obj_t*>(bar);
  const auto line = reinterpret_cast<uintptr_t>(lv_obj_get_user_data(obj));
  const auto left = static_cast<lv_coord_t>(line >> 16);
  const auto width = static_cast<lv_coord_t>(line & 0xFFFF);
  lv_obj_set_width(obj, width - 2 * inset);
  lv_obj_set_x(obj, left + inset);
}

void PadelPointMarker::ShrinkEnded(lv_anim_t* shrink) {
  lv_obj_set_hidden(static_cast<lv_obj_t*>(shrink->var), true);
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
  // Swipe right (left side): lights a dark screen; once the match is over, starts a new one.
  // Refresh sets the symbol.
  lv_obj_t* caretRight = createHint(Symbols::caretRight);
  lv_obj_align(caretRight, cog, LV_ALIGN_OUT_LEFT_MID, 0, 0);
  lv_obj_set_x(caretRight, 0);
  swipeRightSymbol = createHint(Symbols::sun);
  lv_obj_align(swipeRightSymbol, caretRight, LV_ALIGN_OUT_RIGHT_MID, 4, 0);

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
    case TouchEvents::SwipeLeft: {
      // Marks the side whose point is undone, under its restored score. A new match keeps the
      // side that won the last one, so undoing it marks the winner.
      const PadelScore::Side undone = match.Score().PointScoredBy();
      if (match.Undo()) {
        Refresh();
        pointMarker.Show(undone, gameLabel);
      }
      return true;
    }
    case TouchEvents::SwipeUp:
      ShowSettings(true);
      return true;
    case TouchEvents::SwipeRight:
      if (match.NewMatch()) {
        Refresh();
        pointMarker.Hide();
      }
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

  lv_label_set_text_static(swipeRightSymbol, score.MatchOver() ? Symbols::plus : Symbols::sun);
}
