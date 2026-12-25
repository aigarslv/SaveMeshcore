#pragma once

#include <stddef.h>
#include <stdint.h>

#include <Packet.h>

namespace savemesh {

// Reads {reply-path-len}{reply-path} from a request. Returns false if the length is not valid.
// 'path' must hold MAX_PATH_SIZE bytes.
inline bool readReplyPath(uint8_t* path, uint8_t& path_len, const uint8_t* data, size_t len) {
  if (len < 1 || !mesh::Packet::isValidPathLen(data[0])) return false;

  size_t path_bytes = (data[0] & 63) * ((data[0] >> 6) + 1);
  if (path_bytes > len - 1) return false;

  path_len = data[0];
  mesh::Packet::writePath(path, &data[1], path_len);
  return true;
}

}
