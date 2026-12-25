#pragma once

#include <stddef.h>
#include <stdint.h>

#include <helpers/sensors/LPPDataHelpers.h>

namespace savemesh {

// Checks a telemetry subscription's list of {channel}{type}{min-delta} entries, before it is stored.
// Every entry must have its whole value inside the list.
inline bool isCompleteDeltaList(const uint8_t* list, size_t len) {
  size_t i = 0;
  while (i + 2 < len) {
    i += 2 + LPPData::getDataSize(list[i + 1]);
  }
  return i > 0 && i <= len;
}

}
