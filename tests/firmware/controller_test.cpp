// Saving to the external flash, with the headers in stubs/ instead of FreeRTOS and LittleFS. See tests/firmware/run.sh
#include "components/routine/RoutineController.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
#include "components/datetime/DateTimeController.h"
#include "components/fs/FS.h"

using namespace Pinetime::Controllers;
using Op = FS::Op;

#define CHECK(condition)                                                                                                                   \
  do {                                                                                                                                     \
    if (!(condition)) {                                                                                                                    \
      std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #condition);                                                                   \
      std::exit(1);                                                                                                                        \
    }                                                                                                                                      \
  } while (0)

namespace {
  constexpr int monday = 20829; // 2027-01-11
  std::vector<uint8_t> plan;

  struct Watch {
    FS& fs;
    DateTime clock;
    RoutineController controller {clock, fs};

    explicit Watch(FS& fs) : fs {fs} {
      controller.Init();
    }

    // As SystemTask and DisplayApp do once a second
    void TickAt(int h, int m, int s = 0, int day = monday) {
      clock.now = std::chrono::system_clock::time_point {std::chrono::seconds {day * 86400 + h * 3600 + m * 60 + s}};
      if (controller.Tick()) {
        controller.Save();
        controller.TakeEvent();
      }
    }
  };

  void WhatCannotBeSavedIsTriedAgain(Op broken) {
    FS fs;
    {
      Watch watch {fs};
      fs.broken = broken;
      watch.TickAt(6, 0);
      CHECK(watch.controller.SetPlan(plan.data(), plan.size()) == Routine::PlanError::None);
      watch.controller.SetStars(7, false);
      watch.TickAt(6, 0, 1);
      CHECK(!fs.files.contains("/routine/plan.dat") && !fs.files.contains("/routine/progress.dat"));
      // Once a minute, not once a second
      const int writes = fs.writes;
      for (int s = 2; s < 60; s++) {
        watch.TickAt(6, 0, s);
      }
      CHECK(fs.writes == writes);
      watch.controller.SetStars(8, false); // the newest counts
      fs.broken = Op::None;
      watch.TickAt(6, 1, 0);
      watch.TickAt(6, 1, 1);
      CHECK(fs.files.at("/routine/plan.dat") == plan);
      const int done = fs.writes;
      for (int s = 2; s < 60; s++) {
        watch.TickAt(6, 1, s);
      }
      CHECK(fs.writes == done);
    }
    Watch restarted {fs};
    CHECK(restarted.controller.GetStatus().planId == 0x12345678 && restarted.controller.GetRewards().stars == 8);
  }

  void AFailedWriteKeepsTheOldFile() {
    FS fs;
    Watch watch {fs};
    watch.controller.SetStars(7, false);
    watch.TickAt(6, 0);
    const auto old = fs.files.at("/routine/progress.dat");
    fs.broken = Op::Write;
    watch.controller.SetStars(8, false);
    watch.TickAt(6, 0, 1);
    CHECK(fs.files.at("/routine/progress.dat") == old);
  }

  // The oldest of 16 records makes room, so their number stays the same
  void AMissedMorningIsSavedWithAFullList() {
    FS fs;
    auto& saved = fs.files["/routine/progress.dat"];
    saved.resize(Routine::progressSize + Routine::rewardsSize + Routine::maxRecords * Routine::recordSize);
    fs.files["/routine/plan.dat"] = plan;
    Watch watch {fs};
    CHECK(watch.controller.GetStatus().recordCount == Routine::maxRecords);
    watch.TickAt(7, 0);
    watch.TickAt(8, 30);
    const auto& now = fs.files.at("/routine/progress.dat");
    CHECK(now.size() == saved.size() && (now[now.size() - 10] | now[now.size() - 9] << 8) == monday);
  }
}

int main(int, char** argv) {
  std::ifstream f(std::string(argv[1]) + "/school-morning.bin", std::ios::binary);
  plan.assign(std::istreambuf_iterator<char>(f), {});
  for (const auto op : {Op::Open, Op::Write, Op::Close, Op::Rename}) {
    WhatCannotBeSavedIsTriedAgain(op);
  }
  AFailedWriteKeepsTheOldFile();
  AMissedMorningIsSavedWithAFullList();
  std::puts("controller tests passed");
}
