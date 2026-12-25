#pragma once

namespace radio_recovery {

inline bool stoppedReceiverConfirmed(bool first_read_stopped, bool second_read_stopped) {
  return first_read_stopped && second_read_stopped;
}

}
