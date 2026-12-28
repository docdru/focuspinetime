#pragma once
#include <array>
#include <cstdint>
#define min // workaround: nimble's min/max macros conflict with libstdc++
#define max
#include <host/ble_gap.h>
#include <host/ble_uuid.h>
#undef max
#undef min
#include "components/routine/Routine.h"

namespace Pinetime {
  namespace Controllers {
    class RoutineController;

    /** Receives plans from the phone and hands out the results. See protocol/PROTOCOL.md. */
    class RoutineService {
    public:
      explicit RoutineService(RoutineController& routineController);
      void Init();
      int OnAccess(uint16_t attributeHandle, ble_gatt_access_ctxt* context);

      // 7a1c0000-5f3e-4d2b-9c86-e0b4a1d7f250
      static const ble_uuid128_t serviceUuid;

    private:
      int OnCommand(os_mbuf* om);

      RoutineController& routineController;
      uint16_t commandHandle = 0;
      uint16_t statusHandle = 0;
      uint16_t resultsHandle = 0;

      std::array<uint8_t, Routine::maxPlanSize> buffer;
      size_t expected = 0;
      size_t received = 0;

      ble_gatt_chr_def characteristicDefinition[4];
      ble_gatt_svc_def serviceDefinition[2];
    };
  }
}
