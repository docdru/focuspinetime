#pragma once
#include <chrono>

namespace Pinetime::Controllers {
  class DateTime {
  public:
    std::chrono::system_clock::time_point now;

    std::chrono::system_clock::time_point CurrentDateTime() {
      return now;
    }
  };
}
