#pragma once

#include <stdint.h>

namespace agc_retry {

constexpr int RETRY_MILLIS = 5000;
constexpr uint8_t MAX_FAST_RETRIES = 3;

inline int nextDelay(bool pending, int normal_interval) {
  return pending ? RETRY_MILLIS : normal_interval;
}

inline int pendingDelay(bool pending, int normal_interval) {
  return pending ? RETRY_MILLIS : normal_interval;
}

// The initial failure starts the sequence. Three further failures may each
// consume a fast retry; the third retry failure exhausts the sequence.
inline bool noteFailure(uint8_t& failure_count) {
  failure_count++;
  if (failure_count <= MAX_FAST_RETRIES) return true;
  failure_count = 0;
  return false;
}

inline void clear(uint8_t& failure_count, bool& pending) {
  failure_count = 0;
  pending = false;
}

}
