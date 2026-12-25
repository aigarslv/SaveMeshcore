#pragma once

#include <stdint.h>

namespace savemesh {

// The powersaving loop sleeps this long unless a packet wakes the radio, see main.cpp.
constexpr uint32_t MAX_SLEEP_MILLIS = 30000;

// True if a timer (0 = off) is overdue or would expire during the next sleep.
inline bool dueBeforeNextWake(uint32_t timer, uint32_t now) {
  return timer != 0 && (int32_t)(timer - now) <= (int32_t)MAX_SLEEP_MILLIS;
}

}
