#pragma once

#include <array>
#include <lvgl/lvgl.h>
#include "components/routine/Routine.h"
#include "displayapp/screens/Screen.h"

namespace Pinetime {
  namespace Controllers {
    class RoutineController;
    class MotorController;
  }

  namespace Applications {
    namespace Screens {
      /** The running routine: one step at a time, a tap on the picture marks it done. */
      class Routine : public Screen {
      public:
        Routine(Controllers::RoutineController& routineController, Controllers::MotorController& motorController);
        ~Routine() override;

        void Refresh() override;
        bool OnTouchEvent(TouchEvents event) override;
        void OnTap();

      private:
        void ShowStep(const Controllers::Routine::View& view);
        void ShowPraise(uint8_t icon, lv_color_t color, uint32_t milliseconds);

        Controllers::RoutineController& routineController;
        Controllers::MotorController& motorController;

        lv_obj_t* ring;
        lv_obj_t* icon;
        lv_obj_t* minutes;
        lv_obj_t* button;
        std::array<lv_obj_t*, Controllers::Routine::maxSteps> dots {};
        uint8_t dotCount = 0;

        uint32_t praiseStart = 0;
        uint32_t praiseLength = 0; // 0 = showing the step
        int32_t shownSeconds = INT32_MIN;
        lv_task_t* taskRefresh;
      };
    }
  }
}
