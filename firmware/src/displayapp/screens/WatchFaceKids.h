#pragma once

#include <lvgl/lvgl.h>
#include "components/routine/Routine.h"
#include "displayapp/apps/Apps.h"
#include "displayapp/Controllers.h"
#include "displayapp/screens/BatteryIcon.h"
#include "displayapp/screens/Screen.h"

namespace Pinetime {
  namespace Controllers {
    class Battery;
    class DateTime;
    class MotorController;
    class RoutineController;
  }

  namespace Applications {
    namespace Screens {
      /**
       * The only screen a child sees: a clock to learn the time on. While a routine runs, the steps ahead are a
       * slim colored ring at their real minutes, and the picture beside the hands is the step to do now. Rules and screens
       * follow MorningRoutine: sunrise, questions with yes and not yet, running late, star. docs/preview/face.js and
       * watch.src.html draw the same screens for the browser.
       */
      class WatchFaceKids : public Screen {
      public:
        WatchFaceKids(Controllers::DateTime& dateTimeController,
                      const Controllers::Battery& batteryController,
                      Controllers::RoutineController& routineController,
                      Controllers::MotorController& motorController);
        ~WatchFaceKids() override;

        void Refresh() override;
        bool OnTouchEvent(TouchEvents event) override;
        void OnTap(lv_point_t point);
        void Draw(const lv_area_t* clip) const;

      private:
        /** Pause: only so that a double tap doesn't answer the next question of a checklist. */
        enum class Praise : uint8_t { None, Pause, Check, Done, End };

        void ShowEnd();
        void ShowCheck();
        void ShowDone();
        void Show(Praise next, uint32_t milliseconds);
        /** After a tap that completed something. */
        void Celebrate();

        void DrawClock(const lv_area_t* clip) const;
        void DrawSunrise(const lv_area_t* clip) const;
        void DrawQuestion(const lv_area_t* clip) const;
        void DrawLate(const lv_area_t* clip) const;
        void DrawEnd(const lv_area_t* clip) const;

        Controllers::DateTime& dateTimeController;
        const Controllers::Battery& batteryController;
        Controllers::RoutineController& routineController;
        Controllers::MotorController& motorController;

        // What is on the screen
        Controllers::Routine::View view;
        Controllers::Routine::Dial dial;
        uint32_t tenSeconds = UINT32_MAX; // of the day

        // A check mark after a tap, or what comes at the end, for a moment
        Praise praise = Praise::None;
        uint32_t praiseStart = 0;
        uint32_t praiseLength = 0;
        uint16_t stars = 0;
        uint8_t starGoal = 1;
        bool star = false; // earned by what just ended
        uint8_t treatIcon = 0;

        lv_obj_t* canvas;
        lv_obj_t* charging;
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
        return new Screens::WatchFaceKids(controllers.dateTimeController,
                                          controllers.batteryController,
                                          *controllers.routineController,
                                          controllers.motorController);
      };

      static bool IsAvailable(Pinetime::Controllers::FS& /*filesystem*/) {
        return true;
      }
    };
  }
}
