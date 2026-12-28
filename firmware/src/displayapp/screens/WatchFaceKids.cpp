#include "displayapp/screens/WatchFaceKids.h"
#include "components/battery/BatteryController.h"
#include "components/datetime/DateTimeController.h"
#include "components/routine/RoutineController.h"
#include "displayapp/DisplayApp.h"
#include "displayapp/screens/KidsStyle.h"
#include "displayapp/screens/Symbols.h"

using namespace Pinetime::Applications::Screens;

namespace {
  // The next routine appears on the clock this long before it starts
  constexpr uint16_t previewMinutes = 60;

  void TapHandler(lv_obj_t* obj, lv_event_t event) {
    if (event == LV_EVENT_CLICKED) {
      static_cast<WatchFaceKids*>(obj->user_data)->OnTap();
    }
  }
}

WatchFaceKids::WatchFaceKids(DisplayApp& app,
                             Controllers::DateTime& dateTimeController,
                             const Controllers::Battery& batteryController,
                             Controllers::RoutineController& routineController)
  : app {app},
    dateTimeController {dateTimeController},
    batteryController {batteryController},
    routineController {routineController},
    batteryIcon(true) {
  batteryIcon.Create(lv_scr_act());
  lv_obj_align(batteryIcon.GetObject(), nullptr, LV_ALIGN_IN_TOP_RIGHT, -8, 6);
  charging = lv_label_create(lv_scr_act(), nullptr);
  lv_label_set_text_static(charging, Symbols::plug);
  lv_obj_align(charging, batteryIcon.GetObject(), LV_ALIGN_OUT_LEFT_MID, -8, 0);

  weekday = lv_label_create(lv_scr_act(), nullptr);
  KidsStyle::SetColor(weekday, lv_color_hex(0xb0b0b0));

  time = lv_label_create(lv_scr_act(), nullptr);
  lv_obj_set_style_local_text_font(time, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, &jetbrains_mono_extrabold_compressed);

  icon = lv_label_create(lv_scr_act(), nullptr);
  next = lv_label_create(lv_scr_act(), nullptr);
  lv_obj_set_style_local_text_font(next, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, &jetbrains_mono_42);

  button = lv_obj_create(lv_scr_act(), nullptr);
  lv_obj_set_size(button, 240, 90);
  lv_obj_align(button, nullptr, LV_ALIGN_IN_BOTTOM_MID, 0, 0);
  lv_obj_set_style_local_bg_opa(button, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, LV_OPA_TRANSP);
  button->user_data = this;
  lv_obj_set_event_cb(button, TapHandler);

  taskRefresh = lv_task_create(RefreshTaskCallback, 200, LV_TASK_PRIO_MID, this);
  Refresh();
}

WatchFaceKids::~WatchFaceKids() {
  lv_task_del(taskRefresh);
  lv_obj_clean(lv_scr_act());
}

void WatchFaceKids::Refresh() {
  dateTimeController.CurrentDateTime(); // updates the fields below
  if (dateTimeController.Seconds() == shownSecond) {
    return;
  }
  shownSecond = dateTimeController.Seconds();

  // LVGL redraws a label only if its text has changed when the text is compared here
  char text[6];
  lv_snprintf(text, sizeof(text), "%d:%02d", dateTimeController.Hours(), dateTimeController.Minutes());
  if (strcmp(text, lv_label_get_text(time)) != 0) {
    lv_label_set_text(time, text);
    lv_obj_align(time, nullptr, LV_ALIGN_CENTER, 0, -16);
    lv_label_set_text_static(weekday, dateTimeController.DayOfWeekToString());
    lv_obj_align(weekday, nullptr, LV_ALIGN_IN_TOP_LEFT, 8, 6);
  }
  batteryIcon.SetBatteryPercentage(batteryController.PercentRemaining());
  lv_obj_set_hidden(charging, !batteryController.IsPowerPresent());
  ShowRoutine();
}

void WatchFaceKids::ShowRoutine() {
  const auto view = routineController.GetView();
  uint8_t iconId = 0;
  lv_color_t color = LV_COLOR_WHITE;
  char text[6] = "";
  if (view.phase == Controllers::Routine::View::Phase::Running) {
    iconId = view.icon;
    color = view.remainingSeconds > 0 ? KidsStyle::StepColor(view.color) : KidsStyle::orange;
  } else if (view.nextStart && *view.nextStart <= dateTimeController.Hours() * 60 + dateTimeController.Minutes() + previewMinutes) {
    iconId = view.nextIcon;
    lv_snprintf(text, sizeof(text), "%d:%02d", *view.nextStart / 60, *view.nextStart % 60);
  } else if (view.starToday) {
    iconId = KidsStyle::iconStar;
    color = KidsStyle::yellow;
  }
  lv_obj_set_hidden(icon, iconId == 0);
  if (iconId != 0) {
    KidsStyle::SetIcon(icon, kids_icons_48, iconId);
    KidsStyle::SetColor(icon, color);
  }
  if (strcmp(text, lv_label_get_text(next)) != 0) {
    lv_label_set_text(next, text);
  }
  lv_obj_align(icon, nullptr, LV_ALIGN_CENTER, text[0] == '\0' ? 0 : -60, 72);
  lv_obj_align(next, nullptr, LV_ALIGN_CENTER, 28, 72);
}

void WatchFaceKids::OnTap() {
  if (routineController.GetView().phase == Controllers::Routine::View::Phase::Running) {
    app.StartApp(Apps::Routine, DisplayApp::FullRefreshDirections::Up);
  }
}
