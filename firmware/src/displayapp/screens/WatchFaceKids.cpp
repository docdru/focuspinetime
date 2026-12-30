#include "displayapp/screens/WatchFaceKids.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include "components/battery/BatteryController.h"
#include "components/datetime/DateTimeController.h"
#include "components/motor/MotorController.h"
#include "components/routine/RoutineController.h"
#include "displayapp/screens/KidsStyle.h"
#include "displayapp/screens/Symbols.h"

using namespace Pinetime::Applications::Screens;
using namespace Pinetime::Controllers::Routine;

namespace {
  constexpr uint32_t pauseMilliseconds = 400;
  constexpr uint32_t checkMilliseconds = 1000;
  constexpr uint32_t doneMilliseconds = 3000;
  constexpr uint32_t endMilliseconds = 8000;

  constexpr int16_t size = 240; // of the screen
  constexpr int16_t center = size / 2;
  constexpr int16_t dialRadius = 119;
  constexpr int16_t ringWidth = 18;
  constexpr int16_t numberRadius = 84;
  constexpr int16_t iconRadius = 44;
  constexpr uint32_t secondsPerDegree = 10; // of the long hand
  constexpr lv_color_t hourColor = LV_COLOR_MAKE(0x6d, 0xb3, 0xf2);

  // Places on the screens with buttons
  constexpr lv_area_t yesButton {6, 128, 115, 233};
  constexpr lv_area_t notYetButton {124, 128, 233, 233};
  constexpr lv_point_t door {70, 78};
  constexpr int16_t doorRadius = 60;
  constexpr int16_t openTop = 164;
  constexpr int16_t openSize = 68;
  constexpr int16_t openStride = 78;

  /** @param angle degrees clockwise from twelve o'clock */
  lv_point_t OnCircle(lv_point_t middle, int16_t radius, int16_t angle) {
    const auto scale = [radius](int16_t trigo) {
      return static_cast<lv_coord_t>((radius * static_cast<int32_t>(trigo)) / LV_TRIGO_SIN_MAX);
    };
    return {static_cast<lv_coord_t>(middle.x + scale(_lv_trigo_sin(angle))),
            static_cast<lv_coord_t>(middle.y - scale(_lv_trigo_sin(angle + 90)))};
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

  bool Contains(const lv_area_t& area, lv_point_t point) {
    return point.x >= area.x1 && point.x <= area.x2 && point.y >= area.y1 && point.y <= area.y2;
  }

  lv_area_t OpenButton(uint8_t index, uint8_t count) {
    const auto x = static_cast<lv_coord_t>(center - (count * openStride - (openStride - openSize)) / 2 + index * openStride);
    return {x, openTop, static_cast<lv_coord_t>(x + openSize - 1), openTop + openSize - 1};
  }

  lv_color_t SliceColor(uint8_t color) {
    return color == wakeColor ? KidsStyle::yellow : KidsStyle::StepColor(color);
  }

  void Box(const lv_area_t* clip, const lv_area_t& area, lv_color_t color, lv_coord_t radius = 0, lv_opa_t opacity = LV_OPA_COVER) {
    lv_draw_rect_dsc_t style;
    lv_draw_rect_dsc_init(&style);
    style.bg_color = color;
    style.bg_opa = opacity;
    style.radius = radius;
    lv_draw_rect(&area, clip, &style);
  }

  void Fade(const lv_area_t* clip, const lv_area_t& area, lv_color_t top, lv_color_t bottom) {
    lv_draw_rect_dsc_t style;
    lv_draw_rect_dsc_init(&style);
    style.bg_color = top;
    style.bg_grad_color = bottom;
    style.bg_grad_dir = LV_GRAD_DIR_VER;
    lv_draw_rect(&area, clip, &style);
  }

  void Disc(const lv_area_t* clip, lv_point_t middle, int16_t radius, lv_color_t color, lv_opa_t opacity = LV_OPA_COVER) {
    const lv_area_t area {static_cast<lv_coord_t>(middle.x - radius),
                          static_cast<lv_coord_t>(middle.y - radius),
                          static_cast<lv_coord_t>(middle.x + radius),
                          static_cast<lv_coord_t>(middle.y + radius)};
    Box(clip, area, color, LV_RADIUS_CIRCLE, opacity);
  }

  void Line(const lv_area_t* clip, lv_point_t from, lv_point_t to, lv_coord_t width, lv_color_t color, bool round = false) {
    lv_draw_line_dsc_t style;
    lv_draw_line_dsc_init(&style);
    style.width = width;
    style.color = color;
    style.round_start = round;
    style.round_end = round;
    lv_draw_line(&from, &to, clip, &style);
  }

  /** A part of a ring between two times, an hour being the whole ring. */
  void Arc(const lv_area_t* clip, lv_point_t middle, int16_t outer, int16_t width, uint32_t from, uint32_t to, lv_color_t color) {
    const uint32_t length = std::min<uint32_t>(to / secondsPerDegree - from / secondsPerDegree, 359);
    if (length == 0) {
      return;
    }
    lv_draw_line_dsc_t style;
    lv_draw_line_dsc_init(&style);
    style.width = width;
    style.color = color;
    // LVGL counts from three o'clock
    const uint16_t start = (MinuteAngle(from) + 270) % 360;
    lv_draw_arc(middle.x, middle.y, outer, start, (start + length) % 360, clip, &style);
  }

  void Text(const lv_area_t* clip, const char* text, const lv_font_t& font, lv_point_t middle, lv_color_t color) {
    lv_point_t extent;
    _lv_txt_get_size(&extent, text, &font, 0, 0, LV_COORD_MAX, LV_TXT_FLAG_NONE);
    const lv_area_t area {static_cast<lv_coord_t>(middle.x - extent.x / 2),
                          static_cast<lv_coord_t>(middle.y - extent.y / 2),
                          static_cast<lv_coord_t>(middle.x - extent.x / 2 + extent.x),
                          static_cast<lv_coord_t>(middle.y - extent.y / 2 + extent.y)};
    lv_draw_label_dsc_t style;
    lv_draw_label_dsc_init(&style);
    style.font = &font;
    style.color = color;
    lv_draw_label(&area, clip, &style, text, nullptr);
  }

  void Icon(const lv_area_t* clip, uint8_t id, const lv_font_t& font, lv_point_t middle, lv_color_t color) {
    Text(clip, KidsStyle::TextOf(font, id).data(), font, middle, color);
  }

  void Hand(const lv_area_t* clip, int16_t angle, int16_t length, lv_coord_t width, lv_color_t color) {
    const lv_point_t from {center, center};
    const auto to = OnCircle(from, length, angle);
    Line(clip, from, to, width + 6, LV_COLOR_BLACK, true); // an edge, to stand out from the colors
    Line(clip, from, to, width, color, true);
  }

  constexpr lv_area_t screenArea {0, 0, size - 1, size - 1};

  lv_design_res_t Design(lv_obj_t* obj, const lv_area_t* clip, lv_design_mode_t mode) {
    if (mode == LV_DESIGN_COVER_CHK) {
      return LV_DESIGN_RES_COVER;
    }
    if (mode == LV_DESIGN_DRAW_MAIN) {
      static_cast<const WatchFaceKids*>(obj->user_data)->Draw(clip);
    }
    return LV_DESIGN_RES_OK;
  }

  void TapHandler(lv_obj_t* obj, lv_event_t event) {
    if (event == LV_EVENT_CLICKED) {
      lv_point_t point;
      lv_indev_get_point(lv_indev_get_act(), &point);
      static_cast<WatchFaceKids*>(obj->user_data)->OnTap(point);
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
  canvas = lv_obj_create(lv_scr_act(), nullptr);
  lv_obj_set_size(canvas, size, size);
  lv_obj_set_pos(canvas, 0, 0);
  canvas->user_data = this;
  lv_obj_set_design_cb(canvas, Design);
  lv_obj_set_event_cb(canvas, TapHandler);

  batteryIcon.Create(lv_scr_act());
  lv_obj_align(batteryIcon.GetObject(), nullptr, LV_ALIGN_IN_TOP_RIGHT, -4, 4);
  charging = lv_label_create(lv_scr_act(), nullptr);
  lv_label_set_text_static(charging, Symbols::plug);
  lv_obj_align(charging, nullptr, LV_ALIGN_IN_TOP_LEFT, 4, 4);

  taskRefresh = lv_task_create(RefreshTaskCallback, 100, LV_TASK_PRIO_MID, this);
  Refresh();
}

WatchFaceKids::~WatchFaceKids() {
  lv_task_del(taskRefresh);
  lv_obj_clean(lv_scr_act());
}

void WatchFaceKids::Refresh() {
  if (praise != Praise::None && lv_tick_elaps(praiseStart) >= praiseLength) {
    praise = Praise::None;
    lv_obj_invalidate(canvas);
    shownSecond = 255;
  }
  dateTimeController.CurrentDateTime(); // updates the fields below
  if (dateTimeController.Seconds() == shownSecond) {
    return;
  }
  shownSecond = dateTimeController.Seconds();
  const uint32_t now = (dateTimeController.Hours() * 60 + dateTimeController.Minutes()) * 60 + shownSecond;

  // Drawing the whole screen is slow, so only when something moves that can be seen
  auto nextView = routineController.GetView();
  nextView.sunrise &= 0xfc;
  auto nextDial = routineController.GetDial();
  nextDial.now -= nextDial.now % secondsPerDegree;
  if (nextView != view || nextDial != dial || now / secondsPerDegree != tenSeconds) {
    view = nextView;
    dial = nextDial;
    tenSeconds = now / secondsPerDegree;
    lv_obj_invalidate(canvas);
  }

  // The colored screens have no room for them
  const bool plainClock = view.phase == Phase::Idle && praise != Praise::End && praise != Praise::Done;
  batteryIcon.SetBatteryPercentage(batteryController.PercentRemaining());
  lv_obj_set_hidden(batteryIcon.GetObject(), !plainClock);
  lv_obj_set_hidden(charging, !plainClock || !batteryController.IsPowerPresent());
}

void WatchFaceKids::Draw(const lv_area_t* clip) const {
  if (praise == Praise::End) {
    DrawEnd(clip);
    return;
  }
  if (praise == Praise::Done) {
    Box(clip, screenArea, KidsStyle::green);
    Icon(clip, KidsStyle::iconCheck, kids_icons_96, {center, center}, LV_COLOR_WHITE);
    return;
  }
  switch (view.phase) {
    case Phase::Idle:
    case Phase::Run:
      DrawClock(clip);
      break;
    case Phase::Wake:
      DrawSunrise(clip);
      break;
    case Phase::Ask:
      DrawQuestion(clip);
      break;
    case Phase::Late:
      DrawLate(clip);
      break;
  }
}

void WatchFaceKids::DrawClock(const lv_area_t* clip) const {
  constexpr lv_point_t middle {center, center};
  const uint32_t now = tenSeconds * secondsPerDegree;
  Box(clip, screenArea, LV_COLOR_BLACK);

  // What is left of the routine
  const auto left = [this, now](const Slice& slice) {
    return dial.checklist ? slice.from : std::max(slice.from, now);
  };
  const auto ahead = [this, now](const Slice& slice) {
    return dial.checklist ? !slice.done : slice.to > now;
  };
  for (uint8_t i = 0; i < dial.count; i++) {
    const auto& slice = dial.slices[i];
    if (ahead(slice)) {
      Arc(clip, middle, dialRadius, ringWidth, left(slice), slice.to, SliceColor(slice.color));
      if (dial.checklist || slice.from > now) {
        const int16_t start = MinuteAngle(slice.from);
        Line(clip, OnCircle(middle, dialRadius - ringWidth, start), OnCircle(middle, dialRadius, start), 3, LV_COLOR_BLACK);
      }
    }
  }
  for (int16_t minute = 0; minute < 60; minute++) {
    const int16_t angle = minute * 6;
    const bool five = minute % 5 == 0;
    const bool colored = std::any_of(dial.slices.begin(), dial.slices.begin() + dial.count, [&](const Slice& slice) {
      return ahead(slice) &&
             static_cast<uint32_t>((angle - MinuteAngle(left(slice)) + 360) % 360) <= (slice.to - left(slice)) / secondsPerDegree;
    });
    Line(clip,
         OnCircle(middle, five ? 109 : 114, angle),
         OnCircle(middle, dialRadius, angle),
         five ? 4 : 2,
         colored ? LV_COLOR_BLACK
         : five  ? LV_COLOR_WHITE
                 : LV_COLOR_GRAY);
  }
  for (int16_t hour = 1; hour <= 12; hour++) {
    char text[4];
    std::snprintf(text, sizeof(text), "%d", hour);
    Text(clip, text, jetbrains_mono_bold_28, OnCircle(middle, numberRadius, hour * 30), LV_COLOR_WHITE);
  }

  uint8_t icon = 0;
  lv_color_t color = KidsStyle::yellow;
  if (praise == Praise::Check) {
    icon = KidsStyle::iconCheck;
    color = KidsStyle::brightGreen;
  } else if (view.phase == Phase::Run) {
    icon = view.icon;
    color = view.active ? KidsStyle::StepColor(view.color) : KidsStyle::dimmed;
  } else if (view.starToday) {
    icon = KidsStyle::iconStar;
  }
  if (icon != 0) {
    // Below, above, left or right of the middle: wherever the hands are farthest away
    const auto distance = [now](int16_t angle) {
      return std::min(AngleBetween(angle, HourAngle(now)), AngleBetween(angle, MinuteAngle(now)));
    };
    int16_t best = 180;
    for (int16_t angle : {0, 270, 90}) {
      best = distance(angle) > distance(best) ? angle : best;
    }
    const auto place = OnCircle(middle, iconRadius, best);
    Disc(clip, place, 29, LV_COLOR_BLACK);
    Icon(clip, icon, kids_icons_48, place, color);
  }
  Hand(clip, HourAngle(now), 48, 12, hourColor);
  Hand(clip, MinuteAngle(now), 100, 7, LV_COLOR_WHITE);
  Disc(clip, middle, 9, LV_COLOR_WHITE);
}

void WatchFaceKids::DrawSunrise(const lv_area_t* clip) const {
  const auto risen = [this](lv_color_t night, lv_color_t day) {
    return lv_color_mix(day, night, view.sunrise);
  };
  const auto horizon = risen(LV_COLOR_MAKE(0x3a, 0x2b, 0x5c), LV_COLOR_MAKE(0xff, 0xc4, 0x8c));
  Fade(clip, {0, 0, size - 1, center - 1}, risen(LV_COLOR_MAKE(0x14, 0x1b, 0x3a), LV_COLOR_MAKE(0x6f, 0xa8, 0xdc)), horizon);
  Fade(clip, {0, center, size - 1, size - 1}, horizon, risen(LV_COLOR_MAKE(0x5c, 0x3a, 0x4f), LV_COLOR_MAKE(0xff, 0xe6, 0xb0)));
  const lv_point_t sun {center, static_cast<lv_coord_t>(228 - 132 * view.sunrise / 255)};
  Disc(clip, sun, 67, LV_COLOR_MAKE(0xff, 0xd2, 0x7a), LV_OPA_20);
  Disc(clip, sun, 46, LV_COLOR_MAKE(0xff, 0xc9, 0x5a), LV_OPA_40);
  Disc(clip, sun, 31, LV_COLOR_MAKE(0xff, 0xb9, 0x38));
  Disc(clip, {36, 348}, 150, risen(LV_COLOR_MAKE(0x1e, 0x2a, 0x28), LV_COLOR_MAKE(0x6d, 0xaa, 0x5c)));
  Disc(clip, {204, 360}, 140, risen(LV_COLOR_MAKE(0x22, 0x33, 0x30), LV_COLOR_MAKE(0x7f, 0xbf, 0x6a)));
}

void WatchFaceKids::DrawQuestion(const lv_area_t* clip) const {
  Box(clip, screenArea, KidsStyle::cream);
  constexpr lv_point_t corner {26, 26};
  for (uint8_t i = 0; i < dial.count; i++) {
    if (dial.checklist && dial.slices[i].done) {
      continue;
    }
    Arc(clip,
        corner,
        22,
        9,
        std::max(dial.slices[i].from, dial.now),
        std::max(dial.slices[i].to, dial.now),
        SliceColor(dial.slices[i].color));
  }
  if (!dial.checklist) {
    Line(clip, corner, OnCircle(corner, 22, MinuteAngle(dial.now)), 2, KidsStyle::ink);
  }

  Icon(clip, view.askIcon, kids_icons_96, {98, 66}, KidsStyle::ink);
  Icon(clip, KidsStyle::iconQuestion, kids_icons_96, {184, 66}, LV_COLOR_MAKE(0x6b, 0x6b, 0x70));
  Box(clip, yesButton, KidsStyle::green, 22);
  Icon(clip, KidsStyle::iconCheck, kids_icons_96, {61, 181}, LV_COLOR_WHITE);
  Box(clip, notYetButton, KidsStyle::amber, 22);
  Icon(clip, KidsStyle::iconNotYet, kids_icons_96, {179, 181}, LV_COLOR_WHITE);
}

void WatchFaceKids::DrawLate(const lv_area_t* clip) const {
  Box(clip, screenArea, KidsStyle::orange);
  Disc(clip, door, doorRadius, LV_COLOR_WHITE);
  Icon(clip, view.doorIcon, kids_icons_96, door, KidsStyle::ink);
  char late[8];
  std::snprintf(late, sizeof(late), "+%u", view.lateMinutes);
  Text(clip, late, jetbrains_mono_42, {186, 80}, LV_COLOR_WHITE);
  for (uint8_t i = 0; i < view.openCount; i++) {
    const auto area = OpenButton(i, view.openCount);
    Box(clip, area, LV_COLOR_MAKE(0xff, 0xf4, 0xe8), 16);
    Icon(clip, view.openIcons[i], kids_icons_48, {static_cast<lv_coord_t>(area.x1 + openSize / 2), openTop + openSize / 2}, KidsStyle::ink);
  }
}

void WatchFaceKids::DrawEnd(const lv_area_t* clip) const {
  if (!star) {
    Box(clip, screenArea, KidsStyle::cream);
    Icon(clip, KidsStyle::iconBye, kids_icons_96, {center, center}, KidsStyle::gold);
    return;
  }
  Fade(clip, screenArea, LV_COLOR_MAKE(0xff, 0xf4, 0xc2), LV_COLOR_MAKE(0xff, 0xd6, 0x6b));
  const bool treat = stars > 0 && stars % starGoal == 0;
  const uint8_t collected = treat ? starGoal : stars % starGoal;
  Icon(clip, treat ? treatIcon : KidsStyle::iconStar, kids_icons_96, {center, 66}, KidsStyle::gold);
  constexpr uint8_t perRow = 7;
  if (starGoal <= perRow) {
    for (uint8_t i = 0; i < starGoal; i++) {
      const auto x = static_cast<lv_coord_t>(center + (2 * i - (starGoal - 1)) * 16);
      Icon(clip, i < collected ? KidsStyle::iconStar : KidsStyle::iconStarEmpty, kids_icons_28, {x, 146}, KidsStyle::gold);
    }
  } else {
    char text[12];
    std::snprintf(text, sizeof(text), "%u/%u", collected, starGoal);
    Text(clip, text, jetbrains_mono_bold_28, {center, 146}, KidsStyle::gold);
  }
  if (!treat) {
    Icon(clip, treatIcon, kids_icons_48, {center, 200}, KidsStyle::ink);
  }
}

void WatchFaceKids::Show(Praise next, uint32_t milliseconds) {
  praise = next;
  praiseStart = lv_tick_get();
  praiseLength = milliseconds;
}

void WatchFaceKids::Celebrate() {
  const auto next = routineController.GetView();
  const bool over = next.phase == Phase::Idle;
  star = over && next.lastStar;
  if (over && (star || view.kind == Kind::Morning)) {
    ShowEnd();
  } else if (over) {
    ShowDone();
  } else {
    ShowCheck();
  }
}

void WatchFaceKids::ShowDone() {
  Show(Praise::Done, doneMilliseconds);
  motorController.RunPattern(3, 60, 160);
}

void WatchFaceKids::ShowCheck() {
  // The next question of a checklist is on the screen at once
  const bool next = routineController.GetView().phase == Phase::Ask;
  Show(next ? Praise::Pause : Praise::Check, next ? pauseMilliseconds : checkMilliseconds);
  motorController.RunPattern(1, 60, 0);
}

void WatchFaceKids::ShowEnd() {
  const auto options = routineController.GetOptions();
  stars = routineController.GetRewards().stars;
  starGoal = std::max<uint8_t>(options.starGoal, 1);
  treatIcon = options.treatIcon;
  Show(Praise::End, endMilliseconds);
  motorController.RunPattern(5, 60, 160);
}

void WatchFaceKids::OnTap(lv_point_t point) {
  if (praise != Praise::None) {
    return; // so that a double tap doesn't hit what comes next
  }
  const auto complete = [this](uint8_t step) {
    if (routineController.CompleteStep(step)) {
      Celebrate();
    }
  };
  // What the child saw counts, not what may have changed since
  switch (view.phase) {
    case Phase::Wake:
      routineController.SkipSunrise();
      break;
    case Phase::Run:
      if (view.kind == Kind::Checklist) {
        if (routineController.OpenChecklist()) {
          Show(Praise::Pause, pauseMilliseconds);
        }
      } else if (view.active) {
        complete(view.step);
      }
      break;
    case Phase::Ask:
      if (Contains(yesButton, point) && routineController.Answer(true)) {
        Celebrate();
      } else if (Contains(notYetButton, point) && routineController.Answer(false)) {
        motorController.RunPattern(1, 60, 0);
        if (view.kind == Kind::Checklist) {
          Show(Praise::Pause, pauseMilliseconds);
        }
      }
      break;
    case Phase::Late: {
      const int32_t x = point.x - door.x;
      const int32_t y = point.y - door.y;
      if (x * x + y * y <= doorRadius * doorRadius) {
        complete(view.step);
        break;
      }
      for (uint8_t i = 0; i < view.openCount; i++) {
        if (Contains(OpenButton(i, view.openCount), point)) {
          complete(view.openSteps[i]);
        }
      }
      break;
    }
    case Phase::Idle:
      break;
  }
  shownSecond = 255;
  lv_obj_invalidate(canvas);
  Refresh();
}

bool WatchFaceKids::OnTouchEvent(TouchEvents event) {
  return event != TouchEvents::Tap; // swipes do nothing
}
