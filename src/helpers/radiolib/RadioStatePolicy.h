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

inline bool isIrqAsserted(int16_t irq_result) {
  return irq_result == 1;
}

inline bool shouldCancelMaintenance(uint8_t maintenance_state, bool receiving_packet,
                                    bool rx_done) {
  return receiving_packet || rx_done || (maintenance_state & INT_READY) != 0;
}

inline uint8_t preserveRxDone(uint8_t state, bool rx_done) {
  return state | (rx_done ? INT_READY : 0);
}

inline uint8_t cancelMaintenance(uint8_t maintenance_state, uint8_t previous_state) {
  return previous_state | (maintenance_state & INT_READY);
}

inline uint8_t finishMaintenancePreservingRx(uint8_t maintenance_state) {
  return IDLE | (maintenance_state & INT_READY);
}

inline uint8_t finishMaintenanceDiscardingRx(uint8_t) {
  return IDLE;
}

inline bool shouldResumeReceive(uint8_t finished_state) {
  return finished_state == IDLE;
}

inline uint8_t receiveStarted(uint8_t state) {
  return (state & INT_READY) != 0 ? state : RX;
}

}
