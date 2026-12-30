#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

// The routine engine: decides what the child sees and when the watch vibrates.
// Plain C++ without FreeRTOS, LVGL or Bluetooth, so that it runs in unit tests on a PC (tests/firmware).
// The binary formats are described in protocol/PROTOCOL.md.
namespace Pinetime {
  namespace Controllers {
    namespace Routine {
      static constexpr uint8_t formatVersion = 3;
      static constexpr size_t maxPlanSize = 2560;
      static constexpr uint8_t maxEntries = 56;
      static constexpr uint8_t maxSteps = 12;
      static constexpr uint8_t maxQuestions = 8;
      static constexpr uint8_t maxStepMinutes = 120;
      static constexpr uint8_t maxReminders = 6;
      static constexpr uint8_t maxRecords = 16;
      static constexpr uint8_t colorCount = 8;
      static constexpr size_t recordSize = 10;
      static constexpr size_t progressSize = 8;
      static constexpr size_t rewardsSize = 10;
      /** The color of the time from waking up to the first step. */
      static constexpr uint8_t wakeColor = 0xff;

      /** Local time. date = days since 1970-01-01, second = seconds since local midnight. */
      struct Moment {
        uint16_t date = 0;
        uint32_t second = 0;
      };

      struct Step {
        uint8_t icon;
        uint8_t color;
        uint8_t minutes;
        uint8_t reminders;
        uint8_t askAfter; // minutes until the question whether the step is done, 0 = never
      };

      /** A question that belongs to no step, or to one but is asked for something else ("Fresh underwear?"). */
      struct Question {
        uint8_t icon;
        uint16_t at; // minutes after midnight
      };

      enum class Kind : uint8_t {
        Morning,  // begins with a sunrise, and being out of the door in time earns a star
        Routine,  // the same for another time of the day, without sunrise
        Checklist // things to do in any order between wake and leave time, for a star too; the minutes of its steps mean nothing
      };

      struct Entry {
        uint16_t date;
        uint16_t wake;  // minutes after midnight
        uint16_t leave; // minutes after midnight
        uint8_t stepCount;
        uint8_t questionCount;
        Kind kind;
        uint8_t remindEvery; // minutes, for a checklist, 0 = never
        size_t offset;       // of the first step
      };

      /** The parents' settings for all routines. */
      struct Options {
        bool evenReminders = false; // otherwise closer together toward the end of a step
        uint8_t sceneMinutes = 0;   // sunrise after waking up
        uint8_t repeatMinutes = 2;  // after "not yet"
        uint8_t maxRepeats = 3;
        uint8_t lateMinutes = 20;
        uint8_t starGoal = 5;
        uint8_t treatIcon = 0;
      };

      /** Ordered by importance: when several are due at once, the highest one wins. */
      enum class Event : uint8_t { None, Reminder, Wake, Nudge, Start, StepStart, Ask, Late };

      enum class PlanError : uint8_t { None, Size, Magic, Version, Checksum, Entry, Order };

      enum class Phase : uint8_t { Idle, Wake, Run, Ask, Late };

      struct View {
        static constexpr uint8_t maxOpen = 3;
        Phase phase = Phase::Idle;
        Kind kind = Kind::Morning;
        // Wake: 0 to 255, how far the sun has risen
        uint8_t sunrise = 0;
        // Run: the step whose time it is, or the first one, faded, before it begins. Checklist: the first open one
        uint8_t step = 0;
        uint8_t icon = 0;
        uint8_t color = 0;
        bool active = false;
        // Ask
        uint8_t askIcon = 0;
        // Late: the last step is the way out; before it, the last open ones
        uint16_t lateMinutes = 0;
        uint8_t doorIcon = 0;
        uint8_t openCount = 0;
        std::array<uint8_t, maxOpen> openSteps {};
        std::array<uint8_t, maxOpen> openIcons {};
        bool finishedToday = false; // the morning
        bool starToday = false;     // for anything
        bool lastStar = false;      // for the last one that ended today
        bool operator==(const View&) const = default;
      };

      /** A step on the clock face. Times are seconds since midnight. */
      struct Slice {
        uint32_t from;
        uint32_t to;
        uint8_t color;
        uint8_t icon;
        bool done;
        bool operator==(const Slice&) const = default;
      };

      /** The routine on the clock face: at most the last hour before leave time, so that nothing overlaps.
       *  A checklist has equal parts of a whole hour instead, which say nothing about the time. */
      struct Dial {
        std::array<Slice, maxSteps + 1> slices {};
        uint8_t count = 0;
        uint32_t begin = 0;
        uint32_t now = 0;
        uint32_t leave = 0;
        bool checklist = false;
        bool operator==(const Dial&) const = default;
      };

      struct Rewards {
        uint16_t stars = 0;
        uint16_t streak = 0;
        uint16_t bestStreak = 0;
        uint16_t lastStarDate = 0;
        uint16_t lastRoutineDate = 0;
      };

      struct Record {
        static constexpr uint8_t flagStar = 1;
        static constexpr uint8_t flagFinished = 2;
        static constexpr uint8_t flagExtra = 4; // not a morning
        static constexpr uint16_t notFinished = 0xffff;
        uint16_t date;
        uint16_t wake;
        uint8_t stepCount;
        uint8_t flags;
        uint16_t doneMask;
        uint16_t finishedAt; // minutes after midnight
      };

      /** The running routine, to share taps with the tablet. No date = none runs. */
      struct Progress {
        static constexpr uint8_t notAsking = 0xff;
        uint16_t date = 0;
        uint16_t wake = 0;
        uint32_t done = 0;          // bit 0 = first step, bit maxSteps = first question
        uint8_t asking = notAsking; // number of the bit it is about
        Kind kind = Kind::Morning;
        bool operator==(const Progress&) const = default;
      };

      uint32_t Crc32(const uint8_t* data, size_t size);

      /** The rules are those of RoutineEngine and Planner in MorningRoutine, so that watch and tablet agree. */
      class Engine {
      public:
        static PlanError Validate(const uint8_t* data, size_t size);

        /** Replaces the plan if it is valid. A routine that is running goes on if the new plan still contains it. */
        PlanError SetPlan(const uint8_t* data, size_t size);

        const uint8_t* PlanData() const {
          return plan.data();
        }

        size_t PlanSize() const {
          return planSize;
        }

        uint32_t PlanId() const;
        uint8_t EntryCount() const;
        Options GetOptions() const;

        /** Call about once a second. */
        Event Tick(Moment now);

        // What the child can do. @return false if there is nothing to do it to
        bool SkipSunrise(Moment now);
        /** The last step is going out of the door: it ends the routine. A checklist ends when all is done. */
        bool CompleteStep(Moment now, uint8_t index);
        bool Answer(Moment now, bool yes);
        /** Goes through the open things of a checklist, one question after the other. "Not yet" leaves one for later. */
        bool OpenChecklist(Moment now);
        /** What was tapped on another device. @param progress asking is ignored; ignored entirely if this routine doesn't run */
        bool MarkDone(Moment now, const Progress& progress);
        Progress GetProgress(Moment now) const;

        View GetView(Moment now) const;
        Dial GetDial(Moment now) const;

        const Rewards& GetRewards() const {
          return rewards;
        }

        void SetStars(uint16_t stars, bool clearStreak);

        /** Progress of the running routine, so that a restart doesn't lose it. */
        void SaveProgress(uint8_t* out) const; // progressSize bytes
        void RestoreProgress(const uint8_t* in);
        void SaveRewards(uint8_t* out) const; // rewardsSize bytes
        void RestoreRewards(const uint8_t* in);

        size_t RecordCount() const {
          return recordCount;
        }

        /** Grows with each record that Tick writes, also when the oldest one makes room for it. */
        uint32_t MissedCount() const {
          return missedCount;
        }

        /** Oldest first. @return bytes written (recordSize each) */
        size_t SaveRecords(uint8_t* out) const;
        void RestoreRecords(const uint8_t* in, size_t size);

      private:
        /** Seconds since midnight. Steps lie back to back before leave time and are cut off at wake time. */
        struct Span {
          uint32_t from;
          uint32_t to;
        };

        static constexpr uint8_t none = 0xff;

        Entry ReadEntry(size_t& offset) const;
        Step ReadStep(const Entry& entry, uint8_t index) const;
        Question ReadQuestion(const Entry& entry, uint8_t index) const;
        Span StepSpan(const Entry& entry, uint8_t index) const;
        uint8_t CurrentStep(const Entry& entry, uint32_t second) const; // none before the first step
        uint8_t NextOpen(const Entry& entry, uint8_t from) const; // none if all from there on are done
        uint32_t EndMinute(const Entry& entry) const;
        uint32_t SunriseEnd(const Entry& entry) const;
        std::optional<Entry> RunningEntry(Moment now) const;
        const Record* FindRecord(uint16_t date, uint16_t wake) const;
        Phase PhaseAt(const Entry& entry, uint32_t second) const;
        bool BelongsTo(const Entry& entry) const;
        void Begin(const Entry& entry);
        void PrepareQuestions(const Entry& entry, uint32_t second);
        uint32_t AskAt(const Entry& entry, uint8_t item) const; // 0 = never
        void CloseMissed(Moment now);
        void Finish(const Entry& entry, Moment now);
        void AddRecord(const Record& record);
        bool IsDone(uint8_t item) const;

        std::array<uint8_t, maxPlanSize> plan {};
        size_t planSize = 0;

        // Progress. Belongs to the entry with this date and wake time.
        uint16_t progressDate = 0;
        uint16_t progressWake = 0;
        uint16_t doneSteps = 0;
        uint8_t doneQuestions = 0;
        bool sunriseSkipped = false;

        // Questions by item: first "is it done?" for each step, then the others from maxSteps on
        static constexpr uint8_t maxItems = maxSteps + maxQuestions;
        uint8_t asking = none;
        std::array<uint8_t, maxItems> askCount {};
        std::array<uint32_t, maxItems> askAgain {}; // seconds since midnight, 0 = no more

        Rewards rewards;
        std::array<Record, maxRecords> records {};
        size_t recordCount = 0;
        uint32_t missedCount = 0;

        std::optional<Moment> lastTick;
        bool wasRunning = false;
      };
    }
  }
}
