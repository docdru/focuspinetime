#pragma once

#include <FreeRTOS.h>
#include <timers.h>
#include <cstdint>

namespace Pinetime {
  namespace Controllers {

    class MotorController {
    public:
      MotorController() = default;

      void Init();
      void RunForDuration(uint8_t motorDuration);
      /** Vibrates pulses times for on ms (at most 255), one pulse every period ms. */
      void RunPattern(uint8_t pulses, uint8_t on, uint16_t period);
      void StartRinging();
      void StopRinging();
      bool IsRinging();

    private:
      static void Ring(TimerHandle_t xTimer);
      static void NextPulse(TimerHandle_t xTimer);
      static void StopMotor(TimerHandle_t xTimer);
      TimerHandle_t shortVib;
      TimerHandle_t longVib;
      TimerHandle_t patternVib;
      uint8_t pulsesLeft = 0;
      uint8_t pulseLength = 0;
    };
  }
}
