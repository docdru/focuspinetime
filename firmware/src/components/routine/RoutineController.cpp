#include "components/routine/RoutineController.h"
#include <algorithm>
#include <chrono>
#include <memory>
#include "components/datetime/DateTimeController.h"
#include "components/fs/FS.h"

using namespace Pinetime::Controllers;

namespace {
  constexpr const char* directory = "/routine";
  constexpr const char* planFile = "/routine/plan.dat";
  constexpr const char* resultsFile = "/routine/progress.dat";
  constexpr const char* temporaryFile = "/routine/new.dat";
  // Not every second: a broken flash would keep the watch awake
  constexpr uint8_t saveAgainSeconds = 60;
  constexpr size_t recordsOffset = Routine::progressSize + Routine::rewardsSize;
  constexpr size_t resultsSize = recordsOffset + Routine::maxRecords * Routine::recordSize;

  class Lock {
  public:
    explicit Lock(SemaphoreHandle_t mutex) : mutex {mutex} {
      xSemaphoreTake(mutex, portMAX_DELAY);
    }

    ~Lock() {
      xSemaphoreGive(mutex);
    }

    Lock(const Lock&) = delete;
    Lock& operator=(const Lock&) = delete;

  private:
    SemaphoreHandle_t mutex;
  };
}

RoutineController::RoutineController(DateTime& dateTimeController, FS& fs) : dateTimeController {dateTimeController}, fs {fs} {
  mutex = xSemaphoreCreateMutex();
  xSemaphoreGive(mutex);
}

void RoutineController::Init() {
  auto buffer = std::make_unique<uint8_t[]>(Routine::maxPlanSize);
  size_t size = ReadFile(planFile, buffer.get(), Routine::maxPlanSize);
  engine.SetPlan(buffer.get(), size);
  size = ReadFile(resultsFile, buffer.get(), resultsSize);
  if (size >= recordsOffset) {
    engine.RestoreProgress(buffer.get());
    engine.RestoreRewards(buffer.get() + Routine::progressSize);
    engine.RestoreRecords(buffer.get() + recordsOffset, size - recordsOffset);
  }
}

Routine::Moment RoutineController::Now() const {
  const auto now = std::chrono::time_point_cast<std::chrono::seconds>(dateTimeController.CurrentDateTime());
  const auto local = now.time_since_epoch().count();
  return {static_cast<uint16_t>(local / 86400), static_cast<uint32_t>(local % 86400)};
}

bool RoutineController::Tick() {
  const auto now = Now();
  if (now.second == lastSecond) {
    return false;
  }
  lastSecond = now.second;
  Lock lock(mutex);
  const uint32_t missedCount = engine.MissedCount();
  const auto event = engine.Tick(now);
  if (engine.MissedCount() != missedCount) {
    resultsChanged = true;
  }
  if (event != Routine::Event::None) {
    pendingEvent = event;
  }
  if (saveAgainIn > 0) {
    saveAgainIn--;
  }
  return event != Routine::Event::None || (saveAgainIn == 0 && (planChanged || resultsChanged));
}

Routine::Event RoutineController::TakeEvent() {
  Lock lock(mutex);
  const auto event = pendingEvent;
  pendingEvent = Routine::Event::None;
  return event;
}

void RoutineController::Save() {
  // Copy first: writing takes a while and the other tasks must not wait for it
  auto buffer = std::make_unique<uint8_t[]>(Routine::maxPlanSize);
  size_t planSize = 0;
  {
    Lock lock(mutex);
    if (planChanged) {
      planSize = engine.PlanSize();
      std::copy_n(engine.PlanData(), planSize, buffer.get());
      planChanged = false;
    }
  }
  const bool planFailed = planSize > 0 && !WriteFile(planFile, buffer.get(), planSize);
  size_t size = 0;
  {
    Lock lock(mutex);
    if (resultsChanged) {
      engine.SaveProgress(buffer.get());
      engine.SaveRewards(buffer.get() + Routine::progressSize);
      size = recordsOffset + engine.SaveRecords(buffer.get() + recordsOffset);
      resultsChanged = false;
    }
  }
  const bool resultsFailed = size > 0 && !WriteFile(resultsFile, buffer.get(), size);
  // Cleared before writing, so that a change made meanwhile is not forgotten
  Lock lock(mutex);
  planChanged |= planFailed;
  resultsChanged |= resultsFailed;
  saveAgainIn = planFailed || resultsFailed ? saveAgainSeconds : 0;
}

bool RoutineController::SkipSunrise() {
  const auto now = Now();
  Lock lock(mutex);
  const bool changed = engine.SkipSunrise(now);
  resultsChanged |= changed;
  return changed;
}

bool RoutineController::CompleteStep(uint8_t index) {
  const auto now = Now();
  Lock lock(mutex);
  const bool changed = engine.CompleteStep(now, index);
  resultsChanged |= changed;
  return changed;
}

bool RoutineController::Answer(bool yes) {
  const auto now = Now();
  Lock lock(mutex);
  const bool changed = engine.Answer(now, yes);
  resultsChanged |= changed;
  return changed;
}

bool RoutineController::OpenChecklist() {
  const auto now = Now();
  Lock lock(mutex);
  return engine.OpenChecklist(now);
}

void RoutineController::MarkDone(const Routine::Progress& progress) {
  const auto now = Now();
  Lock lock(mutex);
  resultsChanged |= engine.MarkDone(now, progress);
}

Routine::Progress RoutineController::GetProgress() {
  const auto now = Now();
  Lock lock(mutex);
  return engine.GetProgress(now);
}

bool RoutineController::ProgressChanged() {
  const auto progress = GetProgress();
  const bool changed = progress != lastProgress;
  lastProgress = progress;
  return changed;
}

void RoutineController::SetStars(uint16_t stars, bool clearStreak) {
  Lock lock(mutex);
  engine.SetStars(stars, clearStreak);
  resultsChanged = true;
}

Routine::Rewards RoutineController::GetRewards() {
  Lock lock(mutex);
  return engine.GetRewards();
}

Routine::Options RoutineController::GetOptions() {
  Lock lock(mutex);
  return engine.GetOptions();
}

Routine::View RoutineController::GetView() {
  const auto now = Now();
  Lock lock(mutex);
  return engine.GetView(now);
}

Routine::Dial RoutineController::GetDial() {
  const auto now = Now();
  Lock lock(mutex);
  return engine.GetDial(now);
}

Routine::PlanError RoutineController::SetPlan(const uint8_t* data, size_t size) {
  Lock lock(mutex);
  const auto error = engine.SetPlan(data, size);
  planChanged |= error == Routine::PlanError::None;
  return error;
}

RoutineController::Status RoutineController::GetStatus() {
  Lock lock(mutex);
  return {engine.EntryCount(), engine.PlanId(), static_cast<uint8_t>(engine.RecordCount())};
}

size_t RoutineController::CopyRecords(uint8_t* out) {
  Lock lock(mutex);
  return engine.SaveRecords(out);
}

size_t RoutineController::ReadFile(const char* name, uint8_t* data, size_t size) {
  lfs_file_t file;
  if (fs.FileOpen(&file, name, LFS_O_RDONLY) != LFS_ERR_OK) {
    return 0;
  }
  const int read = fs.FileRead(&file, data, size);
  fs.FileClose(&file);
  return read > 0 ? read : 0;
}

bool RoutineController::WriteFile(const char* name, const uint8_t* data, size_t size) {
  lfs_dir_t dir;
  if (fs.DirOpen(directory, &dir) == LFS_ERR_OK) {
    fs.DirClose(&dir);
  } else {
    fs.DirCreate(directory);
  }
  // Write a new file and swap it in, so that a restart in between leaves the old one
  lfs_file_t file;
  if (fs.FileOpen(&file, temporaryFile, LFS_O_WRONLY | LFS_O_CREAT | LFS_O_TRUNC) != LFS_ERR_OK) {
    return false;
  }
  const bool written = fs.FileWrite(&file, data, size) == static_cast<int>(size);
  return fs.FileClose(&file) == LFS_ERR_OK && written && fs.Rename(temporaryFile, name) == LFS_ERR_OK;
}
