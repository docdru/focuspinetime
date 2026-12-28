#pragma once

#include <array>
#include <lvgl/lvgl.h>

namespace Pinetime {
  namespace Applications {
    namespace Screens {
      namespace KidsStyle {
        // Icon ids of protocol/icons.json that the watch uses itself
        static constexpr uint8_t iconOther = 29;
        static constexpr uint8_t iconStar = 60;
        static constexpr uint8_t iconCheck = 61;
        static constexpr uint8_t iconLate = 62;
        static constexpr uint8_t iconLock = 63;

        static constexpr lv_color_t yellow = LV_COLOR_MAKE(0xf5, 0xc5, 0x42);
        static constexpr lv_color_t orange = LV_COLOR_MAKE(0xff, 0x8c, 0x1a);
        static constexpr lv_color_t green = LV_COLOR_MAKE(0x8b, 0xd1, 0x6a);

        inline lv_color_t StepColor(uint8_t index) {
          static constexpr std::array<lv_color_t, 8> colors {LV_COLOR_MAKE(0xb7, 0x9c, 0xf0),
                                                             LV_COLOR_MAKE(0xf5, 0x9a, 0x4a),
                                                             LV_COLOR_MAKE(0x6d, 0xb3, 0xf2),
                                                             LV_COLOR_MAKE(0x8b, 0xd1, 0x6a),
                                                             LV_COLOR_MAKE(0x4c, 0xc9, 0xb0),
                                                             LV_COLOR_MAKE(0xf2, 0x76, 0x6b),
                                                             LV_COLOR_MAKE(0xf4, 0x8f, 0xb1),
                                                             LV_COLOR_MAKE(0xf5, 0xc5, 0x42)};
          return colors[index % colors.size()];
        }

        /** Sets the label to icon number id: the code point U+E000 + id. An icon this firmware doesn't know becomes iconOther. */
        inline void SetIcon(lv_obj_t* label, const lv_font_t& font, uint8_t id) {
          lv_font_glyph_dsc_t glyph;
          if (!lv_font_get_glyph_dsc(&font, &glyph, 0xe000 + id, 0)) {
            id = iconOther;
          }
          const char text[] = {'\xee', static_cast<char>(0x80 | (id >> 6)), static_cast<char>(0x80 | (id & 0x3f)), '\0'};
          lv_obj_set_style_local_text_font(label, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, &font);
          lv_label_set_text(label, text);
        }

        inline void SetColor(lv_obj_t* label, lv_color_t color) {
          lv_obj_set_style_local_text_color(label, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, color);
        }
      }
    }
  }
}
