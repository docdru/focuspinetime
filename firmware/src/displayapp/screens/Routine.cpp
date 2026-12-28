#include "displayapp/screens/Routine.h"
#include <algorithm>
#include <cstdlib>
#include "components/motor/MotorController.h"
#include "components/routine/RoutineController.h"
#include "displayapp/screens/KidsStyle.h"

using namespace Pinetime::Applications::Screens;
namespace Engine = Pinetime::Controllers::Routine;

namespace {
  constexpr uint32_t checkMilliseconds = 1200;
  constexpr uint32_t finishMilliseconds = 8000;
  constexpr lv_coord_t dotSize = 8;
  constexpr lv_coord_t dotPitch = 11;

  void TapHandler(lv_obj_t* obj, lv_event_t event) {
    if (event == LV_EVENT_CLICKED) {
      static_cast<Routine*>(obj->user_data)->OnTap();
    }
  }
}

Routine::Routine(Controllers::RoutineController& routineController, Controllers::MotorController& motorController)
  : routineController {routineController}, motorController {motorController} {
  ring = lv_arc_create(lv_scr_act(), nullptr);
  lv_obj_set_size(ring, 240, 240);
  lv_obj_align(ring, nullptr, LV_ALIGN_CENTER, 0, 0);
  lv_obj_set_click(ring, false);
  lv_arc_set_rotation(ring, 270);
  lv_arc_set_bg_angles(ring, 0, 360);
  lv_obj_set_style_local_bg_opa(ring, LV_ARC_PART_BG, LV_STATE_DEFAULT, LV_OPA_TRANSP);
  lv_obj_set_style_local_border_width(ring, LV_ARC_PART_BG, LV_STATE_DEFAULT, 0);
  lv_obj_set_style_local_line_width(ring, LV_ARC_PART_BG, LV_STATE_DEFAULT, 16);
  lv_obj_set_style_local_line_color(ring, LV_ARC_PART_BG, LV_STATE_DEFAULT, lv_color_hex(0x282828));
  lv_obj_set_style_local_line_width(ring, LV_ARC_PART_INDIC, LV_STATE_DEFAULT, 16);
  lv_obj_set_style_local_line_rounded(ring, LV_ARC_PART_INDIC, LV_STATE_DEFAULT, false);

  icon = lv_label_create(lv_scr_act(), nullptr);
  minutes = lv_label_create(lv_scr_act(), nullptr);
  lv_obj_set_style_local_text_font(minutes, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, &jetbrains_mono_42);
  lv_label_set_text_static(minutes, "");

  button = lv_obj_create(lv_scr_act(), nullptr);
  lv_obj_set_size(button, 190, 190);
  lv_obj_align(button, nullptr, LV_ALIGN_CENTER, 0, 0);
  lv_obj_set_style_local_bg_opa(button, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, LV_OPA_TRANSP);
  button->user_data = this;
  lv_obj_set_event_cb(button, TapHandler);

  taskRefresh = lv_task_create(RefreshTaskCallback, 100, LV_TASK_PRIO_MID, this);
  Refresh();
}

Routine::~Routine() {
  lv_task_del(taskRefresh);
  lv_obj_clean(lv_scr_act());
}

void Routine::Refresh() {
  if (praiseLength > 0) {
    if (lv_tick_elaps(praiseStart) < praiseLength) {
      return;
    }
    praiseLength = 0;
    shownSeconds = INT32_MIN;
  }
  const auto view = routineController.GetView();
  if (view.phase != Engine::View::Phase::Running) {
    running = false;
    return;
  }
  if (view.remainingSeconds != shownSeconds) {
    shownSeconds = view.remainingSeconds;
    ShowStep(view);
  }
}

void Routine::ShowStep(const Engine::View& view) {
  const bool overdue = view.remainingSeconds <= 0;
  const lv_color_t color = overdue ? KidsStyle::orange : KidsStyle::StepColor(view.color);

  KidsStyle::SetIcon(icon, kids_icons_96, view.icon);
  KidsStyle::SetColor(icon, color);
  lv_obj_align(icon, nullptr, LV_ALIGN_CENTER, 0, -24);

  // The ring empties clockwise. Done early, the next step waits with a full ring until its time begins.
  // An overdue step has a full orange ring.
  uint32_t angle = 360;
  if (!overdue && view.stepSeconds > 0) {
    angle = std::clamp<uint32_t>(view.remainingSeconds * 360 / view.stepSeconds, 1, 360);
  }
  lv_obj_set_style_local_line_color(ring, LV_ARC_PART_INDIC, LV_STATE_DEFAULT, color);
  lv_arc_set_angles(ring, 360 - angle, 360);

  if (overdue) {
    lv_label_set_text_fmt(minutes, "+%d", static_cast<int>(-view.remainingSeconds / 60));
  } else {
    lv_label_set_text_fmt(minutes, "%d", static_cast<int>((view.remainingSeconds + 59) / 60));
  }
  KidsStyle::SetColor(minutes, overdue ? KidsStyle::orange : LV_COLOR_WHITE);
  lv_obj_align(minutes, nullptr, LV_ALIGN_CENTER, 0, 48);

  while (dotCount < view.stepCount) {
    auto* dot = lv_obj_create(lv_scr_act(), nullptr);
    lv_obj_set_click(dot, false);
    lv_obj_set_size(dot, dotSize, dotSize);
    lv_obj_set_style_local_radius(dot, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, LV_RADIUS_CIRCLE);
    lv_obj_set_pos(dot, 120 - (view.stepCount * dotPitch) / 2 + dotCount * dotPitch, 196);
    dots[dotCount++] = dot;
  }
  for (uint8_t i = 0; i < dotCount; i++) {
    lv_color_t dotColor = lv_color_hex(0x505050);
    if ((view.doneMask & (1 << i)) != 0) {
      dotColor = KidsStyle::green;
    } else if (i == view.stepIndex) {
      dotColor = LV_COLOR_WHITE;
    }
    lv_obj_set_style_local_bg_color(dots[i], LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, dotColor);
    lv_obj_set_hidden(dots[i], i >= view.stepCount);
  }
}

void Routine::ShowPraise(uint8_t iconId, lv_color_t color, uint32_t milliseconds) {
  praiseStart = lv_tick_get();
  praiseLength = milliseconds;
  KidsStyle::SetIcon(icon, kids_icons_96, iconId);
  KidsStyle::SetColor(icon, color);
  lv_obj_align(icon, nullptr, LV_ALIGN_CENTER, 0, 0);
  lv_label_set_text_static(minutes, "");
  lv_obj_set_style_local_line_color(ring, LV_ARC_PART_INDIC, LV_STATE_DEFAULT, color);
  lv_arc_set_angles(ring, 0, 360);
}

void Routine::OnTap() {
  // Taps during the check mark don't count, so that a double tap can't skip a step
  if (praiseLength > 0 || !routineController.CompleteCurrentStep()) {
    return;
  }
  const auto view = routineController.GetView();
  if (view.phase == Engine::View::Phase::Running) {
    ShowPraise(KidsStyle::iconCheck, KidsStyle::green, checkMilliseconds);
    motorController.RunPattern(1, 60, 0);
    return;
  }
  for (uint8_t i = 0; i < dotCount; i++) {
    lv_obj_set_hidden(dots[i], true);
  }
  if (view.starToday) {
    ShowPraise(KidsStyle::iconStar, KidsStyle::yellow, finishMilliseconds);
  } else {
    ShowPraise(KidsStyle::iconCheck, KidsStyle::green, finishMilliseconds);
  }
  motorController.RunPattern(5, 60, 160);
}

bool Routine::OnTouchEvent(TouchEvents event) {
  // Swipes do nothing here. The button at the side leads back to the clock.
  return event != TouchEvents::Tap;
}
