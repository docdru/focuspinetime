// Runs on the PC: see tests/firmware/run.sh
#include "components/routine/Routine.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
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
        std::snprintf(buf, sizeof buf, "%u:%02u:%02u%c ", t.second / 3600, t.second / 60 % 60, t.second % 60, "-rwnSsAL"[(int) event]);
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
    const auto afternoon = Load("afternoon.bin");
    CHECK(Engine::Validate(afternoon.data(), afternoon.size()) == PlanError::None);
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
          for (int m = 0; m < 80; m += 7) {
            e.Tick(At(7, m));
            e.GetView(At(7, m));
            e.GetDial(At(7, m));
            e.Answer(At(7, m), m % 2 == 0);
          }
        }
      }
    }
    auto noMinutes = good;
    noMinutes[16 + 10 + 2] = 0;
    noMinutes = Sealed(noMinutes);
    CHECK(Engine::Validate(noMinutes.data(), noMinutes.size()) == PlanError::Entry);
    // Offset and value: flags, treat icon, reserved byte, icon and color of the first step, icon of the first question
    const size_t step = 16 + 10;
    const size_t question = step + good[16 + 6] * 5;
    const std::vector<std::pair<size_t, uint8_t>> wrong {
      {8, 2}, {8, 0x80}, {14, 0}, {15, 1}, {step, 0}, {step + 1, 8}, {step + 1, 0xff}, {question, 0}};
    for (const auto& [offset, value] : wrong) {
      auto bad = good;
      bad[offset] = value;
      bad = Sealed(bad);
      CHECK(Engine::Validate(bad.data(), bad.size()) == PlanError::Entry);
    }
    // A picture that only a newer version knows
    auto newer = good;
    newer[step] = 255;
    newer = Sealed(newer);
    CHECK(Engine::Validate(newer.data(), newer.size()) == PlanError::None);
    auto wrongOrder = good;
    wrongOrder[16] += 30;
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

  std::string DialText(const Engine& e, Moment now) {
    std::string text;
    const auto dial = e.GetDial(now);
    for (uint8_t i = 0; i < dial.count; i++) {
      const auto& s = dial.slices[i];
      char buffer[40];
      std::snprintf(buffer,
                    sizeof(buffer),
                    "%u:%02u-%u:%02u%s ",
                    static_cast<unsigned>(s.from / 3600),
                    static_cast<unsigned>(s.from / 60 % 60),
                    static_cast<unsigned>(s.to / 3600),
                    static_cast<unsigned>(s.to / 60 % 60),
                    s.done ? "+" : "");
      text += buffer;
    }
    return text;
  }

  // Wake 7:00, first step 7:05, leave 7:50. See protocol/vectors/school-morning.json
  void EventsFollowTheClock() {
    auto e = Morning();
    // The sunrise is cut short by the first step. Questions stay until they are answered, so nothing else asks.
    Expect(Run(e, At(6, 59), At(7, 14, 59)),
           "7:00:00S 7:00:30w 7:01:00w 7:01:30w 7:02:00w 7:02:30w 7:03:00w 7:03:30w 7:04:00w 7:04:30w 7:05:00s 7:08:00A ");
    CHECK(e.GetView(At(7, 14)).phase == Phase::Ask && e.GetView(At(7, 14)).askIcon == 26);
    CHECK(e.Answer(At(7, 14, 59), true));
    // The next one was waiting: "dressed?", due at 7:13. Behind it, breakfast has begun without a tap.
    Expect(Run(e, At(7, 15), At(7, 15, 30)), "7:15:00A ");
    CHECK(e.GetView(At(7, 15, 30)).askIcon == 1);
    e.Answer(At(7, 15, 30), true);
    CHECK(e.GetView(At(7, 15, 30)).icon == 2 && e.GetView(At(7, 15, 30)).active);
  }

  void RemindersUnlessDone() {
    auto e = Morning();
    Run(e, At(6, 59), At(7, 6));
    CHECK(e.GetView(At(7, 6)).active && e.GetView(At(7, 6)).icon == 1);
    CHECK(e.CompleteStep(At(7, 6), 0));
    CHECK(!e.CompleteStep(At(7, 6), 0));
    const auto v = e.GetView(At(7, 7));
    CHECK(v.phase == Phase::Run && v.icon == 1 && !v.active); // stays, faded, until breakfast begins
    std::string got = Run(e, At(7, 7), At(7, 9));
    Expect(got, "7:08:00A ");
    e.Answer(At(7, 9), true);
    // No reminder and no question for the finished step. Breakfast: 1/2 and 3/4 of 17 minutes
    Expect(Run(e, At(7, 9, 1), At(7, 31, 59)), "7:15:00s 7:23:30r 7:27:45r ");
    CHECK(e.GetView(At(7, 31)).icon == 2);
  }

  void NotYetAsksAgain() {
    auto e = Morning();
    Run(e, At(6, 59), At(7, 5, 10));
    e.CompleteStep(At(7, 5, 10), 0);
    Expect(Run(e, At(7, 5, 11), At(7, 8)), "7:08:00A ");
    CHECK(e.Answer(At(7, 8), false));
    CHECK(!e.Answer(At(7, 8), false));
    Expect(Run(e, At(7, 8, 1), At(7, 10)), "7:10:00A ");
    e.Answer(At(7, 10), false);
    Expect(Run(e, At(7, 10, 1), At(7, 12)), "7:12:00A ");
    e.Answer(At(7, 12), false); // the third time was the last
    Expect(Run(e, At(7, 12, 1), At(7, 22)), "7:15:00s ");
  }

  void YesToAStepMarksItDone() {
    auto e = Morning();
    Run(e, At(6, 59), At(7, 8));
    e.Answer(At(7, 8), true);
    Expect(Run(e, At(7, 8, 1), At(7, 13)), "7:10:00r 7:13:00A ");
    CHECK(e.GetView(At(7, 13)).askIcon == 1);
    e.Answer(At(7, 13), true);
    CHECK(!e.GetView(At(7, 13)).active);
    Expect(DialText(e, At(7, 13)), "7:00-7:05 7:05-7:15+ 7:15-7:32 7:32-7:38 7:38-7:43 7:43-7:48 7:48-7:50 ");
  }

  // Answers everything with yes, and leaves at the given time
  void Leave(Engine& e, uint16_t date, Moment out) {
    for (Moment t = At(6, 59, 0, date); t.second <= out.second; t.second++) {
      e.Tick(t);
      e.Answer(t, true);
    }
    CHECK(e.CompleteStep(out, 5));
  }

  void OutInTimeEarnsAStar() {
    auto e = Morning();
    Leave(e, monday, At(7, 50));
    const auto v = e.GetView(At(7, 50));
    CHECK(v.phase == Phase::Idle && v.starToday && v.finishedToday);
    CHECK(e.GetRewards().stars == 1 && e.GetRewards().streak == 1 && e.GetRewards().bestStreak == 1);
    Expect(Run(e, At(7, 50, 1), At(8, 30)), "");
    CHECK(e.RecordCount() == 1 && DialText(e, At(7, 51)).empty());
    uint8_t r[recordSize];
    e.SaveRecords(r);
    // Breakfast is never asked for and was not tapped
    CHECK(r[4] == 6 && r[5] == 3 && r[6] == 0b111101 && (r[8] | r[9] << 8) == 7 * 60 + 50);
  }

  void LateKnocksAndKeepsTheOpenSteps() {
    auto e = Morning();
    for (Moment t = At(6, 59); t.second < At(7, 50).second; t.second++) {
      e.Tick(t);
      e.Answer(t, false);
    }
    Expect(Run(e, At(7, 50), At(7, 53)), "7:50:00L 7:52:00L ");
    auto v = e.GetView(At(7, 53));
    CHECK(v.phase == Phase::Late && v.lateMinutes == 3 && v.doorIcon == 6 && v.openCount == 3);
    CHECK(v.openSteps[0] == 2 && v.openSteps[2] == 4);
    CHECK(e.CompleteStep(At(7, 53), 4));
    v = e.GetView(At(7, 53));
    CHECK(v.openCount == 3 && v.openSteps[0] == 1 && v.openIcons[2] == 4);
    CHECK(e.CompleteStep(At(7, 53), 5));
    v = e.GetView(At(7, 53));
    CHECK(v.phase == Phase::Idle && v.finishedToday && !v.starToday && e.GetRewards().stars == 0);
  }

  void ForgottenRoutineCloses() {
    auto e = Morning();
    Run(e, At(6, 59), At(8, 10));
    CHECK(e.RecordCount() == 1 && e.GetView(At(8, 10)).phase == Phase::Idle);
    uint8_t r[recordSize];
    e.SaveRecords(r);
    CHECK(r[5] == 0 && r[6] == 0 && r[8] == 0xff && r[9] == 0xff);
  }

  void StepsAreCutAtWakeTime() {
    auto e = Morning();
    const uint16_t wednesday = monday + 2;
    // 53 minutes of steps in 45 minutes: no sunrise, and getting dressed is shorter
    CHECK(e.Tick(At(7, 0, 0, wednesday)) == Event::Start);
    Expect(DialText(e, At(7, 0, 0, wednesday)), "7:00-7:22 7:22-7:39 7:39-7:43 7:43-7:45 ");
    CHECK(e.GetView(At(7, 0, 0, wednesday)).phase == Phase::Run);
    // Only the last hour before leaving fits on the clock. The hand waits at its beginning.
    e.Tick(At(18, 40, 0, wednesday));
    const auto dial = e.GetDial(At(18, 45, 0, wednesday));
    Expect(DialText(e, At(18, 45, 0, wednesday)), "19:00-19:55 19:55-20:00 ");
    CHECK(dial.now == 19 * 3600 && dial.leave == 20 * 3600);
  }

  void QuietTimeEndsWithANudge() {
    auto e = Morning();
    const uint16_t wednesday = monday + 2;
    const auto events = Run(e, At(18, 29, 0, wednesday), At(19, 56, 0, wednesday));
    CHECK(events.find("18:39:30w 19:54:00n 19:55:00s ") != std::string::npos);
  }

  void ATapEndsTheSunrise() {
    auto e = Morning();
    Run(e, At(6, 59), At(7, 1));
    CHECK(e.GetView(At(7, 1)).phase == Phase::Wake && e.GetView(At(7, 1)).sunrise == 51);
    CHECK(e.SkipSunrise(At(7, 1)));
    CHECK(!e.SkipSunrise(At(7, 1)));
    const auto v = e.GetView(At(7, 1));
    CHECK(v.phase == Phase::Run && v.icon == 1 && !v.active);
    Expect(Run(e, At(7, 1, 1), At(7, 5)), "7:05:00s ");
  }

  void RestartKeepsProgress() {
    auto e = Morning();
    Run(e, At(6, 59), At(7, 8));
    e.Answer(At(7, 8), true);
    e.CompleteStep(At(7, 9), 0);
    e.SetStars(7, false);
    uint8_t p[progressSize];
    uint8_t r[rewardsSize];
    e.SaveProgress(p);
    e.SaveRewards(r);
    auto f = Morning();
    f.RestoreProgress(p);
    f.RestoreRewards(r);
    CHECK(f.Tick(At(7, 10)) == Event::Start); // shows the routine again
    CHECK(f.GetView(At(7, 10)).phase == Phase::Run && !f.GetView(At(7, 10)).active && f.GetRewards().stars == 7);
    Expect(Run(f, At(7, 10, 1), At(7, 15)), "7:15:00s ");
  }

  void NewPlanDuringARoutine() {
    auto e = Morning();
    Run(e, At(6, 59), At(7, 8));
    e.Answer(At(7, 8), true);
    e.CompleteStep(At(7, 8), 0);
    const auto same = Load("school-morning.bin");
    e.SetPlan(same.data(), same.size());
    Expect(Run(e, At(7, 8, 1), At(7, 16)), "7:15:00s ");
    const auto empty = Load("empty.bin");
    e.SetPlan(empty.data(), empty.size());
    const auto o = e.GetOptions();
    CHECK(o.evenReminders && o.starGoal == 10 && o.treatIcon == 70 && o.repeatMinutes == 5);
    CHECK(e.Tick(At(7, 17)) == Event::None);
    CHECK(e.GetView(At(7, 17)).phase == Phase::Idle && e.RecordCount() == 0);
  }

  void TapsAreShared() {
    // school-morning: the last step is the door
    auto e = Morning();
    CHECK(e.GetProgress(At(6, 59)) == Progress {});
    CHECK(!e.MarkDone(At(6, 59), {monday, 420, 1}));
    e.Tick(At(7, 20));
    e.CompleteStep(At(7, 20), 1);
    auto p = e.GetProgress(At(7, 20));
    CHECK(p.date == monday && p.wake == 420 && p.done == 2 && p.asking == Progress::notAsking);
    // Another day's or routine's taps change nothing, nor does a tap that is known
    CHECK(!e.MarkDone(At(7, 20), {monday - 1, 420, 1}));
    CHECK(!e.MarkDone(At(7, 20), {monday, 421, 1}));
    CHECK(!e.MarkDone(At(7, 20), p));
    CHECK(e.MarkDone(At(7, 20), {monday, 420, 1}));
    CHECK(e.GetProgress(At(7, 20)).done == 3);
    // Bits of steps and questions that this routine doesn't have
    const auto dial = e.GetDial(At(7, 20));
    e.MarkDone(At(7, 20), {monday, 420, 0xfff00000});
    CHECK(e.GetDial(At(7, 20)) == dial && e.GetRewards().stars == 0);
  }

  void ATapElsewhereAnswersTheQuestion() {
    auto e = Morning();
    e.Tick(At(7, 0));
    Moment t = At(7, 0, 1);
    while (e.Tick(t) != Event::Ask) {
      t.second++;
    }
    const auto asking = e.GetProgress(t).asking;
    CHECK(asking != Progress::notAsking && e.GetView(t).phase == Phase::Ask);
    CHECK(e.MarkDone(t, {monday, 420, 1U << asking}));
    CHECK(e.GetProgress(t).asking == Progress::notAsking && e.GetView(t).phase == Phase::Run);
    // The door on the tablet ends the routine here too, with one star
    CHECK(e.MarkDone(t, {monday, 420, 0xfff}));
    CHECK(e.GetProgress(t) == Progress {} && e.RecordCount() == 1 && e.GetRewards().stars == 1);
    CHECK(!e.MarkDone(t, {monday, 420, 0xfff}) && e.RecordCount() == 1);
  }

  Engine Afternoon() {
    Engine e;
    const auto plan = Load("afternoon.bin");
    CHECK(e.SetPlan(plan.data(), plan.size()) == PlanError::None);
    return e;
  }

  // 16:00 to 18:00, a reminder every 30 minutes: books, lunch box, sports things
  void AChecklistInAnyOrder() {
    auto e = Afternoon();
    Expect(Run(e, At(15, 59), At(16, 40)), "16:00:00S 16:30:00r ");
    auto v = e.GetView(At(16, 40));
    CHECK(v.phase == Phase::Run && v.kind == Kind::Checklist && v.active && v.icon == 15);
    CHECK(!e.OpenChecklist(At(15, 0)) && e.OpenChecklist(At(16, 40)) && !e.OpenChecklist(At(16, 40)));
    CHECK(e.GetView(At(16, 40)).askIcon == 15 && e.GetProgress(At(16, 40)).kind == Kind::Checklist);
    // Books not yet, lunch box yes, sports things not yet: back to the clock with two left
    CHECK(e.Answer(At(16, 40), false) && e.GetView(At(16, 40)).askIcon == 27);
    CHECK(e.Answer(At(16, 40), true) && e.GetView(At(16, 40)).askIcon == 17);
    CHECK(e.Answer(At(16, 40), false));
    v = e.GetView(At(16, 40));
    CHECK(v.phase == Phase::Run && v.icon == 15);
    const auto dial = e.GetDial(At(16, 40));
    CHECK(dial.checklist && dial.count == 3 && dial.slices[1].done && !dial.slices[2].done && dial.slices[2].to == 3600);
    Expect(Run(e, At(16, 40, 1), At(17, 1)), "17:00:00r ");
    // The second round only has what is left
    e.OpenChecklist(At(17, 1));
    CHECK(e.Answer(At(17, 1), true) && e.GetView(At(17, 1)).askIcon == 17);
    CHECK(e.Answer(At(17, 1), true));
    v = e.GetView(At(17, 1));
    CHECK(v.phase == Phase::Idle && !v.finishedToday && v.lastStar && v.starToday);
    CHECK(e.GetRewards().stars == 1 && e.GetRewards().streak == 0);
    Expect(Run(e, At(17, 1, 1), At(19, 9)), "");
    uint8_t r[recordSize];
    CHECK(e.SaveRecords(r) == recordSize && r[5] == 7 && r[6] == 7);
  }

  void AnUnfinishedChecklistJustEnds() {
    auto e = Afternoon();
    Run(e, At(15, 59), At(17, 59, 59));
    e.OpenChecklist(At(17, 59, 59));
    e.Answer(At(17, 59, 59), true);
    Expect(Run(e, At(18, 0), At(18, 30)), "");
    CHECK(e.GetView(At(18, 0)).phase == Phase::Idle && e.RecordCount() == 1 && e.GetRewards().stars == 0);
  }

  void AnEveningWithoutSunrise() {
    auto e = Afternoon();
    e.Tick(At(7, 0));
    e.CompleteStep(At(7, 0), 0);
    CHECK(e.GetRewards().stars == 1 && e.GetView(At(12, 0)).starToday);
    Expect(Run(e, At(19, 9), At(19, 30)), "19:10:00S 19:15:00r 19:20:00s 19:23:00A 19:25:00s ");
    e.Answer(At(19, 30), true);
    Expect(Run(e, At(19, 30, 1), At(19, 32)), "19:32:00L ");
    CHECK(e.CompleteStep(At(19, 32), 2));
    const auto v = e.GetView(At(19, 32));
    // Late, but the morning's star and streak stay
    CHECK(v.phase == Phase::Idle && v.starToday && !v.lastStar && e.GetRewards().stars == 1 && e.GetRewards().streak == 1);
    // In time it earns one of its own, and the streak still only counts mornings
    e = Afternoon();
    e.Tick(At(7, 0));
    e.CompleteStep(At(7, 0), 0);
    e.Tick(At(19, 30));
    CHECK(e.CompleteStep(At(19, 30), 2) && e.GetView(At(19, 30)).lastStar);
    CHECK(e.GetRewards().stars == 2 && e.GetRewards().streak == 1);
  }

  void MorningsAreKeptLongest() {
    Engine e;
    std::vector<uint8_t> records;
    for (uint8_t i = 0; i < maxRecords; i++) {
      records.insert(records.end(), {i, 0, 0, 0, 1, uint8_t(i == 3 ? 4 : 0), 0, 0, 0xff, 0xff});
    }
    e.RestoreRecords(records.data(), records.size());
    const auto plan = Load("afternoon.bin");
    e.SetPlan(plan.data(), plan.size());
    e.Tick(At(7, 0));
    e.CompleteStep(At(7, 0), 0);
    e.SaveRecords(records.data());
    CHECK(records[0] == 0 && records[2 * recordSize] == 2 && records[3 * recordSize] == 4);
  }

  void ClockChanges() {
    auto e = Morning();
    CHECK(e.Tick(At(3, 0)) == Event::None);
    CHECK(e.Tick(At(7, 34)) == Event::Start); // no burst of missed signals
    // Questions that were missed are still asked, "is it done?" only for the current step
    CHECK(e.Tick(At(7, 34, 1)) == Event::Ask && e.GetView(At(7, 34, 1)).askIcon == 26);
    e.Answer(At(7, 34, 1), true);
    Expect(Run(e, At(7, 34, 2), At(7, 36)), "7:35:00r 7:36:00A ");
    CHECK(e.Tick(At(6, 0)) == Event::None);
    CHECK(e.Tick(At(7, 0)) == Event::Start);
  }

  // The same rule as in the tablet app and on the server
  void ASickDayKeepsTheStreak() {
    for (const bool started : {true, false}) {
      Engine e;
      for (uint8_t day = 1; day <= 3; day++) {
        std::vector<uint8_t> plan {'F', 'P', 3, 1,  0, 0, 0, 0, 0, 0, 1, 3, 20, 5, 69, 0, day,
                                   80,  0,   1, 10, 1, 1, 0, 0, 0, 6, 0, 5, 0, 0, 0,  0, 0,  0};
        plan = Sealed(plan);
        CHECK(e.SetPlan(plan.data(), plan.size()) == PlanError::None);
        const uint16_t date = 80 * 256 + day;
        if (day != 2) {
          e.Tick({date, 256 * 60});
          CHECK(e.CompleteStep({date, 256 * 60}, 0));
        } else if (started) {
          e.Tick({date, 256 * 60});
          e.Tick({date, 300 * 60});
          CHECK(e.RecordCount() == 2 && e.MissedCount() == 1);
        }
      }
      CHECK(e.GetRewards().streak == 2 && e.GetRewards().stars == 2);
    }
  }

  void StreaksCountRoutineDays() {
    Engine e;
    for (int day = 0; day < 20; day++) {
      std::vector<uint8_t> plan {'F', 'P', 3, 1,  0, 0, 0, 0, 0, 0, 1, 3, 20, 5, 69, 0, uint8_t(day),
                                 80,  0,   1, 10, 1, 1, 0, 0, 0, 6, 0, 5, 0, 0, 0,  0, 0,  0};
      plan = Sealed(plan);
      CHECK(e.SetPlan(plan.data(), plan.size()) == PlanError::None);
      const uint16_t date = 80 * 256 + day;
      const uint32_t late = day == 3 ? 601 : 0;
      e.Tick({date, 256 * 60});
      CHECK(e.CompleteStep({date, 256 * 60 + late}, 0));
      CHECK(e.GetRewards().streak == (day < 3 ? day + 1 : day - 3));
    }
    CHECK(e.GetRewards().stars == 19 && e.GetRewards().bestStreak == 16);
    e.SetStars(0, true);
    CHECK(e.GetRewards().stars == 0 && e.GetRewards().streak == 0 && e.GetRewards().bestStreak == 16);
    // Only the last results are kept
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

int main(int, char** argv) {
  vectors = argv[1];
  PlansAreChecked();
  BadPlanKeepsTheOldOne();
  EventsFollowTheClock();
  RemindersUnlessDone();
  NotYetAsksAgain();
  YesToAStepMarksItDone();
  OutInTimeEarnsAStar();
  LateKnocksAndKeepsTheOpenSteps();
  ForgottenRoutineCloses();
  StepsAreCutAtWakeTime();
  QuietTimeEndsWithANudge();
  ATapEndsTheSunrise();
  RestartKeepsProgress();
  NewPlanDuringARoutine();
  TapsAreShared();
  ATapElsewhereAnswersTheQuestion();
  AChecklistInAnyOrder();
  AnUnfinishedChecklistJustEnds();
  AnEveningWithoutSunrise();
  MorningsAreKeptLongest();
  ClockChanges();
  ASickDayKeepsTheStreak();
  StreaksCountRoutineDays();
  std::puts("routine tests passed");
}
