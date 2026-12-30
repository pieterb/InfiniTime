#pragma once

#include "displayapp/apps/Apps.h"
#include "displayapp/screens/Screen.h"
#include "displayapp/Controllers.h"
#include "Symbols.h"
#include "systemtask/WakeLock.h"

#include <array>
#include <cstdint>

namespace Pinetime {
  namespace Applications {
    namespace Screens {
      // How a game at deuce (40-40) is decided: after how many advantages the next point at deuce
      // wins the game. Golden: none, the first deuce is decided by the next point. Silver: one
      // advantage; back at deuce, the next point decides. Star: two advantages. Infinite: as in
      // tennis, advantages until a side wins two points in a row.
      enum class PadelDecider : uint8_t { Golden, Silver, Star, Infinite };

      // Score of a padel match: best of 3 sets, tiebreak at 6-6, deuce as the decider says.
      // Index 0 is "we", index 1 is "they".
      class PadelScore {
        friend class PadelMatch; // NewMatch carries pointScoredBy over

      public:
        enum class Side : uint8_t { We = 0, They = 1 };

        void Point(Side side, PadelDecider decider);

        // Current game, e.g. "30-40", "AD-40", " 0-15" or, in a tiebreak, " 5-4 ": each side padded to
        // two characters, so in a monospace font the dash is at the centre.
        void FormatGame(char* buffer, size_t size) const;

        uint8_t Sets(Side side) const {
          return sets[SideToIndex(side)];
        }

        uint8_t Games(Side side) const {
          return games[SideToIndex(side)];
        }

        // The side that scored the last point; meaningless before the first point of the first match.
        Side PointScoredBy() const {
          return pointScoredBy;
        }

        bool MatchOver() const {
          return matchOver;
        }

        // No point scored yet: 0-0 in points, games and sets.
        bool AtStart() const {
          return points == decltype(points) {} && games == decltype(games) {} && sets == decltype(sets) {};
        }

      private:
        static constexpr uint8_t setsToWin = 2;

        static uint8_t SideToIndex(Side side) {
          return static_cast<uint8_t>(side);
        }

        void WinGame(uint8_t winner);
        void WinSet(uint8_t winner);

        std::array<uint8_t, 2> points {};
        std::array<uint8_t, 2> games {};
        std::array<uint8_t, 2> sets {};
        // That scored the last point; meaningless before the first point. A new match starts with
        // the side that won the one before.
        Side pointScoredBy = Side::We;
        bool tiebreak = false;
        bool matchOver = false;
      };

      // A match with undo: a ring buffer holding the current score and the 7 before it.
      class PadelMatch {
      public:
        // False, and no change, if the match is over.
        bool Point(PadelScore::Side side, PadelDecider decider);

        // A new match, from 0-0, once the match is over; false, and no change, before that. Like a
        // point it is one undo level: Undo goes back to the final score.
        bool NewMatch();

        // Back to the score before the last point or new match; false if there is nothing to undo.
        bool Undo();

        const PadelScore& Score() const {
          return scores[current];
        }

      private:
        static constexpr uint8_t undoBufferSize = 8;

        // Makes score the current one, keeping the one before it for Undo.
        void Push(const PadelScore& score);

        std::array<PadelScore, undoBufferSize> scores {};
        uint8_t current = 0;
        uint8_t levels = 0;
      };

      // Marks the side of the last point: a white line under that side's number in the score, that
      // shrinks from both ends to its centre in 10 s and then hides. It is a single LVGL object,
      // moved to the side it marks, so at most one marker shows. Its states are hidden and shrinking
      // (on one side): Show (re)starts the shrink, from full width, on a side; Hide ends it at once.
      // After a point it marks the side that scored it; after an undo, the side whose point was undone.
      // Independent of the screen going dark: the shrink carries on while the LCD sleeps.
      // Cleaning the screen deletes the bar and, with it, its shrink (lv_obj_del ends an object's
      // animations), so the marker itself deletes nothing.
      class PadelPointMarker {
      public:
        PadelPointMarker();

        // score: the label with the score, already aligned on the screen.
        void Show(PadelScore::Side side, lv_obj_t* score);
        void Hide();

      private:
        static constexpr uint32_t shrinkTime = 10000; // ms
        static constexpr lv_coord_t thickness = 6;
        static constexpr lv_coord_t gap = 6; // between the digits and the line

        static void SetInset(void* bar, lv_anim_value_t inset);
        static void ShrinkEnded(lv_anim_t* shrink);

        lv_obj_t* bar;
      };

      class Padel;

      // The page to choose the decider: four areas, each with the decider's name and symbols, as
      // also shown on the settings page's button. A tap on an area passes its decider to
      // Padel::OnDeciderChosen. Shown above the settings page.
      class PadelDeciderPage {
      public:
        explicit PadelDeciderPage(Padel* padel);

        void Show(bool show);
        bool Shown() const;

        // The decider's symbols on parent, in a container of their size.
        static lv_obj_t* CreateSymbols(lv_obj_t* parent, PadelDecider decider);

      private:
        static constexpr uint8_t count = 4;

        static void AreaEventHandler(lv_obj_t* area, lv_event_t event);

        Padel* padel;
        lv_obj_t* page;
        std::array<lv_obj_t*, count> areas;
      };

      // The score, and a settings page above it (swipe up; swipe down or the button to return).
      // The watch doesn't sleep while the score is shown. With "dim screen" on, the screen (backlight
      // and LCD) goes off there after the screen timeout of the watch's settings. A tap on a side
      // scores and turns it back on; swipe right or the button only turns it on; other swipes are
      // ignored. The settings page sleeps like any other screen.
      // On a lit score, swipe left undoes; once the match is over, swipe right starts a new one.
      // The settings page's "deciders" button opens the deciders page; a decider chosen there
      // returns to the score; swipe down or the button return to the settings page. A match that
      // hasn't started (on opening the app, and after swipe right for a new match) begins with the
      // deciders page; choosing a decider is the only way on from there (the button closes the app).
      class Padel final : public Screen {
      public:
        Padel(DisplayApp* app,
              System::SystemTask& systemTask,
              Controllers::Settings& settingsController);
        ~Padel() override;

        bool OnTouchEvent(TouchEvents event) override;
        bool OnButtonPushed() override;

        void OnZoneClicked(lv_obj_t* zone);
        void OnDimSwitchChanged();
        void OnDeciderButtonClicked();
        void OnDeciderChosen(PadelDecider decider);
        void TurnOffScreenIfIdle();

      private:
        void Refresh() override;
        void ShowSettings(bool show);
        void SetScreenOff(bool off);
        void ShowDeciders(bool show);
        void RefreshDeciderButton();

        DisplayApp* app;
        Controllers::Settings& settingsController;
        System::WakeLock wakeLock;
        lv_task_t* screenOffTask;
        bool screenOff = false;

        // Invisible tap zones: the left and right 45% of the screen, full height.
        lv_obj_t* weZone;
        lv_obj_t* theyZone;

        // Declared before the LVGL objects created in the constructor, so its bar lies below them.
        PadelPointMarker pointMarker;

        lv_obj_t* setsLabel;
        lv_obj_t* gamesLabel;
        lv_obj_t* gameLabel;
        // The swipe-right hint's symbol: a new match once the match is over, else lighting the screen.
        lv_obj_t* swipeRightSymbol;

        // Covers the score while shown.
        lv_obj_t* settingsPage;
        lv_obj_t* dimSwitch;
        lv_obj_t* deciderButton;
        lv_obj_t* deciderButtonSymbols = nullptr;
        PadelDeciderPage deciderPage;
      };
    }

    template <>
    struct AppTraits<Apps::Padel> {
      static constexpr Apps app = Apps::Padel;
      static constexpr const char* icon = Screens::Symbols::paddle;

      static Screens::Screen* Create(AppControllers& controllers) {
        return new Screens::Padel(controllers.displayApp,
                                  *controllers.systemTask,
                                  controllers.settingsController);
      };

      static bool IsAvailable(Pinetime::Controllers::FS& /*filesystem*/) {
        return true;
      };
    };
  }
}
