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
      static constexpr uint8_t formatVersion = 1;
      static constexpr size_t maxPlanSize = 1024;
      static constexpr uint8_t maxEntries = 28;
      static constexpr uint8_t maxSteps = 12;
      static constexpr uint8_t maxStepMinutes = 120;
      static constexpr uint8_t maxReminders = 5;
      static constexpr uint8_t maxRecords = 16;
      static constexpr size_t recordSize = 10;
      static constexpr size_t progressSize = 6;
      /** After leave time the routine stays on screen this long before it is closed without a star. */
      static constexpr uint16_t lateMinutes = 20;
      /** An overdue step nudges at once and then every nudgeMinutes, nudgeCount times in all. */
      static constexpr uint8_t nudgeMinutes = 2;
      static constexpr uint8_t nudgeCount = 3;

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
      };

      struct Entry {
        uint16_t date;
        uint16_t start; // minutes after midnight
        uint8_t kind;
        uint8_t stepCount;
        uint16_t end; // leave time, minutes after midnight
        size_t stepsOffset;
      };

      /** Ordered by importance: when several are due at once, the highest one wins. */
      enum class Event : uint8_t { None, Reminder, StepStart, Start, Overdue, Leave };

      enum class PlanError : uint8_t { None, Size, Magic, Version, Checksum, Entry, Order };

      struct View {
        enum class Phase : uint8_t { Idle, Running };
        Phase phase = Phase::Idle;
        uint8_t stepIndex = 0;
        uint8_t stepCount = 0;
        uint16_t doneMask = 0;
        uint8_t icon = 0;
        uint8_t color = 0;
        uint32_t stepSeconds = 0;
        int32_t remainingSeconds = 0; // until the current step should be done, negative when overdue
        int32_t secondsToLeave = 0;   // negative when late
        // Idle only: the next routine of today
        std::optional<uint16_t> nextStart;
        uint8_t nextIcon = 0;
        // Result of the last routine that ended today
        bool finishedToday = false;
        bool starToday = false;
      };

      /** A piece of the clock face that belongs to a step. Times are seconds since midnight, at most one hour in all. */
      struct Wedge {
        enum class Kind : uint8_t { Ahead, Current, Overdue };
        uint32_t from;
        uint32_t to;
        uint8_t color;
        Kind kind;
        bool operator==(const Wedge&) const = default;
      };

      /** What is left of the routine, or the next routine if it starts within the hour. */
      struct Dial {
        std::array<Wedge, maxSteps + 1> wedges {};
        uint8_t count = 0;
      };

      struct Record {
        static constexpr uint8_t flagStar = 1;
        static constexpr uint8_t flagAllDone = 2;
        static constexpr uint16_t notFinished = 0xffff;
        uint16_t date;
        uint16_t start;
        uint8_t stepCount;
        uint8_t flags;
        uint16_t doneMask;
        uint16_t finishedAt; // minutes after midnight
      };

      uint32_t Crc32(const uint8_t* data, size_t size);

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

        /** Call about once a second. */
        Event Tick(Moment now);
        /** The child tapped. @return false if no routine is running */
        bool CompleteCurrentStep(Moment now);
        View GetView(Moment now) const;
        Dial GetDial(Moment now) const;

        /** Progress of the running routine, so that a restart doesn't lose it. */
        void SaveProgress(uint8_t* out) const; // progressSize bytes
        void RestoreProgress(const uint8_t* in);

        size_t RecordCount() const {
          return recordCount;
        }
        /** Oldest first. @return bytes written (recordSize each) */
        size_t SaveRecords(uint8_t* out) const;
        void RestoreRecords(const uint8_t* in, size_t size);

      private:
        Entry ReadEntry(size_t& offset) const;
        Step ReadStep(const Entry& entry, uint8_t index) const;
        std::optional<Entry> RunningEntry(Moment now) const;
        std::optional<Entry> NextEntry(Moment now) const;
        const Record* FindRecord(uint16_t date, uint16_t start) const;
        void CloseMissed(Moment now);
        uint8_t FirstOpenStep(const Entry& entry) const;
        uint16_t DoneMask(const Entry& entry) const;
        void AddRecord(const Entry& entry, uint16_t mask, uint16_t finishedAt, bool star);

        std::array<uint8_t, maxPlanSize> plan {};
        size_t planSize = 0;

        // Progress. Belongs to the entry with this date and start.
        uint16_t progressDate = 0;
        uint16_t progressStart = 0;
        uint16_t progressMask = 0;

        std::array<Record, maxRecords> records {};
        size_t recordCount = 0;

        std::optional<Moment> lastTick;
        bool wasRunning = false;
      };
    }
  }
}
