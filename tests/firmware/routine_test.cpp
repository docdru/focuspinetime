// Runs on the PC: see tests/firmware/run.sh
#include "components/routine/Routine.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace Pinetime::Controllers::Routine;

#define CHECK(condition)                                                                                                                   \
  do {                                                                                                                                     \
    if (!(condition)) {                                                                                                                    \
      std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #condition);                                                                   \
      std::exit(1);                                                                                                                        \
    }                                                                                                                                      \
  } while (0)

namespace {
  constexpr uint16_t monday = 20829; // 2027-01-11
  std::string vectors;

  Moment At(int h, int m, int s = 0, uint16_t date = monday) {
    return {date, static_cast<uint32_t>(h * 3600 + m * 60 + s)};
  }

  std::vector<uint8_t> Load(const char* name) {
    std::ifstream f(vectors + "/" + name, std::ios::binary);
    CHECK(f.good());
    return {std::istreambuf_iterator<char>(f), {}};
  }

  std::vector<uint8_t> Sealed(std::vector<uint8_t> plan) {
    plan.resize(plan.size() - 4);
    const uint32_t crc = Crc32(plan.data(), plan.size());
    for (int i = 0; i < 4; i++) {
      plan.push_back(crc >> (8 * i));
    }
    return plan;
  }

  Engine Morning() {
    Engine e;
    const auto plan = Load("school-morning.bin");
    CHECK(e.SetPlan(plan.data(), plan.size()) == PlanError::None);
    return e;
  }

  // Ticks every second and returns "h:mm:ss" + event letter for each event
  std::string Run(Engine& e, Moment from, Moment to) {
    std::string out;
    for (Moment t = from; t.second <= to.second; t.second++) {
      const auto event = e.Tick(t);
      if (event != Event::None) {
        char buf[32];
        std::snprintf(buf, sizeof buf, "%u:%02u:%02u%c ", t.second / 3600, t.second / 60 % 60, t.second % 60, "-rsSOL"[(int) event]);
        out += buf;
      }
    }
    return out;
  }

  void Expect(const std::string& got, const std::string& want) {
    if (got != want) {
      std::printf("FAILED\n got  %s\n want %s\n", got.c_str(), want.c_str());
      std::exit(1);
    }
  }

  void PlansAreChecked() {
    const auto good = Load("school-morning.bin");
    CHECK(Engine::Validate(good.data(), good.size()) == PlanError::None);
    const auto empty = Load("empty.bin");
    CHECK(Engine::Validate(empty.data(), empty.size()) == PlanError::None);
    for (size_t n = 0; n < good.size(); n++) {
      CHECK(Engine::Validate(good.data(), n) != PlanError::None);
    }
    for (size_t i = 0; i < good.size(); i++) {
      auto bad = good;
      bad[i] ^= 0x10;
      CHECK(Engine::Validate(bad.data(), bad.size()) != PlanError::None);
      // With a correct checksum no byte may lead to a read outside the plan (run with -fsanitize=address)
      for (int v = 0; v < 256; v++) {
        bad[i] = v;
        const auto sealed = Sealed(bad);
        Engine e;
        if (e.SetPlan(sealed.data(), sealed.size()) == PlanError::None) {
          e.Tick(At(7, 0));
          e.GetView(At(7, 1));
        }
      }
    }
    auto noMinutes = good;
    noMinutes[8 + 6 + 2] = 0;
    noMinutes = Sealed(noMinutes);
    CHECK(Engine::Validate(noMinutes.data(), noMinutes.size()) == PlanError::Entry);
    auto wrongOrder = good;
    wrongOrder[8] += 30;
    wrongOrder = Sealed(wrongOrder);
    CHECK(Engine::Validate(wrongOrder.data(), wrongOrder.size()) == PlanError::Order);
  }

  void BadPlanKeepsTheOldOne() {
    auto e = Morning();
    auto bad = Load("school-morning.bin");
    bad.back() ^= 1;
    CHECK(e.SetPlan(bad.data(), bad.size()) == PlanError::Checksum);
    CHECK(e.PlanId() == 0x12345678 && e.EntryCount() == 3);
  }

  void EventsWithoutTaps() {
    auto e = Morning();
    // 10 min dressed: reminder at half. Then overdue at the end, two more nudges. Leave at 7:45, two more nudges.
    Expect(Run(e, At(6, 59), At(8, 30)), "7:00:00S 7:05:00r 7:10:00O 7:12:00O 7:14:00O 7:45:00L 7:47:00L 7:49:00L ");
    CHECK(e.RecordCount() == 1);
    uint8_t r[recordSize];
    e.SaveRecords(r);
    CHECK(r[5] == 0 && r[6] == 0 && r[8] == 0xff && r[9] == 0xff);
    CHECK(!e.GetView(At(8, 30)).starToday && !e.GetView(At(8, 30)).finishedToday);
  }

  void OnTimeEarnsAStar() {
    auto e = Morning();
    Run(e, At(6, 59), At(7, 4));
    CHECK(e.CompleteCurrentStep(At(7, 4)));
    auto v = e.GetView(At(7, 4));
    CHECK(v.stepIndex == 1 && v.icon == 2 && v.doneMask == 1);
    CHECK(v.remainingSeconds == 23 * 60); // early: breakfast still ends at 7:27
    // Its planned start still gives a signal, then reminders at 1/2 and 3/4 of 17 minutes
    Expect(Run(e, At(7, 4, 1), At(7, 26)), "7:10:00s 7:18:30r 7:22:45r ");
    for (int i = 0; i < 5; i++) {
      CHECK(e.GetView(At(7, 45)).phase == View::Phase::Running);
      CHECK(e.CompleteCurrentStep(At(7, 45)));
    }
    v = e.GetView(At(7, 45));
    CHECK(v.phase == View::Phase::Idle && v.starToday && v.finishedToday);
    CHECK(!e.CompleteCurrentStep(At(7, 45)));
    Expect(Run(e, At(7, 45, 1), At(8, 30)), "");
    CHECK(e.RecordCount() == 1);
    uint8_t r[recordSize];
    e.SaveRecords(r);
    CHECK(r[4] == 6 && r[5] == 3 && r[6] == 0x3f && (r[8] | r[9] << 8) == 7 * 60 + 45);
  }

  void LateIsDoneWithoutStar() {
    auto e = Morning();
    Run(e, At(6, 59), At(7, 46));
    CHECK(e.GetView(At(7, 46)).secondsToLeave == -60);
    for (int i = 0; i < 6; i++) {
      e.CompleteCurrentStep(At(7, 46));
    }
    const auto v = e.GetView(At(7, 46));
    CHECK(v.finishedToday && !v.starToday);
  }

  void RestartKeepsProgress() {
    auto e = Morning();
    Run(e, At(6, 59), At(7, 8));
    e.CompleteCurrentStep(At(7, 8));
    uint8_t p[progressSize];
    e.SaveProgress(p);
    auto f = Morning();
    f.RestoreProgress(p);
    CHECK(f.Tick(At(7, 9)) == Event::Start); // shows the routine again
    CHECK(f.GetView(At(7, 9)).stepIndex == 1);
  }

  void NewPlanDuringARoutine() {
    auto e = Morning();
    Run(e, At(6, 59), At(7, 8));
    e.CompleteCurrentStep(At(7, 8));
    const auto same = Load("school-morning.bin");
    e.SetPlan(same.data(), same.size());
    Expect(Run(e, At(7, 8, 1), At(7, 11)), "7:10:00s ");
    CHECK(e.GetView(At(7, 11)).stepIndex == 1);
    const auto empty = Load("empty.bin");
    e.SetPlan(empty.data(), empty.size());
    CHECK(e.Tick(At(7, 12)) == Event::None);
    CHECK(e.GetView(At(7, 12)).phase == View::Phase::Idle && e.RecordCount() == 0);
  }

  void ClockChanges() {
    auto e = Morning();
    CHECK(e.Tick(At(3, 0)) == Event::None);
    CHECK(e.Tick(At(7, 20)) == Event::Start); // no burst of missed events
    CHECK(e.Tick(At(7, 20, 1)) == Event::None);
    CHECK(e.Tick(At(6, 0)) == Event::None);
    CHECK(e.Tick(At(7, 0)) == Event::Start);
  }

  void IdleShowsTheNextRoutineOfToday() {
    auto e = Morning();
    const uint16_t wednesday = monday + 2;
    CHECK(e.GetView(At(6, 0)).nextStart == 7 * 60 && e.GetView(At(6, 0)).nextIcon == 1);
    CHECK(!e.GetView(At(6, 0, 0, monday + 1)).nextStart);
    CHECK(e.GetView(At(12, 0, 0, wednesday)).nextStart == 18 * 60 + 30);
  }

  void OnlyTheLastResultsAreKept() {
    Engine e;
    for (int day = 0; day < 20; day++) {
      std::vector<uint8_t> plan {'F', 'P', 1, 1, 0, 0, 0, 0, uint8_t(day), 80, 0, 1, 0, 1, 1, 0, 5, 0, 0, 0, 0, 0};
      plan = Sealed(plan);
      CHECK(e.SetPlan(plan.data(), plan.size()) == PlanError::None);
      const uint16_t date = 80 * 256 + day;
      e.Tick({date, 256 * 60});
      CHECK(e.CompleteCurrentStep({date, 256 * 60 + 5}));
    }
    std::vector<uint8_t> r(maxRecords * recordSize);
    CHECK(e.SaveRecords(r.data()) == r.size());
    CHECK(r[0] == 4 && r[r.size() - recordSize] == 19);
    Engine f;
    f.RestoreRecords(r.data(), r.size());
    std::vector<uint8_t> again(r.size());
    f.SaveRecords(again.data());
    CHECK(r == again);
  }
}

// "7:04-7:10c" = current step from 7:04 to 7:10; a = ahead, o = overdue
std::string DialText(const Engine& e, Moment now) {
  std::string text;
  const auto dial = e.GetDial(now);
  for (uint8_t i = 0; i < dial.count; i++) {
    const auto& w = dial.wedges[i];
    char buffer[40];
    std::snprintf(buffer, sizeof(buffer), "%u:%02u-%u:%02u%c ", static_cast<unsigned>(w.from / 3600), static_cast<unsigned>(w.from / 60 % 60),
                  static_cast<unsigned>(w.to / 3600), static_cast<unsigned>(w.to / 60 % 60), "aco"[static_cast<int>(w.kind)]);
    text += buffer;
  }
  return text;
}

void DialShowsWhatIsLeft() {
  auto e = Morning();
  CHECK(DialText(e, At(5, 59)).empty());
  // Only the part within the next hour: the dial has no room for more
  CHECK(DialText(e, At(6, 5)) == "7:00-7:05a ");
  CHECK(DialText(e, At(6, 50)) == "7:00-7:10a 7:10-7:27a 7:27-7:33a 7:33-7:38a 7:38-7:43a 7:43-7:45a ");
  CHECK(DialText(e, At(7, 4)) == "7:04-7:10c 7:10-7:27a 7:27-7:33a 7:33-7:38a 7:38-7:43a 7:43-7:45a ");
  CHECK(DialText(e, At(7, 30)) == "7:10-7:30o 7:30-7:33a 7:33-7:38a 7:38-7:43a 7:43-7:45a ");
  // Done early: the next step keeps its time
  CHECK(e.CompleteCurrentStep(At(7, 4)));
  CHECK(DialText(e, At(7, 4)) == "7:10-7:27c 7:27-7:33a 7:33-7:38a 7:38-7:43a 7:43-7:45a ");
  for (int i = 0; i < 5; i++) {
    CHECK(e.CompleteCurrentStep(At(7, 20)));
  }
  CHECK(DialText(e, At(7, 21)).empty());
}

int main(int, char** argv) {
  vectors = argv[1];
  PlansAreChecked();
  BadPlanKeepsTheOldOne();
  EventsWithoutTaps();
  OnTimeEarnsAStar();
  LateIsDoneWithoutStar();
  RestartKeepsProgress();
  NewPlanDuringARoutine();
  ClockChanges();
  IdleShowsTheNextRoutineOfToday();
  OnlyTheLastResultsAreKept();
  DialShowsWhatIsLeft();
  std::puts("routine tests passed");
}
