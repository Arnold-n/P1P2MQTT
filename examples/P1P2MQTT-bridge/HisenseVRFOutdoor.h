#pragma once
#include "HisenseVRFClimate.h"

namespace HisenseVRF {
struct Outdoor {
  uint32_t seen = 0;
  bool known = false;
  uint8_t runState = 0, cycleState = 0, protectionLevel = 0, protectionCode = 0;
  uint16_t actualHz = 0, demandHz = 0;
  int16_t ambientC = 0;

  bool fresh(uint32_t now) const { return known && uint32_t(now - seen) < TTL; }

  bool receive(const uint8_t* frame, size_t size, uint32_t now) {
    // Outdoor unit 01:00, HiChecker diagnostic format 06, block C0.
    if (size != 48 || frame[0] != 0xf3 || frame[1] != 1 || frame[2] != size ||
        frame[3] != 1 || frame[4] != 0 || frame[5] != 0 || frame[6] != 0xff ||
        frame[7] != 0xc0 || frame[8] != 6) return false;
    uint8_t checksum = 0;
    for (size_t i = 1; i < size; ++i) checksum ^= frame[i];
    if (checksum) return false;

    runState = frame[9] & 0x0f;
    cycleState = (frame[9] >> 4) & 7;
    protectionLevel = frame[10] & 0x0f;
    protectionCode = frame[10] >> 4;
    actualHz = uint16_t(frame[17]) << 8 | frame[18];
    demandHz = uint16_t(frame[19]) << 8 | frame[20];
    ambientC = frame[22] < 128 ? frame[22] : int16_t(frame[22]) - 256;
    seen = now;
    known = true;
    return true;
  }
};
}
