#pragma once

namespace agc_quiet {

inline bool shouldDefer(bool hearing, bool forced, bool retry_pending) {
  return hearing && !forced && !retry_pending;
}

}
