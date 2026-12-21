#pragma once

#include "displayapp/apps/Apps.h"
#include "displayapp/screens/Screen.h"
#include "displayapp/Controllers.h"
#include "Symbols.h"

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

      class Padel : public Screen {
      public:
        Padel();
        ~Padel() override;

        bool OnTouchEvent(TouchEvents event) override;
        bool OnTouchEvent(uint16_t x, uint16_t y) override;

      private:
        void Refresh();

        PadelScore score;
        uint16_t lastTouchX = 0;

        lv_obj_t* setsLabel;
        lv_obj_t* gamesLabel;
        lv_obj_t* gameLabel;
      };
    }

    template <>
    struct AppTraits<Apps::Padel> {
      static constexpr Apps app = Apps::Padel;
      static constexpr const char* icon = Screens::Symbols::check;

      static Screens::Screen* Create(AppControllers& /*controllers*/) {
        return new Screens::Padel();
      };

      static bool IsAvailable(Pinetime::Controllers::FS& /*filesystem*/) {
        return true;
      };
    };
  }
}
