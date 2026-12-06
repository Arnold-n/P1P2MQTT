#pragma once

namespace HisenseVRFControl {
struct Room {
  uint32_t seen;
  uint8_t mode, fan, temperature, on;
};
enum Phase : uint8_t { Idle, StartWait, FirstEcho, FirstAck, FirstStatus, BetweenStages,
                       SecondEcho, SecondAck, SecondStatus, ReplyAck,
                       RecoverWait, RecoverEcho, RecoverAck, RecoverReport };
static Room rooms[6], target;
static Phase phase, afterReplyAck;
static uint8_t address, request[14];
static char pendingCommand[9];
static uint32_t since, lastPoll, echoScheduledAt, pendingSince;
static uint8_t echoLength;
static bool occupied, temperatureOnly, temperatureReported, powerOnly, powerReported, interstageError;

static uint32_t elapsedSince(uint32_t now, uint32_t earlier) {
  return (now - earlier) & 0x7fffffffUL;
}

static void finish(const __FlashStringHelper* message, bool completed = false) {
  if (phase != Idle) {
    Room& room = rooms[address - 2];
    if (completed && temperatureOnly && temperatureReported) room.temperature = target.temperature;
    else if (completed && powerOnly && powerReported) room.on = target.on;
    else room.seen = 0;
  }
  phase = Idle;
  Serial.println(message);
}

static void stop(const __FlashStringHelper* message) {
  P1P2MQTT.cancelScheduledWrite();
  pendingCommand[0] = '\0';
  finish(message);
}

static bool closingStage() {
  return phase == SecondStatus || (phase == ReplyAck && afterReplyAck == Idle);
}

static void readRoomState(uint32_t now, const __FlashStringHelper* reason) {
  P1P2MQTT.cancelScheduledWrite();
  rooms[address - 2].seen = 0;
  since = lastPoll = now;
  phase = RecoverWait;
  Serial.println(reason);
}

static void queueCommand(const char* input, uint32_t now) {
  memcpy(pendingCommand, input, sizeof(pendingCommand));
  pendingSince = now;
}

static void recover(uint32_t now) {
  readRoomState(now, F("* Hisense VRF closing response lost; scheduling status read"));
}

static bool modeValid(uint8_t mode) {
  return mode == 8 || mode == 0x10 || mode == 0x20 || mode == 0x40;
}

static bool fanValid(uint8_t fan) { return fan == 2 || fan == 4 || fan == 8; }
static bool temperatureValid(uint8_t temperature) { return temperature >= 17 && temperature <= 23; }
static bool powerStateValid(uint8_t state) {
  return state == 0xe0 || state == 0xe1 || state == 0xe3 || state == 0xe4 || state == 0xe5;
}
static bool confirmedChange() { return temperatureOnly ? temperatureReported : powerOnly && powerReported; }

static void schedulePacket(uint8_t* bytes, uint8_t length, uint32_t now) {
  memcpy(request, bytes, length);
  echoLength = length;
  echoScheduledAt = now;
  P1P2MQTT.setEcho(1);
  P1P2MQTT.setDelayTimeout(0);
  P1P2MQTT.writepacket(bytes, length, 50, 0, 0);
  since = now;
}

static bool sendStage(bool first, uint32_t now) {
  if (!P1P2MQTT.writeready()) return false;
  uint8_t bytes[] = {0x29, 0, 15, 0xf7, 0xa0, 1, address, 0xb3,
    uint8_t(target.mode | target.on | (first ? 0x82 : 0)),
    uint8_t(target.fan | (first ? 0x10 : 0)), uint8_t(first ? 0x0c : 0),
    target.temperature, 0, 0};
  schedulePacket(bytes, sizeof(bytes), now);
  phase = first ? FirstEcho : SecondEcho;
  return true;
}

// Exact UART form " 03 T 19", " 03 M 64" or " 03 F 02".
static void command(const char* input, uint32_t now) {
  if (strlen(input) != 8 || input[0] != ' ' || input[1] != '0' ||
      input[2] < '2' || input[2] > '7' || input[3] != ' ' || input[5] != ' ' ||
      input[6] < '0' || input[6] > '9' || input[7] < '0' || input[7] > '9') return;
  const uint8_t roomAddress = input[2] - '0';
  const uint8_t value = (input[6] - '0') * 10 + (input[7] - '0');
  const Room& room = rooms[roomAddress - 2];
  if (!occupied && (phase == RecoverWait || phase == RecoverEcho ||
                    phase == RecoverAck || phase == RecoverReport) &&
      roomAddress == address) {
    queueCommand(input, now);
    Serial.println(F("* Hisense VRF queued until room state is verified"));
    return;
  }
  if (occupied || phase != Idle) {
    if (occupied) Serial.println(F("* Hisense VRF refused: occupied address"));
    else Serial.println(F("* Hisense VRF refused: transaction in progress"));
    return;
  }
  pendingCommand[0] = '\0';
  target = room;
  switch (input[4]) {
    case 'T': if (!temperatureValid(value)) return; target.temperature = value; break;
    case 'F': if (!fanValid(value)) return; target.fan = value; break;
    case 'P': if (value > 1) return; target.on = value; break;
    case 'M':
      if (value && !modeValid(value)) return;
      target.on = value != 0;
      if (value) target.mode = value;
      break;
    default: return;
  }
  if (!room.seen || elapsedSince(now, room.seen) > 120000) {
    address = roomAddress;
    queueCommand(input, now);
    readRoomState(now, F("* Hisense VRF requesting fresh room state before write"));
    return;
  }
  if (target.mode == room.mode && target.on == room.on && target.fan == room.fan &&
      target.temperature == room.temperature) return;
  address = roomAddress;
  temperatureOnly = input[4] == 'T';
  temperatureReported = false;
  powerOnly = target.mode == room.mode && target.on != room.on;
  powerReported = false;
  interstageError = false;
  if (!sendStage(true, now)) {
    phase = StartWait;
    since = now;
    Serial.println(F("* Hisense VRF waiting for transmitter"));
  }
}

static void tick(uint32_t now) {
  if (phase == Idle) {
    if (pendingCommand[0] && elapsedSince(now, pendingSince) > 10000) {
      pendingCommand[0] = '\0';
      Serial.println(F("* Hisense VRF pending command expired"));
    }
    return;
  }
  const uint32_t elapsed = elapsedSince(now, since);
  const uint32_t timeout = phase == ReplyAck || phase == RecoverAck ? 25 :
    (phase == StartWait || phase == FirstEcho || phase == SecondEcho ? 2700 :
     (phase == RecoverReport ? 100 : (phase == BetweenStages && interstageError ? 1200 : 650)));
  if (elapsed > timeout) {
    if (closingStage()) recover(now);
    else stop(F("* Hisense VRF stopped: timeout"));
  } else if (phase == StartWait && P1P2MQTT.writeready()) {
    sendStage(true, now);
  } else if (phase == BetweenStages && elapsed >= 180 && elapsedSince(now, lastPoll) >= 50 &&
             (!interstageError || confirmedChange())) {
    sendStage(false, now);
  } else if (phase == RecoverWait && elapsed >= 100 && elapsedSince(now, lastPoll) >= 50 &&
             P1P2MQTT.writeready()) {
    uint8_t poll[] = {0x29, 0, 9, 0xf7, 0xa0, 1, address, 0xb0};
    schedulePacket(poll, sizeof(poll), now);
    phase = RecoverEcho;
  }
}

// On the installed shared bus an ACK follows BC even when the bridge stays silent.
static void waitForReplyAck(Phase next, uint32_t now) {
  afterReplyAck = next;
  phase = ReplyAck;
  since = now;
}

static void receive(const uint8_t* b, uint16_t size, bool error, uint32_t now) {
  if (error) {
    // Opening status and its ACK survived. Require a valid matching report
    // before closing a temperature change if a frame was lost in between.
    if (phase == BetweenStages && (temperatureOnly || powerOnly)) {
      lastPoll = now;
      if (!interstageError) Serial.println(F("* Hisense VRF deferred stage two: bus error"));
      interstageError = true;
    } else if (closingStage()) recover(now);
    else if (phase == RecoverWait) lastPoll = now;
    else if (phase != Idle) stop(F("* Hisense VRF stopped: bus error"));
    return;
  }
  if (size == 2 && b[0] == 0x29 && b[1] == 6 && phase == ReplyAck && elapsedSince(now, since) <= 25) {
    if (afterReplyAck == Idle) {
      finish(F("* Hisense VRF exchange complete"), true);
      readRoomState(now, F("* Hisense VRF verifying room state after write"));
    }
    else { phase = afterReplyAck; since = now; }
    return;
  }
  if (size == 2 && b[0] == 0x49 && b[1] == 6 && elapsedSince(now, since) <= 25) {
    if (phase == FirstAck) phase = FirstStatus;
    if (phase == SecondAck) phase = SecondStatus;
    if (phase == RecoverAck) { phase = RecoverReport; since = now; }
    return;
  }
  if (size < 9 || size != b[2]) return;
  if (b[3] == 0xf7 && b[4] == 0xa0) {
    if (echoLength && size == uint16_t(echoLength + 1) && elapsedSince(now, echoScheduledAt) <= 2700 &&
        memcmp(b, request, echoLength) == 0) {
      echoLength = 0;
      if (phase == RecoverEcho || phase == FirstEcho || phase == SecondEcho) {
        phase = phase == RecoverEcho ? RecoverAck : (phase == FirstEcho ? FirstAck : SecondAck);
        since = now;
      }
    } else {
      occupied = true;
      stop(F("* Hisense VRF disabled: F7:A0 source conflict"));
    }
    return;
  }
  if (phase == BetweenStages && b[0] == 0x29 && size == 9 &&
      (b[7] == 0xb0 || b[7] == 0xb2 || b[7] == 0xf1)) {
    lastPoll = now;
    return;
  }
  // The central controller may poll the outdoor unit between our ACK and BC.
  if (size == 9 && b[0] == 0x3f && b[1] == 1 && b[3] == 0xca &&
      b[4] == 0x80 && b[5] == 1 && b[6] == 0 && b[7] == 0) {
    lastPoll = now;
    return;
  }
  if (phase == RecoverWait && (b[0] == 0x29 || b[0] == 0x3f)) {
    lastPoll = now;
    return;
  }
  if (phase != Idle && (b[0] == 0x29 ||
      (b[0] == 0x3f && phase != BetweenStages && phase != FirstEcho && phase != SecondEcho))) {
    stop(F("* Hisense VRF stopped: competing transaction"));
    return;
  }
  if (b[1] || b[3] != 1 || b[4] < 2 || b[4] > 7) return;
  if (!((b[5] == 1 && b[6] == 0) || (b[5] == 0xf7 && b[6] == 0xa0))) return;
  Room& room = rooms[b[4] - 2];
  if (b[0] == 0x49 && b[7] == 0xbf && size == 26) {
    const uint8_t mode = b[13] & 0x7f;
    const uint8_t state = b[9];
    const bool valid = b[8] == 0 && modeValid(mode) && fanValid(b[10]) && temperatureValid(b[12]) &&
      powerStateValid(state);
    room = {valid ? now : 0, mode, b[10], b[12], uint8_t(state & 1)};
    if (phase == RecoverReport && b[4] == address && elapsedSince(now, since) <= 100) {
      phase = Idle;
      Serial.println(valid ? F("* Hisense VRF recovered room state") :
                            F("* Hisense VRF room still unsettled; waiting for periodic BF"));
      if (pendingCommand[0]) {
        if (valid && elapsedSince(now, pendingSince) <= 10000) {
          char next[sizeof(pendingCommand)];
          memcpy(next, pendingCommand, sizeof(next));
          pendingCommand[0] = '\0';
          command(next, now);
        }
      }
    } else if (phase == Idle && valid && pendingCommand[0] && b[4] == address) {
      char next[sizeof(pendingCommand)];
      memcpy(next, pendingCommand, sizeof(next));
      pendingCommand[0] = '\0';
      if (elapsedSince(now, pendingSince) <= 10000) command(next, now);
    }
    return;
  }
  if (b[0] == 0x19 && b[7] == 1 && (size == 10 || size == 12 || size == 14) &&
      (b[8] == 0x40 || b[8] == 0x41)) {
    const uint8_t on = b[8] & 1;
    if (phase == Idle || b[4] != address) room.on = on;
    else if (on == target.on) powerReported = true;
    else { stop(F("* Hisense VRF stopped: power changed locally")); return; }
  }
  if (phase != Idle && b[4] == address && b[0] == 0x19 && b[7] == 3 &&
      size == 10 && b[8] != target.temperature) {
    stop(F("* Hisense VRF stopped: setpoint changed locally"));
    return;
  }
  if (b[0] == 0x19 && ((b[7] == 3 && size == 10) || (b[7] == 0xff && size == 28))) {
    const uint8_t temperature = b[b[7] == 3 ? 8 : 11];
    if (!temperatureValid(temperature)) room.seen = 0;
    else if (phase == Idle || b[4] != address) room.temperature = temperature;
    else if (b[7] == 3 && temperature == target.temperature) temperatureReported = true;
  }
  if (b[0] != 0x49 || b[7] != 0xbc || size < 11 || size > 15 || !(size & 1)) return;
  if (phase == Idle || b[4] != address) {
    if (size == 11 && b[8] == 4 && temperatureValid(b[9])) room.temperature = b[9];
    else if (size == 11 && b[8] == 1 && powerStateValid(b[9])) room.on = b[9] & 1;
    else if (b[8] != 0 || size != 11) room.seen = 0;
    return;
  }
  if (phase == FirstStatus && elapsedSince(now, since) <= 70 && size == 11 && b[8] == 0 && b[9] == 0xf8) {
    waitForReplyAck(BetweenStages, now);
  } else if (phase == BetweenStages && elapsedSince(now, since) <= 500 && b[8] != 0) {
    if (size == 11 && b[8] == 4 && b[9] == target.temperature) temperatureReported = true;
    else if (size == 11 && b[8] == 1 && powerStateValid(b[9]) && (b[9] & 1) == target.on) powerReported = true;
    else if (temperatureOnly || powerOnly) room.seen = 0;
    waitForReplyAck(BetweenStages, now);
  } else if (phase == SecondStatus && elapsedSince(now, since) <= 150 && size == 11) {
    if (b[8] == 4 && b[9] == target.temperature) temperatureReported = true;
    else if (b[8] == 1 && powerStateValid(b[9]) && (b[9] & 1) == target.on) powerReported = true;
    else if (b[8] == 0 && b[9] == 0) waitForReplyAck(Idle, now);
    else if (temperatureOnly || powerOnly) room.seen = 0;
  }
}
}
