#pragma once

#include <array>
#include <lvgl/lvgl.h>
#include "displayapp/apps/Apps.h"
#include "displayapp/Controllers.h"
#include "displayapp/screens/BatteryIcon.h"
#include "displayapp/screens/Screen.h"

namespace Pinetime {
  namespace Controllers {
    class Battery;
    class DateTime;
    class RoutineController;
  }

  namespace Applications {
    class DisplayApp;

    namespace Screens {
      /**
       * A clock to learn the time on: twelve numbers, a short and a long hand, no second hand.
       * A dot on the minute ring shows where the long hand will be when the next routine starts.
       */
      class WatchFaceKids : public Screen {
      public:
        WatchFaceKids(DisplayApp& app,
                      Controllers::DateTime& dateTimeController,
                      const Controllers::Battery& batteryController,
                      Controllers::RoutineController& routineController);
        ~WatchFaceKids() override;

        void Refresh() override;
        void OnTap();

      private:
        void MoveHands();
        void ShowRoutine();

        DisplayApp& app;
        Controllers::DateTime& dateTimeController;
        const Controllers::Battery& batteryController;
        Controllers::RoutineController& routineController;

        lv_obj_t* hourHand;
        lv_obj_t* minuteHand;
        std::array<lv_point_t, 2> hourPoints;
        std::array<lv_point_t, 2> minutePoints;
        lv_obj_t* startDot;
        lv_obj_t* icon;
        lv_obj_t* charging;
        BatteryIcon batteryIcon;
        uint8_t shownSecond = 255;
        uint16_t shownMinute = 0xffff; // of the day
        lv_task_t* taskRefresh;
      };
    }

    template <>
    struct WatchFaceTraits<WatchFace::Kids> {
      static constexpr WatchFace watchFace = WatchFace::Kids;
      static constexpr const char* name = "Kids";

      static Screens::Screen* Create(AppControllers& controllers) {
        return new Screens::WatchFaceKids(*controllers.displayApp,
                                          controllers.dateTimeController,
                                          controllers.batteryController,
                                          *controllers.routineController);
      };

      static bool IsAvailable(Pinetime::Controllers::FS& /*filesystem*/) {
        return true;
      }
    };
  }
}
