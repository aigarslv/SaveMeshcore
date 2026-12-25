#pragma once

#include <stdint.h>

class DateTime {
public:
  explicit DateTime(uint32_t) {}

  uint8_t hour() const { return 0; }
  uint8_t minute() const { return 0; }
  uint8_t second() const { return 0; }
  uint8_t day() const { return 1; }
  uint8_t month() const { return 1; }
  uint16_t year() const { return 1970; }
};
