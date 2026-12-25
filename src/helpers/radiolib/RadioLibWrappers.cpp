
#define RADIOLIB_STATIC_ONLY 1
#include "RadioLibWrappers.h"
#include "RadioStatePolicy.h"
#include "ReceiverRecoveryPolicy.h"

#define NUM_NOISE_FLOOR_SAMPLES  64
#define SAMPLING_THRESHOLD  14
#define RX_CHECK_INTERVAL_MILLIS  1000
#if defined(ESP32)
  #define ESP32_RX_CONFIRM_DELAY_MILLIS  10
#endif

static volatile uint8_t state = radio_state::IDLE;

// this function is called when a complete packet
// is transmitted by the module
static
#if defined(ESP8266) || defined(ESP32)
  ICACHE_RAM_ATTR
#endif
void setFlag(void) {
  // we sent a packet, set the flag
  state |= radio_state::INT_READY;
}

void RadioLibWrapper::begin() {
  _radio->setPacketReceivedAction(setFlag);  // this is also SentComplete interrupt
  _preamble_sf = getSpreadingFactor();
  _radio->setPreambleLength(preambleLengthForSF(_preamble_sf)); // longer preamble for lower SF improves reliability
  state = radio_state::IDLE;

  if (_board->getStartupReason() == BD_STARTUP_RX_PACKET) {  // received a LoRa packet (while in deep sleep)
    setFlag(); // LoRa packet is already received
  }

  _noise_floor = 0;
  _threshold = 0;
  _cad_enabled = false;
  _last_rx_check = millis();
  _rx_stopped_seen = false;

  // start average out some samples
  _num_floor_samples = 0;
  _floor_sample_sum = 0;
}

uint32_t RadioLibWrapper::getRngSeed() {
  return _radio->random(0x7FFFFFFF);
}

void RadioLibWrapper::setTxPower(int8_t dbm) {
#if defined(USE_LR2021)
  idle();
#endif
  _radio->setOutputPower(dbm);
}

void RadioLibWrapper::idle() {
  _radio->standby();

  // Runtime maintenance owns the state until endMaintenancePreservingRx(). An RX_DONE raised
  // during standby must remain visible to recvRaw() after maintenance completes.
  noInterrupts();
  if (!radio_state::isMaintenance(state)) state = radio_state::IDLE;
  interrupts();
}

void RadioLibWrapper::triggerNoiseFloorCalibrate(int threshold) {
  _threshold = threshold;
  if (_num_floor_samples >= NUM_NOISE_FLOOR_SAMPLES) {  // ignore trigger if currently sampling
    _num_floor_samples = 0;
    _floor_sample_sum = 0;
  }
}

bool RadioLibWrapper::doResetAGC() {
  return _radio->sleep() == RADIOLIB_ERR_NONE;  // warm sleep to reset analog frontend
}

bool RadioLibWrapper::resetAGC() {
  if (!tryBeginMaintenance()) return false;

  bool success = doResetAGC();
  // A reset invalidates a completed receive buffer even when the reset reports failure.
  endMaintenanceDiscardingRx();
  if (!success) return false;

  // Reset noise floor sampling so it reconverges from scratch.
  // Without this, a stuck _noise_floor of -120 makes the sampling threshold
  // too low (-106) to accept normal samples (~-105), self-reinforcing the
  // stuck value even after the receiver has recovered.
  _noise_floor = 0;
  _num_floor_samples = 0;
  _floor_sample_sum = 0;
  return true;
}

// The DIO1 interrupt is edge-triggered. If its edge is missed, the pin stays high, no further edge
// comes and the node hears nothing until its next transmit. The same silence follows if the chip
// leaves Rx while 'state' still says Rx. Ask the chip itself, about once a second.
void RadioLibWrapper::checkReceiver() {
  if (state != radio_state::RX) {   // sending, restarting, or a packet is already waiting to be read
    _rx_stopped_seen = false;
    return;
  }
  uint32_t now = millis();
  if (now - _last_rx_check < RX_CHECK_INTERVAL_MILLIS) return;
  _last_rx_check = now;

  if (_radio->checkIrq(RADIOLIB_IRQ_RX_DONE) > 0) {
    MESH_DEBUG_PRINTLN("RadioLibWrapper: missed RX_DONE interrupt");
    setFlag();   // recvRaw() now reads the packet. Harmless if the interrupt fired in the meantime
    return;
  }

  bool stopped = isRxStopped();
#if defined(ESP32)
  // A sleeping repeater may not run the next periodic check for many seconds. Confirm the stopped
  // mode after a bounded delay in this wake instead, and re-check RX_DONE before touching Rx.
  _rx_stopped_seen = false;
  if (stopped) {
    delay(ESP32_RX_CONFIRM_DELAY_MILLIS);
    if (state != radio_state::RX) return;
    if (_radio->checkIrq(RADIOLIB_IRQ_RX_DONE) > 0) {
      MESH_DEBUG_PRINTLN("RadioLibWrapper: missed RX_DONE interrupt");
      setFlag();
      return;
    }
    bool second_stopped = isRxStopped();
    if (state != radio_state::RX) return;
    if (_radio->checkIrq(RADIOLIB_IRQ_RX_DONE) > 0) {
      MESH_DEBUG_PRINTLN("RadioLibWrapper: missed RX_DONE interrupt");
      setFlag();
      return;
    }
    stopped = radio_recovery::stoppedReceiverConfirmed(stopped, second_stopped);
  }
  if (stopped) {
    MESH_DEBUG_PRINTLN("RadioLibWrapper: radio left Rx, restarting it");
    idle();   // recvRaw() restarts Rx
  }
#else
  if (stopped && _rx_stopped_seen) {   // two checks in a row, so not a one-off bad read
    MESH_DEBUG_PRINTLN("RadioLibWrapper: radio left Rx, restarting it");
    idle();   // recvRaw() restarts Rx
    stopped = false;
  }
  _rx_stopped_seen = stopped;
#endif
}

void RadioLibWrapper::loop() {
  checkReceiver();

  if (state == radio_state::RX && _num_floor_samples < NUM_NOISE_FLOOR_SAMPLES) {
    if (!isReceivingPacket()) {
      int rssi = getCurrentRSSI();
      if (rssi < _noise_floor + SAMPLING_THRESHOLD) {  // only consider samples below current floor + sampling THRESHOLD
        _num_floor_samples++;
        _floor_sample_sum += rssi;
      }
    }
  } else if (_num_floor_samples >= NUM_NOISE_FLOOR_SAMPLES && _floor_sample_sum != 0) {
    _noise_floor = _floor_sample_sum / NUM_NOISE_FLOOR_SAMPLES;
    if (_noise_floor < -120) {
      _noise_floor = -120;    // clamp to lower bound of -120dBi
    }
    _floor_sample_sum = 0;

    #ifdef MESH_DEBUG_NOISE_FLOOR
    MESH_DEBUG_PRINTLN("RadioLibWrapper: noise_floor = %d", (int)_noise_floor);
    #endif
  }
}

void RadioLibWrapper::startRecv(bool preserve_interrupt) {
  // A delayed ISR can publish RX_DONE after maintenance was atomically finished.
  // Leave that packet for recvRaw() instead of issuing a new receive command.
  if (preserve_interrupt && (state & radio_state::INT_READY) != 0) return;

  #if defined(USE_LR2021)
  _radio->standby(); // without this LR2021 can throw -706 when calling startReceive after hardware CAD when side detectors are enabled
  #endif
  int err = _radio->startReceive();
  if (err == RADIOLIB_ERR_NONE) {
    if (preserve_interrupt) {
      // Preserve an RX_DONE delivered while startReceive() was using SPI.
      noInterrupts();
      state = radio_state::receiveStarted(state);
      interrupts();
    } else {
      state = radio_state::RX;
    }
  } else {
    MESH_DEBUG_PRINTLN("RadioLibWrapper: error: startReceive(%d)", err);
  }
}

bool RadioLibWrapper::tryBeginMaintenance() {
  uint8_t previous_state;

  // Reserve with interrupts off only for the state transition. All radio queries
  // stay outside this critical section because they may use SPI.
  noInterrupts();
  previous_state = state;
  bool reserved = radio_state::canBeginMaintenance(previous_state);
  if (reserved) state = radio_state::MAINTENANCE;
  interrupts();
  if (!reserved) return false;

  // DIO can already be asserted without its edge having reached setFlag(). Read
  // RX_DONE directly after reserving, then once more if the packet-state query
  // did not already prove that maintenance must be deferred.
  bool rx_done = radio_state::isIrqAsserted(_radio->checkIrq(RADIOLIB_IRQ_RX_DONE));
  bool receiving_packet = false;
  if (!rx_done) {
    receiving_packet = isReceivingPacket();
    rx_done = radio_state::isIrqAsserted(_radio->checkIrq(RADIOLIB_IRQ_RX_DONE));
  }

  // Preserve both hardware-latched RX_DONE and an ISR-delivered INT_READY, then
  // cancel the reservation so normal recvRaw() can consume a completed packet.
  noInterrupts();
  state = radio_state::preserveRxDone(state, rx_done);
  if (radio_state::shouldCancelMaintenance(state, receiving_packet, rx_done)) {
    state = radio_state::cancelMaintenance(state, previous_state);
    reserved = false;
  }
  interrupts();

  // A preamble can begin after the query and before standby because these radios
  // expose no preamble-start state event. RX_DONE after reservation is preserved.
  return reserved;
}

void RadioLibWrapper::endMaintenancePreservingRx() {
  bool resume_receive = false;

  noInterrupts();
  if (radio_state::isMaintenance(state)) {
    state = radio_state::finishMaintenancePreservingRx(state);
    resume_receive = radio_state::shouldResumeReceive(state);
  }
  interrupts();

  // A pending packet keeps DIO asserted and must be left for recvRaw(). Otherwise
  // resume synchronously so ESP32 cannot enter light sleep with the radio idle.
  if (resume_receive) startRecv(true);
}

void RadioLibWrapper::endMaintenanceDiscardingRx() {
  // Resetting the receiver makes both the hardware buffer and a software-delivered RX_DONE stale.
  // Clear hardware first, then drop INT_READY, and synchronously put the radio back in Rx.
  (void)_radio->clearIrq(1UL << RADIOLIB_IRQ_RX_DONE);

  bool resume_receive = false;
  noInterrupts();
  if (radio_state::isMaintenance(state)) {
    state = radio_state::finishMaintenanceDiscardingRx(state);
    resume_receive = true;
  }
  interrupts();

  if (resume_receive) startRecv();
}

bool RadioLibWrapper::isInRecvMode() const {
  return (state & ~radio_state::INT_READY) == radio_state::RX;
}

int RadioLibWrapper::recvRaw(uint8_t* bytes, int sz) {
  int len = 0;
  if (state & radio_state::INT_READY) {
    len = _radio->getPacketLength();
    if (len > 0) {
      if (len > sz) { len = sz; }
      int err = _radio->readData(bytes, len);
      if (err == RADIOLIB_ERR_NONE && !lastRxHadCRC()) {
        err = RADIOLIB_ERR_LORA_HEADER_DAMAGED;  // header says no CRC, so the payload was never checked
      }
      if (err != RADIOLIB_ERR_NONE) {
        MESH_DEBUG_PRINTLN("RadioLibWrapper: error: readData(%d)", err);
        len = 0;
        n_recv_errors++;
      } else {
      //  Serial.print("  readData() -> "); Serial.println(len);
        n_recv++;
      }
    }
    #if defined(USE_LR2021)
    state = radio_state::RX;     // LR2021 stays in Rx after readData, calling startReceive while still in Rx throws -706 errors
    #else
    state = radio_state::IDLE;   // need another startReceive()
    #endif
  }

  if (state != radio_state::RX) {
    int err = _radio->startReceive();
    if (err == RADIOLIB_ERR_NONE) {
      state = radio_state::RX;
    } else {
      MESH_DEBUG_PRINTLN("RadioLibWrapper: error: startReceive(%d)", err);
    }
  }
  return len;
}

uint32_t RadioLibWrapper::getEstAirtimeFor(int len_bytes) {
  return _radio->getTimeOnAir(len_bytes) / 1000;
}

bool RadioLibWrapper::startSendRaw(const uint8_t* bytes, int len) {
  _board->onBeforeTransmit();
  int err = _radio->startTransmit((uint8_t *) bytes, len);
  if (err == RADIOLIB_ERR_NONE) {
    state = radio_state::TX_WAIT;
    return true;
  }
  MESH_DEBUG_PRINTLN("RadioLibWrapper: error: startTransmit(%d)", err);
  idle();   // trigger another startRecv()
  _board->onAfterTransmit();
  return false;
}

bool RadioLibWrapper::isSendComplete() {
  if (state & radio_state::INT_READY) {
    state = radio_state::IDLE;
    n_sent++;
    return true;
  }
  return false;
}

void RadioLibWrapper::onSendFinished() {
  _radio->finishTransmit();
  _board->onAfterTransmit();
  state = radio_state::IDLE;
}

int16_t RadioLibWrapper::performChannelScan() {
  return _radio->scanChannel();
}

bool RadioLibWrapper::isChannelActive() {
  // int.thresh: RSSI-based interference detection (relative to noise floor)
  if (_threshold != 0 && getCurrentRSSI() > _noise_floor + _threshold) return true;

  // cad: hardware channel activity detection
  if (_cad_enabled) {
    int16_t result = performChannelScan();
    // scanChannel() triggers DIO interrupt (CAD done) which sets radio_state::INT_READY
    // via setFlag() ISR. Clear it before restarting RX so recvRaw() doesn't
    // try to read a non-existent packet and count a spurious recv error.
    state = radio_state::IDLE;
    startRecv();
    if (result != RADIOLIB_CHANNEL_FREE) return true;
  }

  return false;
}

float RadioLibWrapper::getLastRSSI() const {
  return _radio->getRSSI();
}
float RadioLibWrapper::getLastSNR() const {
  return _radio->getSNR();
}

// Approximate SNR threshold per SF for successful reception (based on Semtech datasheets)
static float snr_threshold[] = {
    -7.5,  // SF7 needs at least -7.5 dB SNR
    -10,   // SF8 needs at least -10 dB SNR
    -12.5, // SF9 needs at least -12.5 dB SNR
    -15,  // SF10 needs at least -15 dB SNR
    -17.5,// SF11 needs at least -17.5 dB SNR
    -20   // SF12 needs at least -20 dB SNR
};

float RadioLibWrapper::packetScoreInt(float snr, int sf, int packet_len) {
  if (sf < 7) return 0.0f;

  if (snr < snr_threshold[sf - 7]) return 0.0f;    // Below threshold, no chance of success

  auto success_rate_based_on_snr = (snr - snr_threshold[sf - 7]) / 10.0;
  auto collision_penalty = 1 - (packet_len / 256.0);   // Assuming max packet of 256 bytes

  return max(0.0, min(1.0, success_rate_based_on_snr * collision_penalty));
}

PacketMillis RadioLibWrapper::calcMaxPacketMillis(uint8_t sf, float bw, uint8_t cr, uint8_t preambleSymbols) {
  // based on RadioLib's calculateTimeOnAir()
  uint32_t tsym_us = ((uint32_t)10000 << sf) / (bw * 10);
  uint32_t sfCoeff1_x4 = (sf == 5 || sf == 6) ? 25 : 17; // 6.25 : 4.25, semtech magic numbers to account for sync word + sfd

  // preamble + syncword + sfd + header
  uint32_t preamble_us = (((preambleSymbols + 8) * 4 + sfCoeff1_x4) * tsym_us) / 4;

  // airtime for max packet at current radio settings
  uint32_t total_us   = _radio->getTimeOnAir(MAX_TRANS_UNIT);
  // airtime for payload only (no preamble, header or SOF)
  uint32_t payload_us = total_us > preamble_us ? total_us - preamble_us : 4000 - preamble_us; // fallback to 4 secs at worst case
  // rescale payload_us for max possible CR
  if (cr >= 5 && cr < 8) { payload_us = (payload_us * 8) / cr; }

  return PacketMillis {(preamble_us + 999) / 1000, (payload_us + 999) / 1000};
}
