#pragma once

// The small part of RadioLib that the SX126x wrappers need in native tests.
// Registers live in memory and single accesses can be made to fail.

#include <cstdint>
#include <map>

#define RADIOLIB_NC (0xFFFFFFFF)
#define RADIOLIB_ERR_NONE (0)
#define RADIOLIB_ERR_SPI_CMD_TIMEOUT (-705)
#define RADIOLIB_ERR_SPI_CMD_INVALID (-706)
#define RADIOLIB_ERR_SPI_CMD_FAILED (-707)
#define RADIOLIB_IRQ_PREAMBLE_DETECTED (3)
#define RADIOLIB_IRQ_RX_DEFAULT_FLAGS (0)
#define RADIOLIB_IRQ_RX_DEFAULT_MASK (0)
#define RADIOLIB_SX126X_RX_TIMEOUT_INF (0xFFFFFF)
#define RADIOLIB_SX126X_SYNC_WORD_PRIVATE (0x12)
#define RADIOLIB_SX126X_REG_RX_GAIN (0x08AC)
#define RADIOLIB_SX126X_RX_GAIN_BOOSTED (0x96)
#define RADIOLIB_SX126X_IRQ_PREAMBLE_DETECTED (0x04)
#define RADIOLIB_SX126X_IRQ_SYNC_WORD_VALID (0x08)
#define RADIOLIB_SX126X_IRQ_HEADER_VALID (0x10)
#define RADIOLIB_SX126X_IRQ_HEADER_ERR (0x20)

class Module { };
class SPIClass { };

class SX126x {
public:
  std::map<uint16_t, uint8_t> registers;
  int16_t read_result = RADIOLIB_ERR_NONE;
  int16_t write_result = RADIOLIB_ERR_NONE;
  int register_writes = 0;

  explicit SX126x(Module* = nullptr) { }

  int16_t readRegister(uint16_t address, uint8_t* data, uint8_t) {
    if (read_result == RADIOLIB_ERR_NONE) *data = registers[address];
    return read_result;
  }
  int16_t writeRegister(uint16_t address, uint8_t* data, uint8_t) {
    register_writes++;
    if (write_result == RADIOLIB_ERR_NONE) registers[address] = *data;
    return write_result;
  }

  int16_t begin(float, float, uint8_t, uint8_t, uint8_t, int8_t, uint16_t, float, bool) { return RADIOLIB_ERR_NONE; }
  int16_t setCRC(uint8_t) { return RADIOLIB_ERR_NONE; }
  uint8_t getStatus() { return 0; }
  uint16_t getDeviceErrors() { return 0; }
  uint32_t getIrqFlags() { return 0; }
  int16_t clearIrqFlags(uint32_t) { return RADIOLIB_ERR_NONE; }
  virtual int16_t startReceive() { return RADIOLIB_ERR_NONE; }
  int16_t startReceive(uint32_t, uint32_t, uint32_t, uint8_t) { return RADIOLIB_ERR_NONE; }
  virtual ~SX126x() = default;
};

class SX1262 : public SX126x {
public:
  using SX126x::SX126x;
};
