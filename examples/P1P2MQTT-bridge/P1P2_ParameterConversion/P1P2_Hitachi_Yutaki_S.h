/* P1P2_Hitachi_Yutaki_S.h
 *
 * Licensed under CC BY-NC-ND 4.0 with exceptions (see LICENSE.md)
 *
 * Pre-processing of the H-link packets of a Hitachi Yutaki S (split air-to-water, tested with outdoor unit RAS-4WHNPE)
 * Protocol description and validation: doc/LogicalFormat/Hitachi-protocol-Yutaki-S.md
 *
 * 0x19 packets are register lists, there are no fixed payload positions:
 *   19 00 LL 01 01 01 00 (reg val)+ XOR        only the registers that changed
 *   19 00 1C 01 01 01 00 FF v00 v01 .. XOR     full dump, registers from 0x00 onwards
 * These are collected in yutakiVal[] and handled as virtual packet 19 00 F0, in which each register has a fixed payloadIndex.
 * Three status flags and "compressor running" are derived from the 49-30 and 23-1C packets and added to the same virtual packet.
 *
 * No Arduino dependencies, so this file can also be compiled on a PC to replay recorded packets.
 */

#ifndef P1P2_Hitachi_Yutaki_S
#define P1P2_Hitachi_Yutaki_S

#include <stdint.h>

#define YUTAKI_VTYPE     0xF0 // virtual packet type 19 00 F0, not seen on the bus
#define YUTAKI_REGS      0x13 // registers 0x00..0x12
#define YUTAKI_TGAS      0x05
#define YUTAKI_TLIQ      0x07
#define YUTAKI_DEFROST   0x20 // derived 0/1 values
#define YUTAKI_WATERPUMP 0x21
#define YUTAKI_THERMO    0x22
#define YUTAKI_COMPR     0x23
#define YUTAKI_VSIZE     0x24 // must not exceed nr_bytes[0x23]

static uint8_t yutakiVal[YUTAKI_VSIZE];
static uint8_t yutakiSeen[YUTAKI_VSIZE];

static void yutakiSet(uint8_t i, uint8_t v) { yutakiVal[i] = v; yutakiSeen[i] = 1; }

// rb: packet for which the XOR has been verified, n: length without XOR byte
// updates yutakiVal, returns true if yutakiVal should be published
static bool yutakiUpdate(const uint8_t* rb, int n) {
  if ((n < 4) || (rb[1] != 0x00) || (rb[2] != n + 1)) return false; // 3rd byte is the packet length including XOR byte
  switch (rb[0]) {
    case 0x19 :
      if ((n < 9) || (rb[6] != 0x00)) return false; // 19 00 09 is a poll/ack without registers
      if (rb[7] == 0xFF) {
        for (int i = 8; (i < n) && (i - 8 < YUTAKI_REGS); i++) yutakiSet(i - 8, rb[i]);
        return true;
      }
      if ((n - 7) & 1) return false; // not a list of pairs
      for (int i = 7; i < n; i += 2) if (rb[i] >= YUTAKI_REGS) return false;
      for (int i = 7; i < n; i += 2) yutakiSet(rb[i], rb[i + 1]);
      return true;
    case 0x23 :
      if (rb[2] != 0x1C) return false;
      yutakiSet(YUTAKI_COMPR, rb[3 + 14] ? 1 : 0); // inverter frequency > 0
      return true;
    case 0x49 :
      if (rb[2] != 0x30) return false;
      yutakiSet(YUTAKI_DEFROST,   (rb[3 + 5] >> 6) & 1);
      yutakiSet(YUTAKI_WATERPUMP, rb[3 + 6] ? 1 : 0);
      yutakiSet(YUTAKI_THERMO,    (rb[3 + 22] >> 1) & 1);
      return true;
    default : return false;
  }
}

#endif /* P1P2_Hitachi_Yutaki_S */
