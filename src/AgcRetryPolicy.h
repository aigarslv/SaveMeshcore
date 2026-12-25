#pragma once

namespace agc_retry {

constexpr int RETRY_MILLIS = 5000;

inline bool completed(bool reset_result) {
  return reset_result;
}

inline bool pendingAfter(bool pending, bool attempted, bool success) {
  return attempted ? !success : pending;
}

inline int nextDelay(bool pending, int normal_interval) {
  return pending ? RETRY_MILLIS : normal_interval;
}

inline int pendingDelay(bool pending, int normal_interval) {
  return pending ? RETRY_MILLIS : normal_interval;
}

}
