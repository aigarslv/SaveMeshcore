#pragma once

#include <stdint.h>

namespace radio_state {

constexpr uint8_t IDLE = 0;
constexpr uint8_t RX = 1;
constexpr uint8_t MAINTENANCE = 2;
constexpr uint8_t TX_WAIT = 3;
constexpr uint8_t TX_DONE = 4;
constexpr uint8_t INT_READY = 16;

inline bool canBeginMaintenance(uint8_t state) {
  return state == IDLE || state == RX;
}

inline bool isMaintenance(uint8_t state) {
  return (state & (uint8_t)~INT_READY) == MAINTENANCE;
}

inline uint8_t cancelMaintenance(uint8_t maintenance_state, uint8_t previous_state) {
  return previous_state | (maintenance_state & INT_READY);
}

inline uint8_t finishMaintenance(uint8_t maintenance_state) {
  return IDLE | (maintenance_state & INT_READY);
}

}
