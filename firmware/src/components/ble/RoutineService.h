#pragma once
#include <array>
#include <cstdint>
#define min // workaround: nimble's min/max macros conflict with libstdc++
#define max
#include <host/ble_gap.h>
#include <host/ble_uuid.h>
#undef max
#undef min
#include "components/firmwarevalidator/FirmwareValidator.h"
#include "components/routine/Routine.h"

namespace Pinetime {
  namespace Controllers {
    class Battery;
    class RoutineController;

    /** Receives plans from the phone and hands out the results. See protocol/PROTOCOL.md. */
    class RoutineService {
    public:
      RoutineService(RoutineController& routineController, const Battery& batteryController);
      void Init();
      int OnAccess(uint16_t attributeHandle, ble_gatt_access_ctxt* context);

      /** Tells the phone about a tap at once. */
      void NotifyProgress(uint16_t connectionHandle);

      // 7a1c0000-5f3e-4d2b-9c86-e0b4a1d7f250
      static const ble_uuid128_t serviceUuid;

    private:
      static constexpr size_t progressSize = 10;
      int OnCommand(os_mbuf* om);
      std::array<uint8_t, progressSize> Progress() const;

      RoutineController& routineController;
      const Battery& batteryController;
      FirmwareValidator firmwareValidator;
      uint16_t commandHandle = 0;
      uint16_t statusHandle = 0;
      uint16_t resultsHandle = 0;
      uint16_t progressHandle = 0;

      std::array<uint8_t, Routine::maxPlanSize> buffer;
      size_t expected = 0;
      size_t received = 0;

      ble_gatt_chr_def characteristicDefinition[5];
      ble_gatt_svc_def serviceDefinition[2];
    };
  }
}
