#pragma once

#include "displayapp/apps/Apps.h"
#include "displayapp/screens/Screen.h"
#include "displayapp/Controllers.h"
#include "Symbols.h"
#include "components/brightness/BrightnessController.h"
#include "components/settings/Settings.h"
#include "systemtask/WakeLock.h"

#include <array>
#include <cstdint>

namespace Pinetime {
  namespace Applications {
    namespace Screens {
      // Score of a padel match: best of 3 sets, advantage scoring, tiebreak at 6-6.
      // Index 0 is "we", index 1 is "they".
      class PadelScore {
      public:
        enum class Side : uint8_t { We = 0, They = 1 };

        void Point(Side side);

        // Current game, e.g. "30-40", "AD-40" or, in a tiebreak, "5-4".
        void FormatGame(char* buffer, size_t size) const;

        uint8_t Sets(Side side) const {
          return sets[Index(side)];
        }

        uint8_t Games(Side side) const {
          return games[Index(side)];
        }

        bool MatchOver() const {
          return matchOver;
        }

      private:
        static constexpr uint8_t setsToWin = 2;

        static uint8_t Index(Side side) {
          return static_cast<uint8_t>(side);
        }

        void WinGame(uint8_t winner);
        void WinSet(uint8_t winner);

        std::array<uint8_t, 2> points {};
        std::array<uint8_t, 2> games {};
        std::array<uint8_t, 2> sets {};
        bool tiebreak = false;
        bool matchOver = false;
      };

      // A match with undo: a ring buffer holding the current score and the 7 before it.
      class PadelMatch {
      public:
        void Point(PadelScore::Side side);

        // Back to the score before the last point; false if there is nothing to undo.
        bool Undo();

        const PadelScore& Score() const {
          return scores[current];
        }

      private:
        static constexpr uint8_t size = 8;

        std::array<PadelScore, size> scores {};
        uint8_t current = 0;
        uint8_t levels = 0;
      };

      // The score, and a settings page above it (swipe up; swipe down or the button to return).
      // The watch doesn't sleep while the score is shown. With "dim screen" on, the backlight goes
      // off there after the screen timeout of the watch's settings, and any touch or button press
      // turns it back on. The settings page sleeps like any other screen.
      class Padel final : public Screen {
      public:
        Padel(DisplayApp* app,
              System::SystemTask& systemTask,
              Controllers::Settings& settingsController,
              Controllers::BrightnessController& brightnessController);
        ~Padel() override;

        bool OnTouchEvent(TouchEvents event) override;
        bool OnButtonPushed() override;

        void OnZoneClicked(lv_obj_t* zone);
        void OnDimSwitchChanged();
        void ShutOffBacklightIfIdle();

      private:
        void Refresh() override;
        void ShowSettings(bool show);
        void SetBacklightOff(bool off);

        DisplayApp* app;
        Controllers::Settings& settingsController;
        Controllers::BrightnessController& brightnessController;
        System::WakeLock wakeLock;
        lv_task_t* backlightTask;
        bool backlightOff = false;

        // Invisible tap zones: the left and right 45% of the screen, full height.
        lv_obj_t* weZone;
        lv_obj_t* theyZone;

        lv_obj_t* setsLabel;
        lv_obj_t* gamesLabel;
        lv_obj_t* gameLabel;

        // Covers the score while shown.
        lv_obj_t* settingsPage;
        lv_obj_t* dimSwitch;
      };
    }

    template <>
    struct AppTraits<Apps::Padel> {
      static constexpr Apps app = Apps::Padel;
      static constexpr const char* icon = Screens::Symbols::paddle;

      static Screens::Screen* Create(AppControllers& controllers) {
        return new Screens::Padel(controllers.displayApp,
                                  *controllers.systemTask,
                                  controllers.settingsController,
                                  controllers.brightnessController);
      };

      static bool IsAvailable(Pinetime::Controllers::FS& /*filesystem*/) {
        return true;
      };
    };
  }
}
