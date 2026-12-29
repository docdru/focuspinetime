#include "components/routine/Routine.h"
#include <algorithm>

using namespace Pinetime::Controllers::Routine;

namespace {
  constexpr size_t headerSize = 16;
  constexpr size_t entryHeaderSize = 10;
  constexpr size_t stepSize = 5;
  constexpr size_t questionSize = 3;
  constexpr size_t checksumSize = 4;
  constexpr uint16_t minutesPerDay = 24 * 60;
  constexpr uint32_t hour = 60 * 60;
  // A larger step of the clock means that somebody set the time
  constexpr uint32_t maxTickSeconds = 120;
  // The gentle signal while the sun rises, and the knock while the child is late
  constexpr uint32_t wakeSignalSeconds = 30;
  constexpr uint32_t lateSignalSeconds = 120;
  constexpr uint8_t iconWake = 67; // protocol/icons.json

  uint16_t Read16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0] | (p[1] << 8));
  }

  uint32_t Read32(const uint8_t* p) {
    return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<uint32_t>(p[3]) << 24);
  }

  void Write16(uint8_t* p, uint16_t v) {
    p[0] = v & 0xff;
    p[1] = v >> 8;
  }

  bool Between(uint8_t value, uint8_t low, uint8_t high) {
    return value >= low && value <= high;
  }
}

uint32_t Pinetime::Controllers::Routine::Crc32(const uint8_t* data, size_t size) {
  uint32_t crc = 0xffffffff;
  for (size_t i = 0; i < size; i++) {
    crc ^= data[i];
    for (int bit = 0; bit < 8; bit++) {
      crc = (crc >> 1) ^ ((crc & 1) != 0 ? 0xedb88320 : 0);
    }
  }
  return ~crc;
}

PlanError Engine::Validate(const uint8_t* data, size_t size) {
  if (size < headerSize + checksumSize || size > maxPlanSize) {
    return PlanError::Size;
  }
  if (data[0] != 'F' || data[1] != 'P') {
    return PlanError::Magic;
  }
  if (data[2] != formatVersion) {
    return PlanError::Version;
  }
  const size_t end = size - checksumSize;
  if (Crc32(data, end) != Read32(data + end)) {
    return PlanError::Checksum;
  }
  // Unknown flags and reserved bytes mean something this version can't do
  if ((data[8] & ~1) != 0 || data[14] == 0 || data[15] != 0) {
    return PlanError::Entry;
  }
  if (data[3] > maxEntries || data[9] > 60 || !Between(data[10], 1, 60) || data[11] > 10 || !Between(data[12], 1, 60) ||
      !Between(data[13], 1, 30)) {
    return PlanError::Entry;
  }
  size_t offset = headerSize;
  uint32_t previousEnd = 0; // minutes since 1970
  for (uint8_t i = 0; i < data[3]; i++) {
    if (offset + entryHeaderSize > end) {
      return PlanError::Size;
    }
    const uint32_t day = Read16(data + offset) * static_cast<uint32_t>(minutesPerDay);
    const uint16_t wake = Read16(data + offset + 2);
    const uint16_t leave = Read16(data + offset + 4);
    const uint8_t stepCount = data[offset + 6];
    const uint8_t questionCount = data[offset + 7];
    const uint8_t kind = data[offset + 8];
    const uint8_t remindEvery = data[offset + 9];
    offset += entryHeaderSize;
    if (kind > static_cast<uint8_t>(Kind::Checklist) || remindEvery > maxStepMinutes ||
        (kind == static_cast<uint8_t>(Kind::Checklist) && questionCount > 0)) {
      return PlanError::Entry;
    }
    if (wake >= leave || leave >= minutesPerDay || !Between(stepCount, 1, maxSteps) || questionCount > maxQuestions) {
      return PlanError::Entry;
    }
    if (offset + stepCount * stepSize + questionCount * questionSize > end) {
      return PlanError::Size;
    }
    for (uint8_t s = 0; s < stepCount; s++, offset += stepSize) {
      // An icon that this version doesn't know yet is no reason to have no plan at all
      if (data[offset] == 0 || data[offset + 1] >= colorCount) {
        return PlanError::Entry;
      }
      if (!Between(data[offset + 2], 1, maxStepMinutes) || data[offset + 3] > maxReminders || data[offset + 4] > maxStepMinutes) {
        return PlanError::Entry;
      }
    }
    for (uint8_t q = 0; q < questionCount; q++, offset += questionSize) {
      const uint16_t at = Read16(data + offset + 1);
      if (data[offset] == 0 || at < wake || at > leave) {
        return PlanError::Entry;
      }
    }
    if (day + wake < previousEnd) {
      return PlanError::Order;
    }
    previousEnd = day + leave;
  }
  return offset == end ? PlanError::None : PlanError::Size;
}

PlanError Engine::SetPlan(const uint8_t* data, size_t size) {
  const auto error = Validate(data, size);
  if (error == PlanError::None) {
    std::copy_n(data, size, plan.begin());
    planSize = size;
  }
  return error;
}

uint32_t Engine::PlanId() const {
  return planSize == 0 ? 0 : Read32(plan.data() + 4);
}

uint8_t Engine::EntryCount() const {
  return planSize == 0 ? 0 : plan[3];
}

Options Engine::GetOptions() const {
  if (planSize == 0) {
    return {};
  }
  return {(plan[8] & 1) != 0, plan[9], plan[10], plan[11], plan[12], plan[13], plan[14]};
}

Entry Engine::ReadEntry(size_t& offset) const {
  const uint8_t* p = plan.data() + offset;
  const Entry entry {Read16(p), Read16(p + 2), Read16(p + 4), p[6], p[7], static_cast<Kind>(p[8]), p[9], offset + entryHeaderSize};
  offset = entry.offset + entry.stepCount * stepSize + entry.questionCount * questionSize;
  return entry;
}

Step Engine::ReadStep(const Entry& entry, uint8_t index) const {
  const uint8_t* p = plan.data() + entry.offset + index * stepSize;
  return {p[0], p[1], p[2], p[3], p[4]};
}

Question Engine::ReadQuestion(const Entry& entry, uint8_t index) const {
  const uint8_t* p = plan.data() + entry.offset + entry.stepCount * stepSize + index * questionSize;
  return {p[0], Read16(p + 1)};
}

Engine::Span Engine::StepSpan(const Entry& entry, uint8_t index) const {
  int32_t from = entry.leave;
  int32_t to = entry.leave;
  for (uint8_t i = entry.stepCount; i > index; i--) {
    to = from;
    from -= ReadStep(entry, i - 1).minutes;
  }
  return {std::max<int32_t>(from, entry.wake) * 60U, std::max<int32_t>(to, entry.wake) * 60U};
}

uint8_t Engine::CurrentStep(const Entry& entry, uint32_t second) const {
  uint8_t current = none;
  for (uint8_t i = 0; i < entry.stepCount; i++) {
    const auto span = StepSpan(entry, i);
    if (span.from <= second && span.from < span.to) {
      current = i;
    }
  }
  return current;
}

uint32_t Engine::SunriseEnd(const Entry& entry) const {
  if (entry.kind != Kind::Morning) {
    return entry.wake * 60;
  }
  return std::min<uint32_t>((entry.wake + GetOptions().sceneMinutes) * 60, StepSpan(entry, 0).from);
}

uint32_t Engine::EndMinute(const Entry& entry) const {
  return entry.leave + (entry.kind == Kind::Checklist ? 0 : GetOptions().lateMinutes);
}

uint8_t Engine::NextOpen(const Entry& entry, uint8_t from) const {
  for (uint8_t i = from; i < entry.stepCount; i++) {
    if (!(BelongsTo(entry) && IsDone(i))) {
      return i;
    }
  }
  return none;
}

const Record* Engine::FindRecord(uint16_t date, uint16_t wake) const {
  for (size_t i = 0; i < recordCount; i++) {
    if (records[i].date == date && records[i].wake == wake) {
      return &records[i];
    }
  }
  return nullptr;
}

std::optional<Entry> Engine::RunningEntry(Moment now) const {
  const uint32_t minute = now.second / 60;
  std::optional<Entry> found;
  size_t offset = headerSize;
  for (uint8_t i = 0; i < EntryCount(); i++) {
    const Entry entry = ReadEntry(offset);
    if (entry.date == now.date && minute >= entry.wake && minute < EndMinute(entry) &&
        FindRecord(entry.date, entry.wake) == nullptr) {
      found = entry; // the late time of a routine gives way to the next routine
    }
  }
  return found;
}

bool Engine::BelongsTo(const Entry& entry) const {
  return progressDate == entry.date && progressWake == entry.wake;
}

bool Engine::IsDone(uint8_t item) const {
  return item < maxSteps ? (doneSteps & (1 << item)) != 0 : (doneQuestions & (1 << (item - maxSteps))) != 0;
}

Phase Engine::PhaseAt(const Entry& entry, uint32_t second) const {
  if (second < SunriseEnd(entry) && !(sunriseSkipped && BelongsTo(entry))) {
    return Phase::Wake;
  }
  if (asking != none && BelongsTo(entry)) {
    return Phase::Ask;
  }
  return second >= entry.leave * 60U ? Phase::Late : Phase::Run;
}

void Engine::Begin(const Entry& entry) {
  progressDate = entry.date;
  progressWake = entry.wake;
  doneSteps = 0;
  doneQuestions = 0;
  sunriseSkipped = false;
  wasRunning = false;
}

// When the watch joins late, "is it done?" is only asked for the current step and those after it.
void Engine::PrepareQuestions(const Entry& entry, uint32_t second) {
  asking = none;
  askCount.fill(0);
  askAgain.fill(0);
  for (uint8_t i = 0; i < entry.stepCount; i++) {
    if (StepSpan(entry, i).to <= second) {
      askCount[i] = 1;
    }
  }
}

uint32_t Engine::AskAt(const Entry& entry, uint8_t item) const {
  if (IsDone(item)) {
    return 0;
  }
  if (askCount[item] > 0) {
    return askAgain[item];
  }
  if (item >= maxSteps) {
    return item - maxSteps < entry.questionCount ? ReadQuestion(entry, item - maxSteps).at * 60U : 0;
  }
  if (item >= entry.stepCount) {
    return 0;
  }
  const uint8_t after = ReadStep(entry, item).askAfter;
  const auto span = StepSpan(entry, item);
  return after == 0 || span.from == span.to ? 0 : span.from + after * 60;
}

void Engine::AddRecord(const Record& record) {
  if (recordCount == records.size()) {
    // The mornings count for the streak, so they stay longer
    const auto extra = std::find_if(records.begin(), records.end(), [](const Record& r) {
      return (r.flags & Record::flagExtra) != 0;
    });
    const auto oldest = extra == records.end() ? records.begin() : extra;
    std::move(oldest + 1, records.end(), oldest);
    recordCount--;
  }
  records[recordCount++] = record;
}

// Writes the record of a routine that was started but never finished. As on the tablet and the server,
// a morning that nobody finished (a sick day) neither counts for the streak nor ends it.
void Engine::CloseMissed(Moment now) {
  if (progressDate == 0) {
    return;
  }
  size_t offset = headerSize;
  for (uint8_t i = 0; i < EntryCount(); i++) {
    const Entry entry = ReadEntry(offset);
    if (!BelongsTo(entry)) {
      continue;
    }
    const auto running = RunningEntry(now);
    const bool replaced = running && running->wake != entry.wake;
    const bool over = now.date == entry.date && now.second / 60 >= EndMinute(entry);
    if (now.date > entry.date || over || replaced) {
      const uint8_t flags = entry.kind == Kind::Morning ? 0 : Record::flagExtra;
      AddRecord({entry.date, entry.wake, entry.stepCount, flags, doneSteps, Record::notFinished});
      missedCount++;
      progressDate = 0;
      asking = none;
    }
    return;
  }
  progressDate = 0; // no longer part of the plan
  asking = none;
}

Event Engine::Tick(Moment now) {
  CloseMissed(now);
  const auto entry = RunningEntry(now);
  const auto previous = lastTick;
  lastTick = now;
  if (!entry) {
    wasRunning = false;
    return Event::None;
  }
  if (!BelongsTo(*entry)) {
    Begin(*entry);
  }
  const bool clockChanged =
    !previous || previous->date != now.date || now.second < previous->second || now.second - previous->second > maxTickSeconds;
  if (!wasRunning || clockChanged) {
    wasRunning = true;
    PrepareQuestions(*entry, now.second);
    return Event::Start;
  }

  const auto due = [&](uint32_t second) {
    return previous->second < second && second <= now.second;
  };
  const auto every = [&](uint32_t start, uint32_t interval) {
    return now.second >= start && (due(start) || (now.second - start) / interval != (std::max(previous->second, start) - start) / interval);
  };
  if (entry->kind == Kind::Checklist) {
    return entry->remindEvery > 0 && every(entry->wake * 60, entry->remindEvery * 60) ? Event::Reminder : Event::None;
  }
  const auto phase = PhaseAt(*entry, now.second);
  if (phase == Phase::Wake) {
    return every(entry->wake * 60, wakeSignalSeconds) ? Event::Wake : Event::None;
  }
  const uint32_t leave = entry->leave * 60;
  if (now.second >= leave) {
    return phase == Phase::Late && every(leave, lateSignalSeconds) ? Event::Late : Event::None;
  }

  // After the sunrise the watch is quiet until just before the first step
  const uint32_t first = StepSpan(*entry, 0).from;
  const uint32_t quiet = first - SunriseEnd(*entry);
  Event event = quiet >= 20 && due(first - std::min<uint32_t>(60, quiet / 2)) ? Event::Nudge : Event::None;

  const auto options = GetOptions();
  const uint8_t current = CurrentStep(*entry, now.second);
  if (current != none) {
    const auto span = StepSpan(*entry, current);
    if (due(span.from)) {
      event = Event::StepStart;
    }
    const uint32_t length = span.to - span.from;
    const uint8_t reminders = ReadStep(*entry, current).reminders;
    for (uint8_t k = 1; k <= reminders && phase == Phase::Run && !IsDone(current); k++) {
      const uint32_t after = options.evenReminders ? length * k / (reminders + 1) : length - (length >> k);
      if (due(span.from + after)) {
        event = std::max(event, Event::Reminder);
      }
    }
  }

  if (phase == Phase::Run) {
    uint32_t earliest = now.second + 1;
    for (uint8_t item = 0; item < maxItems; item++) {
      const uint32_t at = AskAt(*entry, item);
      if (at != 0 && at < earliest) {
        earliest = at;
        asking = item;
      }
    }
    if (asking != none) {
      askCount[asking]++;
      askAgain[asking] = 0;
      event = Event::Ask;
    }
  }
  return event;
}

bool Engine::SkipSunrise(Moment now) {
  const auto entry = RunningEntry(now);
  if (!entry || !BelongsTo(*entry) || PhaseAt(*entry, now.second) != Phase::Wake) {
    return false;
  }
  sunriseSkipped = true;
  return true;
}

bool Engine::CompleteStep(Moment now, uint8_t index) {
  const auto entry = RunningEntry(now);
  if (!entry || !BelongsTo(*entry) || index >= entry->stepCount || IsDone(index)) {
    return false;
  }
  doneSteps |= 1 << index;
  if (asking == index) {
    asking = none;
  }
  if (entry->kind == Kind::Checklist ? NextOpen(*entry, 0) == none : index == entry->stepCount - 1) {
    Finish(*entry, now);
  }
  return true;
}

bool Engine::Answer(Moment now, bool yes) {
  const auto entry = RunningEntry(now);
  if (!entry || !BelongsTo(*entry) || asking == none) {
    return false;
  }
  const uint8_t item = asking;
  if (entry->kind == Kind::Checklist) {
    const uint8_t next = NextOpen(*entry, item + 1);
    if (yes) {
      CompleteStep(now, item);
    }
    asking = next; // none if this was the end, also when it is finished
    return true;
  }
  if (yes && item < maxSteps) {
    return CompleteStep(now, item);
  }
  asking = none;
  const auto options = GetOptions();
  if (yes) {
    doneQuestions |= 1 << (item - maxSteps);
  } else if (askCount[item] < options.maxRepeats) {
    askAgain[item] = now.second + options.repeatMinutes * 60;
  }
  return true;
}

bool Engine::OpenChecklist(Moment now) {
  const auto entry = RunningEntry(now);
  if (!entry || !BelongsTo(*entry) || entry->kind != Kind::Checklist || asking != none) {
    return false;
  }
  asking = NextOpen(*entry, 0);
  return true;
}

bool Engine::MarkDone(Moment now, const Progress& progress) {
  const auto entry = RunningEntry(now);
  if (!entry || !BelongsTo(*entry) || progress.date != entry->date || progress.wake != entry->wake) {
    return false;
  }
  bool changed = false;
  for (uint8_t i = 0; i < entry->questionCount; i++) {
    const uint8_t item = maxSteps + i;
    if ((progress.done & (1U << item)) != 0 && !IsDone(item)) {
      doneQuestions |= 1 << i;
      if (asking == item) {
        asking = none;
      }
      changed = true;
    }
  }
  // In order, because the last one ends the routine
  for (uint8_t i = 0; i < entry->stepCount; i++) {
    if ((progress.done & (1U << i)) != 0) {
      changed |= CompleteStep(now, i);
    }
  }
  return changed;
}

Progress Engine::GetProgress(Moment now) const {
  const auto entry = RunningEntry(now);
  if (!entry || !BelongsTo(*entry)) {
    return {};
  }
  return {entry->date, entry->wake, doneSteps | (static_cast<uint32_t>(doneQuestions) << maxSteps), asking, entry->kind};
}

void Engine::Finish(const Entry& entry, Moment now) {
  const bool morning = entry.kind == Kind::Morning;
  const bool star = now.second <= entry.leave * 60U;
  AddRecord({entry.date,
             entry.wake,
             entry.stepCount,
             static_cast<uint8_t>(Record::flagFinished | (star ? Record::flagStar : 0) | (morning ? 0 : Record::flagExtra)),
             doneSteps,
             static_cast<uint16_t>(now.second / 60)});
  progressDate = 0;
  asking = none;
  wasRunning = false;
  if (!morning) { // the streak is about the mornings
    rewards.stars += star ? 1 : 0;
    return;
  }
  if (!star) {
    rewards.streak = 0;
  } else if (rewards.lastStarDate != entry.date) { // one a day for the morning
    const bool goesOn = rewards.lastRoutineDate != 0 && rewards.lastStarDate == rewards.lastRoutineDate;
    rewards.streak = goesOn ? rewards.streak + 1 : 1;
    rewards.bestStreak = std::max(rewards.streak, rewards.bestStreak);
    rewards.stars++;
    rewards.lastStarDate = entry.date;
  }
  rewards.lastRoutineDate = entry.date;
}

void Engine::SetStars(uint16_t stars, bool clearStreak) {
  rewards.stars = stars;
  if (clearStreak) {
    rewards.streak = 0;
  }
}

Dial Engine::GetDial(Moment now) const {
  Dial dial;
  const auto entry = RunningEntry(now);
  if (!entry) {
    return dial;
  }
  if (entry->kind == Kind::Checklist) {
    dial.checklist = true;
    dial.leave = hour;
    for (uint8_t i = 0; i < entry->stepCount; i++) {
      const Step step = ReadStep(*entry, i);
      dial.slices[dial.count++] = {hour * i / entry->stepCount,
                                   hour * (i + 1) / entry->stepCount,
                                   step.color,
                                   step.icon,
                                   BelongsTo(*entry) && IsDone(i)};
    }
    return dial;
  }
  dial.leave = entry->leave * 60;
  dial.begin = std::max<uint32_t>(entry->wake * 60, dial.leave > hour ? dial.leave - hour : 0);
  dial.now = std::clamp(now.second, dial.begin, dial.leave);
  const auto add = [&dial](Span span, uint8_t color, uint8_t icon, bool done) {
    span.from = std::max(span.from, dial.begin);
    if (span.from < span.to) {
      dial.slices[dial.count++] = {span.from, span.to, color, icon, done};
    }
  };
  add({entry->wake * 60U, StepSpan(*entry, 0).from}, wakeColor, iconWake, false);
  for (uint8_t i = 0; i < entry->stepCount; i++) {
    const Step step = ReadStep(*entry, i);
    add(StepSpan(*entry, i), step.color, step.icon, BelongsTo(*entry) && IsDone(i));
  }
  return dial;
}

View Engine::GetView(Moment now) const {
  View view;
  for (size_t i = 0; i < recordCount; i++) {
    if (records[i].date != now.date) {
      continue;
    }
    view.lastStar = (records[i].flags & Record::flagStar) != 0;
    view.starToday = view.starToday || view.lastStar;
    if ((records[i].flags & Record::flagExtra) == 0) {
      view.finishedToday = (records[i].flags & Record::flagFinished) != 0;
    }
  }
  const auto entry = RunningEntry(now);
  if (!entry) {
    return view;
  }
  const bool started = BelongsTo(*entry);
  view.phase = PhaseAt(*entry, now.second);
  view.kind = entry->kind;
  switch (view.phase) {
    case Phase::Wake: {
      const uint32_t wake = entry->wake * 60;
      view.sunrise = (now.second - wake) * 255 / (SunriseEnd(*entry) - wake);
      break;
    }
    case Phase::Run: {
      const uint8_t current = entry->kind == Kind::Checklist ? NextOpen(*entry, 0) : CurrentStep(*entry, now.second);
      view.step = current == none ? 0 : current;
      const Step step = ReadStep(*entry, view.step);
      view.icon = step.icon;
      view.color = step.color;
      view.active = current != none && !(started && IsDone(current));
      break;
    }
    case Phase::Ask:
      view.askIcon = asking < maxSteps ? ReadStep(*entry, asking).icon : ReadQuestion(*entry, asking - maxSteps).icon;
      break;
    case Phase::Late: {
      view.lateMinutes = now.second / 60 - entry->leave;
      const uint8_t door = entry->stepCount - 1;
      view.step = door;
      view.doorIcon = ReadStep(*entry, door).icon;
      for (uint8_t i = door; i > 0 && view.openCount < View::maxOpen; i--) {
        if (!(started && IsDone(i - 1))) {
          view.openSteps[view.openCount] = i - 1;
          view.openIcons[view.openCount++] = ReadStep(*entry, i - 1).icon;
        }
      }
      std::reverse(view.openSteps.begin(), view.openSteps.begin() + view.openCount);
      std::reverse(view.openIcons.begin(), view.openIcons.begin() + view.openCount);
      break;
    }
    default:
      break;
  }
  return view;
}

void Engine::SaveProgress(uint8_t* out) const {
  Write16(out, progressDate);
  Write16(out + 2, progressWake);
  Write16(out + 4, doneSteps);
  out[6] = doneQuestions;
  out[7] = sunriseSkipped ? 1 : 0;
}

void Engine::RestoreProgress(const uint8_t* in) {
  progressDate = Read16(in);
  progressWake = Read16(in + 2);
  doneSteps = Read16(in + 4);
  doneQuestions = in[6];
  sunriseSkipped = in[7] != 0;
}

void Engine::SaveRewards(uint8_t* out) const {
  Write16(out, rewards.stars);
  Write16(out + 2, rewards.streak);
  Write16(out + 4, rewards.bestStreak);
  Write16(out + 6, rewards.lastStarDate);
  Write16(out + 8, rewards.lastRoutineDate);
}

void Engine::RestoreRewards(const uint8_t* in) {
  rewards = {Read16(in), Read16(in + 2), Read16(in + 4), Read16(in + 6), Read16(in + 8)};
}

size_t Engine::SaveRecords(uint8_t* out) const {
  for (size_t i = 0; i < recordCount; i++, out += recordSize) {
    const Record& r = records[i];
    Write16(out, r.date);
    Write16(out + 2, r.wake);
    out[4] = r.stepCount;
    out[5] = r.flags;
    Write16(out + 6, r.doneMask);
    Write16(out + 8, r.finishedAt);
  }
  return recordCount * recordSize;
}

void Engine::RestoreRecords(const uint8_t* in, size_t size) {
  recordCount = std::min(size / recordSize, records.size());
  for (size_t i = 0; i < recordCount; i++, in += recordSize) {
    records[i] = {Read16(in), Read16(in + 2), in[4], in[5], Read16(in + 6), Read16(in + 8)};
  }
}
