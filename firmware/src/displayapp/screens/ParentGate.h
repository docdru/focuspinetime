#pragma once

#include <lvgl/lvgl.h>
#include "displayapp/screens/Screen.h"

namespace Pinetime {
  namespace Applications {
    class DisplayApp;

    namespace Screens {
      /** Keeps small children out of the settings: asks a multiplication that they can't solve yet. */
      class ParentGate : public Screen {
      public:
        ParentGate(DisplayApp& app, uint32_t random);
        ~ParentGate() override;

        void OnKey(const char* key);

      private:
        void ShowQuestion();

        DisplayApp& app;
        uint8_t a;
        uint8_t b;
        uint16_t answer = 0;
        uint8_t digits = 0;
        lv_obj_t* question;
        lv_obj_t* keys;
      };
    }
  }
}
