#pragma once

namespace agc_retry {

constexpr int RETRY_MILLIS = 5000;

inline int nextDelay(bool pending, int normal_interval) {
  return pending ? RETRY_MILLIS : normal_interval;
}

inline int pendingDelay(bool pending, int normal_interval) {
  return pending ? RETRY_MILLIS : normal_interval;
}

}
