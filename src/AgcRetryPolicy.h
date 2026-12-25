#pragma once

namespace agc_retry {

constexpr int RETRY_MILLIS = 5000;

inline bool completed(bool reset_result) {
  return reset_result;
}

inline bool pendingAfter(bool success) {
  return !success;
}

inline int nextDelay(bool success, int normal_interval) {
  return success ? normal_interval : RETRY_MILLIS;
}

inline int pendingDelay(bool pending, int normal_interval) {
  return pending ? RETRY_MILLIS : normal_interval;
}

}
