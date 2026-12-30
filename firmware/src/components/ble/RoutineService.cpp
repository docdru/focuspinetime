#include "components/ble/RoutineService.h"
#include "components/battery/BatteryController.h"
#include "components/routine/RoutineController.h"
#include <nrf_log.h>

using namespace Pinetime::Controllers;

namespace {
  // 7a1cxxxx-5f3e-4d2b-9c86-e0b4a1d7f250
  constexpr ble_uuid128_t Uuid(uint8_t id) {
    return ble_uuid128_t {.u = {.type = BLE_UUID_TYPE_128},
                          .value = {0x50, 0xf2, 0xd7, 0xa1, 0xb4, 0xe0, 0x86, 0x9c, 0x2b, 0x4d, 0x3e, 0x5f, id, 0x00, 0x1c, 0x7a}};
  }

  constexpr ble_uuid128_t commandUuid {Uuid(1)};
  constexpr ble_uuid128_t statusUuid {Uuid(2)};
  constexpr ble_uuid128_t resultsUuid {Uuid(3)};
  constexpr ble_uuid128_t progressUuid {Uuid(4)};

  enum class Command : uint8_t { Begin = 1, Data = 2, Commit = 3, Stars = 4, Done = 5 };

  constexpr int errorBase = 0x90;
  constexpr int errorSequence = 0x9F;
  constexpr size_t maxDataHeader = 3;
  constexpr size_t starsSize = 4;
  constexpr size_t doneSize = 9;

  // Only a phone that was paired with the code on the watch's display may read or write
  constexpr ble_gatt_chr_flags readFlags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC | BLE_GATT_CHR_F_READ_AUTHEN;
  constexpr ble_gatt_chr_flags writeFlags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_ENC | BLE_GATT_CHR_F_WRITE_AUTHEN;

  int RoutineServiceCallback(uint16_t /*connectionHandle*/, uint16_t attributeHandle, ble_gatt_access_ctxt* context, void* arg) {
    return static_cast<RoutineService*>(arg)->OnAccess(attributeHandle, context);
  }

  int Append(os_mbuf* om, const uint8_t* data, size_t size) {
    return os_mbuf_append(om, data, size) == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
  }
}

constinit const ble_uuid128_t RoutineService::serviceUuid {Uuid(0)};

RoutineService::RoutineService(RoutineController& routineController, const Battery& batteryController)
  : routineController {routineController},
    batteryController {batteryController},
    characteristicDefinition {
      {.uuid = &commandUuid.u, .access_cb = RoutineServiceCallback, .arg = this, .flags = writeFlags, .val_handle = &commandHandle},
      {.uuid = &statusUuid.u, .access_cb = RoutineServiceCallback, .arg = this, .flags = readFlags, .val_handle = &statusHandle},
      {.uuid = &resultsUuid.u, .access_cb = RoutineServiceCallback, .arg = this, .flags = readFlags, .val_handle = &resultsHandle},
      {.uuid = &progressUuid.u,
       .access_cb = RoutineServiceCallback,
       .arg = this,
       .flags = readFlags | BLE_GATT_CHR_F_NOTIFY,
       .val_handle = &progressHandle},
      {0}},
    serviceDefinition {{.type = BLE_GATT_SVC_TYPE_PRIMARY, .uuid = &serviceUuid.u, .characteristics = characteristicDefinition}, {0}} {
}

void RoutineService::Init() {
  int res = ble_gatts_count_cfg(serviceDefinition);
  ASSERT(res == 0);
  res = ble_gatts_add_svcs(serviceDefinition);
  ASSERT(res == 0);
}

int RoutineService::OnAccess(uint16_t attributeHandle, ble_gatt_access_ctxt* context) {
  // A new firmware goes back to the old one at the next restart unless it is confirmed. It has started and talks to a paired
  // phone, which could install another one. InfiniTime asks the user instead, but this one must not wait for a parent.
  firmwareValidator.Validate();

  if (attributeHandle == commandHandle) {
    return OnCommand(context->om);
  }
  if (attributeHandle == statusHandle) {
    const auto status = routineController.GetStatus();
    const auto rewards = routineController.GetRewards();
    const uint8_t data[] = {Routine::formatVersion,
                            status.entryCount,
                            static_cast<uint8_t>(status.planId),
                            static_cast<uint8_t>(status.planId >> 8),
                            static_cast<uint8_t>(status.planId >> 16),
                            static_cast<uint8_t>(status.planId >> 24),
                            status.recordCount,
                            static_cast<uint8_t>(rewards.stars),
                            static_cast<uint8_t>(rewards.stars >> 8),
                            static_cast<uint8_t>(rewards.streak),
                            static_cast<uint8_t>(rewards.streak >> 8),
                            static_cast<uint8_t>(rewards.bestStreak),
                            static_cast<uint8_t>(rewards.bestStreak >> 8)};
    return Append(context->om, data, sizeof(data));
  }
  if (attributeHandle == resultsHandle) {
    uint8_t data[Routine::maxRecords * Routine::recordSize];
    return Append(context->om, data, routineController.CopyRecords(data));
  }
  if (attributeHandle == progressHandle) {
    const auto data = Progress();
    return Append(context->om, data.data(), data.size());
  }
  return BLE_ATT_ERR_UNLIKELY;
}

std::array<uint8_t, RoutineService::progressSize> RoutineService::Progress() const {
  const auto p = routineController.GetProgress();
  return {static_cast<uint8_t>(p.date),
          static_cast<uint8_t>(p.date >> 8),
          static_cast<uint8_t>(p.wake),
          static_cast<uint8_t>(p.wake >> 8),
          static_cast<uint8_t>(p.done),
          static_cast<uint8_t>(p.done >> 8),
          static_cast<uint8_t>(p.done >> 16),
          static_cast<uint8_t>(p.done >> 24),
          p.asking,
          static_cast<uint8_t>((batteryController.IsPowerPresent() ? 1 : 0) | static_cast<uint8_t>(p.kind) << 1)};
}

void RoutineService::NotifyProgress([[maybe_unused]] uint16_t connectionHandle) {
#ifndef FOCUSPINETIME_SIMULATOR // it has no connections
  // Notifications have no permissions of their own: only to a phone that was paired
  ble_gap_conn_desc connection;
  if (ble_gap_conn_find(connectionHandle, &connection) != 0 || !connection.sec_state.authenticated) {
    return;
  }
  const auto data = Progress();
  auto* om = ble_hs_mbuf_from_flat(data.data(), data.size());
  if (om != nullptr) {
    ble_gattc_notify_custom(connectionHandle, progressHandle, om);
  }
#endif
}

int RoutineService::OnCommand(os_mbuf* om) {
  const size_t size = OS_MBUF_PKTLEN(om);
  uint8_t header[maxDataHeader] = {};
  if (size == 0 || os_mbuf_copydata(om, 0, size < maxDataHeader ? size : maxDataHeader, header) != 0) {
    return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
  }
  const size_t value = header[1] | (header[2] << 8);
  switch (static_cast<Command>(header[0])) {
    case Command::Begin:
      expected = received = 0;
      if (size != maxDataHeader) {
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
      }
      if (value > buffer.size()) {
        return errorBase + static_cast<int>(Routine::PlanError::Size);
      }
      expected = value;
      return 0;
    case Command::Data: {
      if (size <= maxDataHeader) {
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
      }
      const size_t count = size - maxDataHeader;
      if (value != received || count > expected - received) {
        return errorSequence;
      }
      if (os_mbuf_copydata(om, maxDataHeader, count, buffer.data() + received) != 0) {
        return BLE_ATT_ERR_UNLIKELY;
      }
      received += count;
      return 0;
    }
    case Command::Commit: {
      if (expected == 0 || received != expected) {
        return errorSequence;
      }
      const auto error = routineController.SetPlan(buffer.data(), received);
      expected = received = 0;
      return error == Routine::PlanError::None ? 0 : errorBase + static_cast<int>(error);
    }
    case Command::Stars: {
      uint8_t clearStreak = 0;
      if (size != starsSize || os_mbuf_copydata(om, maxDataHeader, 1, &clearStreak) != 0) {
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
      }
      routineController.SetStars(value, clearStreak != 0);
      return 0;
    }
    case Command::Done: {
      uint8_t data[doneSize];
      if (size != doneSize || os_mbuf_copydata(om, 0, doneSize, data) != 0) {
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
      }
      const uint32_t done = data[5] | (data[6] << 8) | (data[7] << 16) | (static_cast<uint32_t>(data[8]) << 24);
      routineController.MarkDone({.date = static_cast<uint16_t>(value), .wake = static_cast<uint16_t>(data[3] | (data[4] << 8)), .done = done});
      return 0;
    }
  }
  return BLE_ATT_ERR_REQ_NOT_SUPPORTED;
}
