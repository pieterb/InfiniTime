#include "displayapp/screens/Padel.h"
#include "displayapp/InfiniTimeTheme.h"

#include <cstdio>

using namespace Pinetime::Applications::Screens;

namespace {
  // Static, so the match survives closing the app; lost when the watch restarts.
  PadelMatch match;

  void ZoneEventHandler(lv_obj_t* obj, lv_event_t event) {
    if (event == LV_EVENT_CLICKED) {
      static_cast<Padel*>(obj->user_data)->OnZoneClicked(obj);
    }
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

Padel::Padel() {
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

  Refresh();
}

Padel::~Padel() {
  lv_obj_clean(lv_scr_act());
}

void Padel::OnZoneClicked(lv_obj_t* zone) {
  match.Point(zone == weZone ? PadelScore::Side::We : PadelScore::Side::They);
  Refresh();
}

// Returning true makes DisplayApp cancel LVGL's tap. So taps return false, to reach the
// zones, and swipes that do nothing here return true, so that a swipe within a zone
// doesn't score. Swipe down returns false: it closes the app.
bool Padel::OnTouchEvent(TouchEvents event) {
  switch (event) {
    case TouchEvents::SwipeLeft:
      match.Undo();
      Refresh();
      return true;
    case TouchEvents::SwipeUp:
    case TouchEvents::SwipeRight:
      return true;
    default:
      return false;
  }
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
