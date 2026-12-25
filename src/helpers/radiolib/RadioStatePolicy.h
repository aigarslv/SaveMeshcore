#pragma once

#include <stdint.h>

namespace radio_state {

constexpr uint8_t IDLE = 0;
constexpr uint8_t RX = 1;
constexpr uint8_t TX_WAIT = 3;
constexpr uint8_t TX_DONE = 4;
constexpr uint8_t INT_READY = 16;

inline bool canReconfigure(uint8_t state, bool receiving_packet) {
  return !receiving_packet && (state == IDLE || state == RX);
}

}
