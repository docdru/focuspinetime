#include "displayapp/screens/WatchFaceKids.h"
#include <algorithm>
#include <cstdlib>
#include "components/battery/BatteryController.h"
#include "components/datetime/DateTimeController.h"
#include "components/motor/MotorController.h"
#include "components/routine/RoutineController.h"
#include "displayapp/screens/KidsStyle.h"
#include "displayapp/screens/Symbols.h"

using namespace Pinetime::Applications::Screens;
using Pinetime::Controllers::Routine::View;
using Pinetime::Controllers::Routine::Wedge;

namespace {
  constexpr uint32_t stepPictureMilliseconds = 1800;
  constexpr uint32_t checkMilliseconds = 1200;
  constexpr uint32_t finishMilliseconds = 8000;

  constexpr int16_t center = 120; // of the 240 x 240 screen
  constexpr int16_t dialRadius = 119;
  constexpr int16_t ringWidth = 18;
  constexpr int16_t numberRadius = 84;
  constexpr int16_t hourLength = 48;
  constexpr int16_t minuteLength = 100;
  constexpr int16_t iconRadius = 44;
  constexpr int16_t iconSize = 58;
  constexpr uint32_t secondsPerDegree = 10; // of the long hand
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

  int16_t MinuteAngle(uint32_t second) {
    return second / secondsPerDegree % 360;
  }

  int16_t HourAngle(uint32_t second) {
    return second / 120 % 360;
  }

  int16_t AngleBetween(int16_t a, int16_t b) {
    const int16_t difference = std::abs(a - b) % 360;
    return std::min<int16_t>(difference, 360 - difference);
  }

  bool Covers(const Wedge& wedge, int16_t angle) {
    const uint32_t length = (wedge.to - wedge.from) / secondsPerDegree;
    return static_cast<uint32_t>((angle - MinuteAngle(wedge.from) + 360) % 360) <= length;
  }

  lv_color_t ColorOf(const Wedge& wedge) {
    return wedge.kind == Wedge::Kind::Overdue ? KidsStyle::orange : KidsStyle::StepColor(wedge.color);
  }

  lv_obj_t* CreateHand(lv_coord_t width, lv_color_t color) {
    lv_obj_t* hand = lv_line_create(lv_scr_act(), nullptr);
    lv_obj_set_style_local_line_width(hand, LV_LINE_PART_MAIN, LV_STATE_DEFAULT, width);
    lv_obj_set_style_local_line_color(hand, LV_LINE_PART_MAIN, LV_STATE_DEFAULT, color);
    lv_obj_set_style_local_line_rounded(hand, LV_LINE_PART_MAIN, LV_STATE_DEFAULT, true);
    return hand;
  }

  lv_design_res_t DialDesign(lv_obj_t* obj, const lv_area_t* clip, lv_design_mode_t mode) {
    if (mode == LV_DESIGN_COVER_CHK) {
      return LV_DESIGN_RES_NOT_COVER;
    }
    if (mode == LV_DESIGN_DRAW_MAIN) {
      static_cast<const WatchFaceKids*>(obj->user_data)->DrawDial(obj, clip);
    }
    return LV_DESIGN_RES_OK;
  }

  void TapHandler(lv_obj_t* obj, lv_event_t event) {
    if (event == LV_EVENT_CLICKED) {
      static_cast<WatchFaceKids*>(obj->user_data)->OnTap();
    }
  }
}

WatchFaceKids::WatchFaceKids(Controllers::DateTime& dateTimeController,
                             const Controllers::Battery& batteryController,
                             Controllers::RoutineController& routineController,
                             Controllers::MotorController& motorController)
  : dateTimeController {dateTimeController},
    batteryController {batteryController},
    routineController {routineController},
    motorController {motorController},
    batteryIcon(true) {
  dialObject = lv_obj_create(lv_scr_act(), nullptr);
  lv_obj_set_size(dialObject, LV_HOR_RES, LV_VER_RES);
  lv_obj_align(dialObject, nullptr, LV_ALIGN_CENTER, 0, 0);
  dialObject->user_data = this;
  lv_obj_set_design_cb(dialObject, DialDesign);

  batteryIcon.Create(lv_scr_act());
  lv_obj_align(batteryIcon.GetObject(), nullptr, LV_ALIGN_IN_TOP_RIGHT, -4, 4);
  charging = lv_label_create(lv_scr_act(), nullptr);
  lv_label_set_text_static(charging, Symbols::plug);
  lv_obj_align(charging, nullptr, LV_ALIGN_IN_TOP_LEFT, 4, 4);

  for (uint8_t i = 0; i < numbers.size(); i++) {
    numbers[i] = lv_label_create(lv_scr_act(), nullptr);
    lv_obj_set_style_local_text_font(numbers[i], LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, &jetbrains_mono_bold_28);
    lv_label_set_text_fmt(numbers[i], "%d", i + 1);
    PlaceOnDial(numbers[i], numberRadius, (i + 1) * 30);
  }

  icon = lv_label_create(lv_scr_act(), nullptr);
  lv_label_set_long_mode(icon, LV_LABEL_LONG_CROP);
  lv_label_set_align(icon, LV_LABEL_ALIGN_CENTER);
  lv_obj_set_size(icon, iconSize, iconSize);
  lv_obj_set_style_local_pad_top(icon, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, (iconSize - 48) / 2);
  lv_obj_set_style_local_bg_opa(icon, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, LV_OPA_COVER);
  lv_obj_set_style_local_bg_color(icon, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, LV_COLOR_BLACK);
  lv_obj_set_style_local_radius(icon, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, LV_RADIUS_CIRCLE);

  hourHand = {CreateHand(18, LV_COLOR_BLACK), CreateHand(12, hourColor)};
  minuteHand = {CreateHand(13, LV_COLOR_BLACK), CreateHand(7, LV_COLOR_WHITE)};
  lv_obj_t* hub = lv_obj_create(lv_scr_act(), nullptr);
  lv_obj_set_size(hub, 18, 18);
  lv_obj_align(hub, nullptr, LV_ALIGN_CENTER, 0, 0);
  lv_obj_set_style_local_radius(hub, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, LV_RADIUS_CIRCLE);
  lv_obj_set_style_local_bg_color(hub, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, LV_COLOR_WHITE);

  picture = lv_obj_create(lv_scr_act(), nullptr);
  lv_obj_set_size(picture, LV_HOR_RES, LV_VER_RES);
  lv_obj_align(picture, nullptr, LV_ALIGN_CENTER, 0, 0);
  lv_obj_set_style_local_bg_color(picture, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, LV_COLOR_BLACK);
  lv_obj_set_style_local_radius(picture, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, LV_RADIUS_CIRCLE);
  lv_obj_set_style_local_border_width(picture, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, 16);
  lv_obj_set_hidden(picture, true);
  pictureIcon = lv_label_create(picture, nullptr);

  lv_obj_t* button = lv_obj_create(lv_scr_act(), nullptr);
  lv_obj_set_size(button, LV_HOR_RES, LV_VER_RES);
  lv_obj_align(button, nullptr, LV_ALIGN_CENTER, 0, 0);
  lv_obj_set_style_local_bg_opa(button, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, LV_OPA_TRANSP);
  button->user_data = this;
  lv_obj_set_event_cb(button, TapHandler);

  taskRefresh = lv_task_create(RefreshTaskCallback, 100, LV_TASK_PRIO_MID, this);
  Refresh();
}

WatchFaceKids::~WatchFaceKids() {
  lv_task_del(taskRefresh);
  lv_obj_clean(lv_scr_act());
}

void WatchFaceKids::DrawDial(const lv_obj_t* obj, const lv_area_t* clip) const {
  const lv_coord_t x = obj->coords.x1 + center;
  const lv_coord_t y = obj->coords.y1 + center;
  const auto line = [&](int16_t angle, int16_t inner, int16_t outer, lv_coord_t width, lv_color_t color) {
    lv_draw_line_dsc_t style;
    lv_draw_line_dsc_init(&style);
    style.width = width;
    style.color = color;
    lv_point_t from = OnDial(inner, angle);
    lv_point_t to = OnDial(outer, angle);
    from = {static_cast<lv_coord_t>(from.x - center + x), static_cast<lv_coord_t>(from.y - center + y)};
    to = {static_cast<lv_coord_t>(to.x - center + x), static_cast<lv_coord_t>(to.y - center + y)};
    lv_draw_line(&from, &to, clip, &style);
  };

  for (uint8_t i = 0; i < dial.count; i++) {
    const auto& wedge = dial.wedges[i];
    lv_draw_line_dsc_t style;
    lv_draw_line_dsc_init(&style);
    style.width = wedge.kind == Wedge::Kind::Ahead ? ringWidth : dialRadius;
    style.color = ColorOf(wedge);
    // LVGL counts from three o'clock
    const uint16_t start = (MinuteAngle(wedge.from) + 270) % 360;
    const uint16_t length = std::min<uint32_t>((wedge.to - wedge.from) / secondsPerDegree, 359);
    if (length > 0) {
      lv_draw_arc(x, y, dialRadius, start, (start + length) % 360, clip, &style);
    }
  }
  for (uint8_t i = 1; i < dial.count; i++) {
    line(MinuteAngle(dial.wedges[i].from), dialRadius - ringWidth, dialRadius, 3, LV_COLOR_BLACK);
  }
  for (uint8_t minute = 0; minute < 60; minute++) {
    const int16_t angle = minute * 6;
    const bool colored = std::any_of(dial.wedges.begin(), dial.wedges.begin() + dial.count, [angle](const Wedge& wedge) {
      return Covers(wedge, angle);
    });
    if (minute % 5 == 0) {
      line(angle, dialRadius - 10, dialRadius, 4, colored ? LV_COLOR_BLACK : LV_COLOR_WHITE);
    } else {
      line(angle, dialRadius - 5, dialRadius, 2, colored ? LV_COLOR_BLACK : LV_COLOR_GRAY);
    }
  }
}

void WatchFaceKids::Refresh() {
  if (pictureLength > 0 && lv_tick_elaps(pictureStart) >= pictureLength) {
    HidePicture();
  }
  dateTimeController.CurrentDateTime(); // updates the fields below
  if (dateTimeController.Seconds() == shownSecond) {
    return;
  }
  shownSecond = dateTimeController.Seconds();
  const uint32_t now = (dateTimeController.Hours() * 60 + dateTimeController.Minutes()) * 60 + shownSecond;

  ShowDial();
  if (now / secondsPerDegree != shownTenSeconds) {
    shownTenSeconds = now / secondsPerDegree;
    MoveHands(now);
  }
  ShowRoutine(routineController.GetView(), now);
  batteryIcon.SetBatteryPercentage(batteryController.PercentRemaining());
  lv_obj_set_hidden(charging, !batteryController.IsPowerPresent());
}

void WatchFaceKids::ShowDial() {
  auto next = routineController.GetDial();
  for (uint8_t i = 0; i < next.count; i++) {
    next.wedges[i].from -= next.wedges[i].from % secondsPerDegree;
    next.wedges[i].to -= next.wedges[i].to % secondsPerDegree;
  }
  if (next.count == dial.count && next.wedges == dial.wedges) {
    return; // drawing the whole dial is slow
  }
  dial = next;
  lv_obj_invalidate(dialObject);
  for (uint8_t i = 0; i < numbers.size(); i++) {
    const bool colored = std::any_of(dial.wedges.begin(), dial.wedges.begin() + dial.count, [i](const Wedge& wedge) {
      // The whole number, not only its middle: black disappears beside the wedge
      const int16_t angle = (i + 1) * 30;
      return wedge.kind != Wedge::Kind::Ahead && Covers(wedge, (angle - 9) % 360) && Covers(wedge, (angle + 9) % 360);
    });
    KidsStyle::SetColor(numbers[i], colored ? LV_COLOR_BLACK : LV_COLOR_WHITE);
  }
}

void WatchFaceKids::MoveHands(uint32_t secondOfDay) {
  hourPoints = {OnDial(0, 0), OnDial(hourLength, HourAngle(secondOfDay))};
  minutePoints = {OnDial(0, 0), OnDial(minuteLength, MinuteAngle(secondOfDay))};
  for (auto* hand : hourHand) {
    lv_line_set_points(hand, hourPoints.data(), hourPoints.size());
  }
  for (auto* hand : minuteHand) {
    lv_line_set_points(hand, minutePoints.data(), minutePoints.size());
  }
}

void WatchFaceKids::ShowRoutine(const View& view, uint32_t secondOfDay) {
  uint8_t iconId = 0;
  lv_color_t color = KidsStyle::yellow;
  if (view.phase == View::Phase::Running) {
    iconId = view.icon;
    color = view.remainingSeconds >= 0 ? KidsStyle::StepColor(view.color) : KidsStyle::orange;
    if (view.stepIndex != shownStep && !pictureIsPraise) {
      shownStep = view.stepIndex;
      ShowPicture(view.icon, color, stepPictureMilliseconds, false);
    }
  } else {
    shownStep = -1;
    if (dial.count > 0) {
      iconId = view.nextIcon; // starts within the hour
    } else if (view.starToday) {
      iconId = KidsStyle::iconStar;
    }
  }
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
    const int16_t distance = std::min(AngleBetween(angle, HourAngle(secondOfDay)), AngleBetween(angle, MinuteAngle(secondOfDay)));
    if (distance > bestDistance) {
      best = angle;
      bestDistance = distance;
    }
  }
  PlaceOnDial(icon, iconRadius, best);
}

void WatchFaceKids::ShowPicture(uint8_t iconId, lv_color_t color, uint32_t milliseconds, bool praise) {
  pictureStart = lv_tick_get();
  pictureLength = milliseconds;
  pictureIsPraise = praise;
  KidsStyle::SetIcon(pictureIcon, kids_icons_96, iconId);
  KidsStyle::SetColor(pictureIcon, color);
  lv_obj_align(pictureIcon, nullptr, LV_ALIGN_CENTER, 0, 0);
  lv_obj_set_style_local_border_color(picture, LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, color);
  lv_obj_set_hidden(picture, false);
}

void WatchFaceKids::HidePicture() {
  pictureLength = 0;
  pictureIsPraise = false;
  lv_obj_set_hidden(picture, true);
  shownSecond = 255; // the next step's picture follows at once
}

void WatchFaceKids::OnTap() {
  if (pictureLength > 0) {
    // Not a finished step, so that a double tap can't skip one
    if (!pictureIsPraise) {
      HidePicture();
    }
    return;
  }
  if (!routineController.CompleteCurrentStep()) {
    return;
  }
  const auto view = routineController.GetView();
  if (view.phase == View::Phase::Running) {
    ShowPicture(KidsStyle::iconCheck, KidsStyle::green, checkMilliseconds, true);
    motorController.RunPattern(1, 60, 0);
  } else {
    ShowPicture(view.starToday ? KidsStyle::iconStar : KidsStyle::iconCheck,
                view.starToday ? KidsStyle::yellow : KidsStyle::green,
                finishMilliseconds,
                true);
    motorController.RunPattern(5, 60, 160);
  }
}

bool WatchFaceKids::OnTouchEvent(TouchEvents event) {
  return event != TouchEvents::Tap; // swipes do nothing
}
