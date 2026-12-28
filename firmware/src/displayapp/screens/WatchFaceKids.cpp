#include "displayapp/screens/WatchFaceKids.h"
#include <algorithm>
#include <cstdlib>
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

  constexpr int16_t center = 120; // of the 240 x 240 screen
  constexpr int16_t numberRadius = 88;
  constexpr int16_t ringRadius = 111;
  constexpr int16_t hourLength = 50;
  constexpr int16_t minuteLength = 92;
  constexpr int16_t iconRadius = 44;
  constexpr int16_t dotSize = 18;
  constexpr lv_color_t hourColor = LV_COLOR_MAKE(0x6d, 0xb3, 0xf2);

  /** @param angle degrees clockwise from twelve o'clock */
  lv_point_t OnDial(int16_t radius, int16_t angle) {
    const auto scale = [radius](int16_t trigo) {
      return static_cast<lv_coord_t>((radius * static_cast<int32_t>(trigo)) / LV_TRIGO_SIN_MAX);
    };
    return {static_cast<lv_coord_t>(center + scale(_lv_trigo_sin(angle))),
            static_cast<lv_coord_t>(center - scale(_lv_trigo_sin(angle + 90)))};
  }

  void PlaceOnDial(lv_obj_t* obj, int16_t radius, int16_t angle) {
    const auto point = OnDial(radius, angle);
    lv_obj_align(obj, nullptr, LV_ALIGN_CENTER, point.x - center, point.y - center);
  }

  int16_t AngleBetween(int16_t a, int16_t b) {
    const int16_t difference = std::abs(a - b) % 360;
    return std::min<int16_t>(difference, 360 - difference);
  }

  void CreateTicks(uint16_t count, lv_coord_t length, lv_coord_t width, lv_color_t color) {
    lv_obj_t* ticks = lv_linemeter_create(lv_scr_act(), nullptr);
    lv_linemeter_set_scale(ticks, 360 - 360 / count, count);
    lv_linemeter_set_angle_offset(ticks, 180 - 180 / count);
    lv_obj_set_size(ticks, LV_HOR_RES, LV_VER_RES);
    lv_obj_align(ticks, nullptr, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_local_bg_opa(ticks, LV_LINEMETER_PART_MAIN, LV_STATE_DEFAULT, LV_OPA_TRANSP);
    lv_obj_set_style_local_scale_width(ticks, LV_LINEMETER_PART_MAIN, LV_STATE_DEFAULT, length);
    lv_obj_set_style_local_scale_end_line_width(ticks, LV_LINEMETER_PART_MAIN, LV_STATE_DEFAULT, width);
    lv_obj_set_style_local_scale_end_color(ticks, LV_LINEMETER_PART_MAIN, LV_STATE_DEFAULT, color);
  }

  lv_obj_t* CreateDot(lv_coord_t size, lv_color_t color) {
    lv_obj_t* dot = lv_obj_create(lv_scr_act(), nullptr);
    lv_obj_set_size(dot, size, size);
    lv_obj_set_style_local_radius(dot, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, LV_RADIUS_CIRCLE);
    lv_obj_set_style_local_bg_color(dot, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, color);
    return dot;
  }

  lv_obj_t* CreateHand(lv_coord_t width, lv_color_t color) {
    lv_obj_t* hand = lv_line_create(lv_scr_act(), nullptr);
    lv_obj_set_style_local_line_width(hand, LV_LINE_PART_MAIN, LV_STATE_DEFAULT, width);
    lv_obj_set_style_local_line_color(hand, LV_LINE_PART_MAIN, LV_STATE_DEFAULT, color);
    lv_obj_set_style_local_line_rounded(hand, LV_LINE_PART_MAIN, LV_STATE_DEFAULT, true);
    return hand;
  }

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

  CreateTicks(60, 5, 2, LV_COLOR_GRAY);
  CreateTicks(12, 10, 4, LV_COLOR_WHITE);
  for (uint8_t hour = 1; hour <= 12; hour++) {
    lv_obj_t* number = lv_label_create(lv_scr_act(), nullptr);
    lv_obj_set_style_local_text_font(number, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, &jetbrains_mono_bold_28);
    lv_label_set_text_fmt(number, "%d", hour);
    PlaceOnDial(number, numberRadius, hour * 30);
  }
  startDot = CreateDot(dotSize, KidsStyle::yellow);
  icon = lv_label_create(lv_scr_act(), nullptr);
  hourHand = CreateHand(12, hourColor);
  minuteHand = CreateHand(8, LV_COLOR_WHITE);
  lv_obj_align(CreateDot(18, LV_COLOR_WHITE), nullptr, LV_ALIGN_CENTER, 0, 0);

  lv_obj_t* button = lv_obj_create(lv_scr_act(), nullptr);
  lv_obj_set_size(button, LV_HOR_RES, LV_VER_RES);
  lv_obj_align(button, nullptr, LV_ALIGN_CENTER, 0, 0);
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

  MoveHands();
  batteryIcon.SetBatteryPercentage(batteryController.PercentRemaining());
  lv_obj_set_hidden(charging, !batteryController.IsPowerPresent());
  ShowRoutine();
}

void WatchFaceKids::MoveHands() {
  const uint16_t minute = dateTimeController.Hours() * 60 + dateTimeController.Minutes();
  if (minute == shownMinute) {
    return;
  }
  shownMinute = minute;
  hourPoints = {OnDial(0, 0), OnDial(hourLength, minute / 2 % 360)};
  minutePoints = {OnDial(0, 0), OnDial(minuteLength, minute % 60 * 6)};
  lv_line_set_points(hourHand, hourPoints.data(), hourPoints.size());
  lv_line_set_points(minuteHand, minutePoints.data(), minutePoints.size());
}

void WatchFaceKids::ShowRoutine() {
  const auto view = routineController.GetView();
  uint8_t iconId = 0;
  lv_color_t color = LV_COLOR_WHITE;
  bool startsSoon = false;
  if (view.phase == Controllers::Routine::View::Phase::Running) {
    iconId = view.icon;
    color = view.remainingSeconds > 0 ? KidsStyle::StepColor(view.color) : KidsStyle::orange;
  } else if (view.nextStart && *view.nextStart < shownMinute + previewMinutes) {
    iconId = view.nextIcon;
    color = KidsStyle::yellow;
    startsSoon = true;
    PlaceOnDial(startDot, ringRadius, *view.nextStart % 60 * 6);
  } else if (view.starToday) {
    iconId = KidsStyle::iconStar;
    color = KidsStyle::yellow;
  }
  lv_obj_set_hidden(startDot, !startsSoon);
  lv_obj_set_hidden(icon, iconId == 0);
  if (iconId == 0) {
    return;
  }
  KidsStyle::SetIcon(icon, kids_icons_48, iconId);
  KidsStyle::SetColor(icon, color);

  // Below, above, left or right of the middle: wherever the hands are farthest away
  int16_t best = 180;
  int16_t bestDistance = -1;
  for (int16_t angle : {180, 0, 270, 90}) {
    const int16_t distance = std::min(AngleBetween(angle, shownMinute / 2 % 360), AngleBetween(angle, shownMinute % 60 * 6));
    if (distance > bestDistance) {
      best = angle;
      bestDistance = distance;
    }
  }
  PlaceOnDial(icon, iconRadius, best);
}

void WatchFaceKids::OnTap() {
  if (routineController.GetView().phase == Controllers::Routine::View::Phase::Running) {
    app.StartApp(Apps::Routine, DisplayApp::FullRefreshDirections::Up);
  }
}
