#pragma once

#include <array>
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
       * The only screen a child sees: a clock to learn the time on, with the routine drawn on it as in MorningRoutine.
       * Each step sits at its real minutes. Steps ahead are a colored ring, the current step is a wedge that the long
       * hand uses up, and overdue time grows in orange behind the hand. A tap finishes the current step.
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
        void OnTap();
        void DrawDial(const lv_obj_t* obj, const lv_area_t* clip) const;

      private:
        void ShowDial();
        void MoveHands(uint32_t secondOfDay);
        void ShowRoutine(const Controllers::Routine::View& view, uint32_t secondOfDay);
        /** Covers the clock with one big picture for a moment. */
        void ShowPicture(uint8_t iconId, lv_color_t color, uint32_t milliseconds, bool praise);
        void HidePicture();

        Controllers::DateTime& dateTimeController;
        const Controllers::Battery& batteryController;
        Controllers::RoutineController& routineController;
        Controllers::MotorController& motorController;

        Controllers::Routine::Dial dial; // rounded to what can be seen
        lv_obj_t* dialObject;
        std::array<lv_obj_t*, 12> numbers;
        lv_obj_t* icon;
        // Each hand has a black edge, to stand out from the colors
        std::array<lv_obj_t*, 2> hourHand;
        std::array<lv_obj_t*, 2> minuteHand;
        std::array<lv_point_t, 2> hourPoints;
        std::array<lv_point_t, 2> minutePoints;
        lv_obj_t* charging;
        BatteryIcon batteryIcon;

        lv_obj_t* picture;
        lv_obj_t* pictureIcon;
        uint32_t pictureStart = 0;
        uint32_t pictureLength = 0; // 0 = hidden
        bool pictureIsPraise = false;

        int8_t shownStep = -1; // -1 = no routine
        uint8_t shownSecond = 255;
        uint32_t shownTenSeconds = UINT32_MAX;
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
