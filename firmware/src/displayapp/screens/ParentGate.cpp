#include "displayapp/screens/ParentGate.h"
#include "displayapp/DisplayApp.h"

using namespace Pinetime::Applications::Screens;

namespace {
  const char* keyMap[] = {"1", "2", "3", "\n", "4", "5", "6", "\n", "7", "8", "9", "\n", "<", "0", " ", ""};

  void KeyHandler(lv_obj_t* obj, lv_event_t event) {
    if (event == LV_EVENT_VALUE_CHANGED) {
      const char* key = lv_btnmatrix_get_active_btn_text(obj);
      if (key != nullptr) {
        static_cast<ParentGate*>(obj->user_data)->OnKey(key);
      }
    }
  }
}

ParentGate::ParentGate(DisplayApp& app, uint32_t random)
  : app {app}, a {static_cast<uint8_t>(6 + random % 4)}, b {static_cast<uint8_t>(3 + random / 4 % 7)} {
  question = lv_label_create(lv_scr_act(), nullptr);
  keys = lv_btnmatrix_create(lv_scr_act(), nullptr);
  lv_btnmatrix_set_map(keys, keyMap);
  lv_btnmatrix_set_btn_ctrl(keys, 11, LV_BTNMATRIX_CTRL_HIDDEN);
  lv_obj_set_size(keys, 240, 196);
  lv_obj_align(keys, nullptr, LV_ALIGN_IN_BOTTOM_MID, 0, 0);
  keys->user_data = this;
  lv_obj_set_event_cb(keys, KeyHandler);
  ShowQuestion();
}

ParentGate::~ParentGate() {
  lv_obj_clean(lv_scr_act());
}

void ParentGate::ShowQuestion() {
  if (digits == 0) {
    lv_label_set_text_fmt(question, "%d x %d = ?", a, b);
  } else {
    lv_label_set_text_fmt(question, "%d x %d = %d", a, b, answer);
  }
  lv_obj_align(question, nullptr, LV_ALIGN_IN_TOP_MID, 0, 10);
}

void ParentGate::OnKey(const char* key) {
  if (key[0] == '<') {
    answer = digits = 0;
  } else if (key[0] >= '0' && key[0] <= '9') {
    answer = answer * 10 + (key[0] - '0');
    digits++;
    // All products have two digits: 6 x 3 = 18 is the smallest
    if (digits == 2) {
      if (answer == a * b) {
        app.OnParentUnlocked();
      } else {
        running = false; // back to the clock; the next try gets another question
      }
      return;
    }
  }
  ShowQuestion();
}
