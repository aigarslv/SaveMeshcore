#pragma once

namespace agc_quiet {

inline bool shouldDefer(bool hearing, bool forced, bool retry_pending) {
  (void)hearing;
  (void)forced;
  (void)retry_pending;
  return false;
}

}
