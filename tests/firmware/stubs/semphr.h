#pragma once
// The test has only one task
using SemaphoreHandle_t = void*;

inline SemaphoreHandle_t xSemaphoreCreateMutex() {
  return nullptr;
}

inline void xSemaphoreTake(SemaphoreHandle_t, uint32_t) {
}

inline void xSemaphoreGive(SemaphoreHandle_t) {
}
