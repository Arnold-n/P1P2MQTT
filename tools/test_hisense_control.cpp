#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

using __FlashStringHelper = char;
#define F(s) s
struct { void println(const __FlashStringHelper*) {} } Serial;
struct FakeBus {
  bool ready = true;
  std::vector<uint8_t> written;
  bool writeready() const { return ready; }
  void cancelScheduledWrite() { written.clear(); }
  void setEcho(uint8_t) {}
  void setDelayTimeout(uint16_t) {}
  void writepacket(uint8_t* bytes, uint8_t size, uint16_t, uint8_t, uint8_t) {
    written.assign(bytes, bytes + size);
  }
} P1P2MQTT;
#include "../examples/P1P2Monitor/HisenseVRFControl.h"

static void frame(std::vector<uint8_t> b, uint32_t now) {
  if (b.size() > 2) {
    b[2] = b.size() + 1;
    uint8_t xorByte = 0;
    for (size_t i = 1; i < b.size(); ++i) xorByte ^= b[i];
    b.push_back(xorByte);
  }
  HisenseVRFControl::receive(b.data(), b.size(), false, now);
}
static void echo(uint32_t now) { frame(P1P2MQTT.written, now); }
static void bf(uint8_t setpoint, uint32_t now, uint8_t status = 0) {
  std::vector<uint8_t> b(25);
  b[0] = 0x49; b[3] = 1; b[4] = 3; b[5] = 1; b[7] = 0xbf;
  b[8] = status; b[9] = 0xe1; b[10] = 4; b[12] = setpoint; b[13] = 0x40;
  frame(b, now);
}
static void exchange(uint8_t setpoint, uint32_t now) {
  echo(now + 1);
  frame({0x49, 6}, now + 2);
  frame({0x49, 0, 0, 1, 3, 1, 0, 0xbc, 0, 0xf8}, now + 3);
  frame({0x29, 6}, now + 4);
  frame({0x49, 0, 0, 1, 3, 1, 0, 0xbc, 4, setpoint}, now + 5);
  frame({0x29, 6}, now + 6);
  HisenseVRFControl::tick(now + 190);
  assert(HisenseVRFControl::phase == HisenseVRFControl::SecondEcho);
  echo(now + 191);
  frame({0x49, 6}, now + 192);
  frame({0x49, 0, 0, 1, 3, 1, 0, 0xbc, 0, 0}, now + 193);
  frame({0x29, 6}, now + 194);
  assert(HisenseVRFControl::phase == HisenseVRFControl::RecoverWait);
}
int main() {
  bf(19, 1000);
  P1P2MQTT.ready = false;
  HisenseVRFControl::command(" 03 T 20", 1010);
  assert(HisenseVRFControl::phase == HisenseVRFControl::StartWait);
  P1P2MQTT.ready = true;
  HisenseVRFControl::tick(1020);
  assert(HisenseVRFControl::phase == HisenseVRFControl::FirstEcho);
  exchange(20, 1020);
  // A second HA command may arrive before the status read completes.
  HisenseVRFControl::command(" 03 T 21", 1220);
  assert(HisenseVRFControl::pendingCommand[0]);
  HisenseVRFControl::tick(1320);
  assert(HisenseVRFControl::phase == HisenseVRFControl::RecoverEcho);
  echo(1321);
  frame({0x49, 6}, 1322);
  bf(20, 1323, 0xf8);
  assert(HisenseVRFControl::phase == HisenseVRFControl::Idle);
  // An unsettled report must not release the command.
  assert(HisenseVRFControl::pendingCommand[0]);
  bf(20, 1440);
  assert(HisenseVRFControl::phase == HisenseVRFControl::FirstEcho);
  exchange(21, 1440);
  assert(HisenseVRFControl::rooms[1].seen == 0);
  std::puts("Hisense control consecutive writes: OK");
}
