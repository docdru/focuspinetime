#pragma once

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
      /** A clock for children: large digits, the weekday, and what comes next in the routine. */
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
        void ShowRoutine();

        DisplayApp& app;
        Controllers::DateTime& dateTimeController;
        const Controllers::Battery& batteryController;
        Controllers::RoutineController& routineController;

        lv_obj_t* time;
        lv_obj_t* weekday;
        lv_obj_t* icon;
        lv_obj_t* next;
        lv_obj_t* charging;
        lv_obj_t* button;
        BatteryIcon batteryIcon;
        uint8_t shownSecond = 255;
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
