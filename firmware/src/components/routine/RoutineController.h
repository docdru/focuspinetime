#pragma once

#include <FreeRTOS.h>
#include <semphr.h>
#include "components/routine/Routine.h"

namespace Pinetime {
  namespace Controllers {
    class DateTime;
    class FS;

    /**
     * Shares the routine engine between the tasks and keeps its data in the external flash.
     * SystemTask calls Tick, DisplayApp shows the result and writes the files, the Bluetooth task brings new plans.
     */
    class RoutineController {
    public:
      RoutineController(DateTime& dateTimeController, FS& fs);

      void Init();

      /** @return true if DisplayApp has something to do: an event to show or data to save */
      bool Tick();
      /** Returns the event of the last ticks and clears it. */
      Routine::Event TakeEvent();
      /** Writes what has changed. The external flash must be awake. What can't be written is tried again later. */
      void Save();

      // What the child can do, see Routine::Engine
      bool SkipSunrise();
      bool CompleteStep(uint8_t index);
      bool Answer(bool yes);
      bool OpenChecklist();
      /** What was tapped on the tablet. */
      void MarkDone(const Routine::Progress& progress);

      Routine::Progress GetProgress();
      /** @return true once after each change of the progress */
      bool ProgressChanged();

      Routine::View GetView();
      Routine::Dial GetDial();
      Routine::Options GetOptions();
      Routine::Rewards GetRewards();
      void SetStars(uint16_t stars, bool clearStreak);

      Routine::PlanError SetPlan(const uint8_t* data, size_t size);

      struct Status {
        uint8_t entryCount;
        uint32_t planId;
        uint8_t recordCount;
      };

      Status GetStatus();
      size_t CopyRecords(uint8_t* out);

    private:
      Routine::Moment Now() const;
      size_t ReadFile(const char* name, uint8_t* data, size_t size);
      bool WriteFile(const char* name, const uint8_t* data, size_t size);

      DateTime& dateTimeController;
      FS& fs;
      SemaphoreHandle_t mutex = nullptr;
      Routine::Engine engine;
      Routine::Event pendingEvent = Routine::Event::None;
      uint32_t lastSecond = UINT32_MAX;
      Routine::Progress lastProgress;
      bool planChanged = false;
      bool resultsChanged = false;
      uint8_t saveAgainIn = 0; // seconds until the next try, 0 = the last one worked
    };
  }
}
