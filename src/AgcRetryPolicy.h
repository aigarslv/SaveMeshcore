#pragma once

namespace agc_retry {

inline bool completed(bool) {
  return true;
}

inline bool pendingAfter(bool) {
  return false;
}

inline int nextDelay(bool, int normal_interval) {
  return normal_interval;
}

inline int pendingDelay(bool, int normal_interval) {
  return normal_interval;
}

}
