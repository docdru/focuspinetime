#include "components/routine/Routine.h"
#include <algorithm>

using namespace Pinetime::Controllers::Routine;

namespace {
  constexpr size_t headerSize = 8;
  constexpr size_t entryHeaderSize = 6;
  constexpr size_t stepSize = 4;
  constexpr size_t checksumSize = 4;
  constexpr uint16_t minutesPerDay = 24 * 60;
  // A larger step of the clock means that somebody set the time
  constexpr uint32_t maxTickSeconds = 120;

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

  uint16_t EndOfLateTime(const Entry& entry) {
    return std::min<uint16_t>(entry.end + lateMinutes, minutesPerDay);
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
  if (data[3] > maxEntries) {
    return PlanError::Entry;
  }
  size_t offset = headerSize;
  uint32_t previousEnd = 0; // minutes since 1970
  for (uint8_t i = 0; i < data[3]; i++) {
    if (offset + entryHeaderSize > end) {
      return PlanError::Size;
    }
    const uint32_t start = Read16(data + offset + 2);
    const uint32_t startAbsolute = Read16(data + offset) * static_cast<uint32_t>(minutesPerDay) + start;
    const uint8_t stepCount = data[offset + 5];
    offset += entryHeaderSize;
    if (stepCount == 0 || stepCount > maxSteps) {
      return PlanError::Entry;
    }
    if (offset + stepCount * stepSize > end) {
      return PlanError::Size;
    }
    uint32_t length = 0;
    for (uint8_t s = 0; s < stepCount; s++, offset += stepSize) {
      const uint8_t minutes = data[offset + 2];
      if (minutes == 0 || minutes > maxStepMinutes || data[offset + 3] > maxReminders) {
        return PlanError::Entry;
      }
      length += minutes;
    }
    if (start + length >= minutesPerDay) {
      return PlanError::Entry;
    }
    if (startAbsolute < previousEnd) {
      return PlanError::Order;
    }
    previousEnd = startAbsolute + length;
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

Entry Engine::ReadEntry(size_t& offset) const {
  const uint8_t* p = plan.data() + offset;
  Entry entry {Read16(p), Read16(p + 2), p[4], p[5], Read16(p + 2), offset + entryHeaderSize};
  offset = entry.stepsOffset;
  for (uint8_t i = 0; i < entry.stepCount; i++, offset += stepSize) {
    entry.end += plan[offset + 2];
  }
  return entry;
}

Step Engine::ReadStep(const Entry& entry, uint8_t index) const {
  const uint8_t* p = plan.data() + entry.stepsOffset + index * stepSize;
  return {p[0], p[1], p[2], p[3]};
}

const Record* Engine::FindRecord(uint16_t date, uint16_t start) const {
  for (size_t i = 0; i < recordCount; i++) {
    if (records[i].date == date && records[i].start == start) {
      return &records[i];
    }
  }
  return nullptr;
}

std::optional<Entry> Engine::RunningEntry(Moment now) const {
  const uint16_t minute = now.second / 60;
  std::optional<Entry> found;
  size_t offset = headerSize;
  for (uint8_t i = 0; i < EntryCount(); i++) {
    const Entry entry = ReadEntry(offset);
    if (entry.date == now.date && minute >= entry.start && minute < EndOfLateTime(entry) &&
        FindRecord(entry.date, entry.start) == nullptr) {
      found = entry; // the late time of a routine gives way to the next routine
    }
  }
  return found;
}

uint16_t Engine::DoneMask(const Entry& entry) const {
  return progressDate == entry.date && progressStart == entry.start ? progressMask : 0;
}

uint8_t Engine::FirstOpenStep(const Entry& entry) const {
  const uint16_t mask = DoneMask(entry);
  for (uint8_t i = 0; i < entry.stepCount; i++) {
    if ((mask & (1 << i)) == 0) {
      return i;
    }
  }
  return entry.stepCount - 1;
}

void Engine::AddRecord(const Entry& entry, uint16_t mask, uint16_t finishedAt, bool star) {
  if (recordCount == records.size()) {
    std::move(records.begin() + 1, records.end(), records.begin());
    recordCount--;
  }
  uint8_t flags = star ? Record::flagStar : 0;
  if (finishedAt != Record::notFinished) {
    flags |= Record::flagAllDone;
  }
  records[recordCount++] = {entry.date, entry.start, entry.stepCount, flags, mask, finishedAt};
}

// Writes the record of a routine that was started but never finished.
void Engine::CloseMissed(Moment now) {
  if (progressDate == 0 || FindRecord(progressDate, progressStart) != nullptr) {
    return;
  }
  const uint16_t minute = now.second / 60;
  size_t offset = headerSize;
  for (uint8_t i = 0; i < EntryCount(); i++) {
    const Entry entry = ReadEntry(offset);
    if (entry.date != progressDate || entry.start != progressStart) {
      continue;
    }
    const auto running = RunningEntry(now);
    const bool replaced = running && running->start != entry.start;
    if (now.date > entry.date || (now.date == entry.date && (minute >= EndOfLateTime(entry) || replaced))) {
      AddRecord(entry, progressMask, Record::notFinished, false);
      progressDate = 0;
    }
    return;
  }
  progressDate = 0; // no longer part of the plan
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
  if (progressDate != entry->date || progressStart != entry->start) {
    progressDate = entry->date;
    progressStart = entry->start;
    progressMask = 0;
    wasRunning = false;
  }
  const bool clockChanged =
    !previous || previous->date != now.date || now.second < previous->second || now.second - previous->second > maxTickSeconds;
  if (!wasRunning || clockChanged) {
    wasRunning = true;
    return Event::Start;
  }

  const auto due = [&](uint32_t second) {
    return previous->second < second && second <= now.second;
  };
  const uint8_t index = FirstOpenStep(*entry);
  uint32_t stepStart = entry->start * 60;
  for (uint8_t i = 0; i < index; i++) {
    stepStart += ReadStep(*entry, i).minutes * 60;
  }
  const Step step = ReadStep(*entry, index);
  const uint32_t length = step.minutes * 60;
  const uint32_t stepEnd = stepStart + length;
  const uint32_t leave = entry->end * 60;

  Event event = Event::None;
  const auto raise = [&](Event candidate, uint32_t second) {
    if (due(second)) {
      event = std::max(event, candidate);
    }
  };
  raise(Event::StepStart, stepStart);
  // Reminders come closer together toward the end of the step: 1/2, 3/4, 7/8, ...
  for (uint8_t k = 1; k <= step.reminders; k++) {
    raise(Event::Reminder, stepEnd - (length >> k));
  }
  for (uint8_t k = 0; k < nudgeCount; k++) {
    const uint32_t nudge = k * nudgeMinutes * 60;
    if (stepEnd + nudge < leave) {
      raise(Event::Overdue, stepEnd + nudge);
    }
    raise(Event::Leave, leave + nudge);
  }
  return event;
}

bool Engine::CompleteCurrentStep(Moment now) {
  const auto entry = RunningEntry(now);
  if (!entry) {
    return false;
  }
  if (progressDate != entry->date || progressStart != entry->start) {
    progressDate = entry->date;
    progressStart = entry->start;
    progressMask = 0;
  }
  progressMask |= 1 << FirstOpenStep(*entry);
  if (progressMask == (1 << entry->stepCount) - 1) {
    AddRecord(*entry, progressMask, now.second / 60, now.second <= entry->end * 60U);
    progressDate = 0;
    wasRunning = false;
  }
  return true;
}

std::optional<Entry> Engine::NextEntry(Moment now) const {
  size_t offset = headerSize;
  for (uint8_t i = 0; i < EntryCount(); i++) {
    const Entry entry = ReadEntry(offset);
    if (entry.date == now.date && entry.start > now.second / 60) {
      return entry;
    }
  }
  return std::nullopt;
}

Dial Engine::GetDial(Moment now) const {
  constexpr uint32_t hour = 60 * 60;
  Dial dial;
  const auto running = RunningEntry(now);
  const auto entry = running ? running : NextEntry(now);
  if (!entry) {
    return dial;
  }
  const auto add = [&dial](uint32_t from, uint32_t to, uint8_t color, Wedge::Kind kind) {
    if (from < to) {
      dial.wedges[dial.count++] = {from, to, color, kind};
    }
  };
  const uint8_t open = running ? FirstOpenStep(*entry) : 0;
  uint32_t start = entry->start * 60;
  uint32_t end = now.second + hour; // beyond this the dial would show two different hours in one place
  for (uint8_t i = 0; i < entry->stepCount; i++) {
    const Step step = ReadStep(*entry, i);
    const uint32_t stepEnd = start + step.minutes * 60;
    if (i == open && running && stepEnd < now.second) {
      const uint32_t since = std::max(stepEnd, now.second > hour ? now.second - hour : 0);
      add(since, now.second, step.color, Wedge::Kind::Overdue);
      end = since + hour;
    } else if (i >= open) {
      add(std::max(start, now.second), std::min(stepEnd, end), step.color, running && i == open ? Wedge::Kind::Current : Wedge::Kind::Ahead);
    }
    start = stepEnd;
  }
  return dial;
}

View Engine::GetView(Moment now) const {
  View view;
  for (size_t i = 0; i < recordCount; i++) {
    if (records[i].date == now.date) {
      view.finishedToday = (records[i].flags & Record::flagAllDone) != 0;
      view.starToday = (records[i].flags & Record::flagStar) != 0;
    }
  }
  const auto entry = RunningEntry(now);
  if (!entry) {
    if (const auto next = NextEntry(now)) {
      view.nextStart = next->start;
      view.nextIcon = ReadStep(*next, 0).icon;
    }
    return view;
  }
  const uint8_t index = FirstOpenStep(*entry);
  const Step step = ReadStep(*entry, index);
  uint32_t stepEnd = entry->start * 60;
  for (uint8_t i = 0; i <= index; i++) {
    stepEnd += ReadStep(*entry, i).minutes * 60;
  }
  view.phase = View::Phase::Running;
  view.stepIndex = index;
  view.stepCount = entry->stepCount;
  view.doneMask = DoneMask(*entry);
  view.icon = step.icon;
  view.color = step.color;
  view.stepSeconds = step.minutes * 60;
  view.remainingSeconds = static_cast<int32_t>(stepEnd) - static_cast<int32_t>(now.second);
  view.secondsToLeave = static_cast<int32_t>(entry->end * 60) - static_cast<int32_t>(now.second);
  return view;
}

void Engine::SaveProgress(uint8_t* out) const {
  Write16(out, progressDate);
  Write16(out + 2, progressStart);
  Write16(out + 4, progressMask);
}

void Engine::RestoreProgress(const uint8_t* in) {
  progressDate = Read16(in);
  progressStart = Read16(in + 2);
  progressMask = Read16(in + 4);
}

size_t Engine::SaveRecords(uint8_t* out) const {
  for (size_t i = 0; i < recordCount; i++, out += recordSize) {
    const Record& r = records[i];
    Write16(out, r.date);
    Write16(out + 2, r.start);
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
