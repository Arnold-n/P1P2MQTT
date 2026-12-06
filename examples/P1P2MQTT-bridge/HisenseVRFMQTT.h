#pragma once
#include "HisenseVRFOutdoor.h"
extern char willTopic[];
static HisenseVRF::Room hisenseRooms[6];
static uint8_t hisenseDiscovery=0;
static bool hisenseWasConnected=false;
static void hisenseMqttReconnect() { hisenseWasConnected = false; }
static uint32_t hisenseNext=0,hisenseAnnounced=0;
static char hisensePayload[1800];
static HisenseVRF::Outdoor hisenseOutdoor;
struct HisenseOutdoorSensor {
  const char* key;
  const char* name;
  const char* measurement;
};
static const HisenseOutdoorSensor hisenseOutdoorSensors[] = {
  {"ambient_c", "Outdoor Temperature", ",\"device_class\":\"temperature\",\"unit_of_measurement\":\"°C\",\"state_class\":\"measurement\""},
  {"actual_hz", "Actual Compressor Frequency", ",\"unit_of_measurement\":\"Hz\",\"state_class\":\"measurement\""},
  {"demand_hz", "Requested Compressor Frequency", ",\"unit_of_measurement\":\"Hz\",\"state_class\":\"measurement\""},
  {"run_state", "Run State", ""},
  {"cycle_state", "Cycle State", ""},
  {"protection_level", "Protection Level", ""},
  {"protection_code", "Protection Code", ""}
};
static constexpr uint8_t hisenseOutdoorSensorCount = sizeof(hisenseOutdoorSensors) / sizeof(hisenseOutdoorSensors[0]);

static bool hisensePublishOutdoorConfig(uint8_t index) {
  const auto& sensor = hisenseOutdoorSensors[index];
  const unsigned chip = ESP.getChipId();
  char topic[160];
  snprintf(topic, sizeof(topic), "%s/sensor/hisense_%06x_outdoor_%s/config",
           EE.haConfigPrefix, chip, sensor.key);
  const int len = snprintf(hisensePayload, sizeof(hisensePayload),
    "{\"name\":\"%s\",\"unique_id\":\"hisense_%06x_outdoor_%s\","
    "\"device\":{\"identifiers\":[\"hisense_%06x_outdoor_0100\"],\"name\":\"Hisense VRF Outdoor Unit\","
    "\"manufacturer\":\"Hisense\",\"via_device\":\"hisense_%06x\"},"
    "\"~\":\"hisense/%06x/outdoor\",\"state_topic\":\"~/state\",\"value_template\":\"{{ value_json.%s }}\","
    "\"availability_mode\":\"all\",\"availability\":[{\"topic\":\"%s\"},{\"topic\":\"~/availability\"}]%s}",
    sensor.name, chip, sensor.key, chip, chip, chip, sensor.key, willTopic, sensor.measurement);
  return len > 0 && size_t(len) < sizeof(hisensePayload) &&
         mqttClient.publish(topic, 1, true, hisensePayload);
}

static void hisensePublishOutdoor(uint32_t now, bool refresh) {
  static char lastState[160];
  static bool online = false;
  static bool availabilityPending = true;
  if (refresh) {
    lastState[0] = '\0';
    availabilityPending = true;
  }
  char topic[80];
  const bool fresh = hisenseOutdoor.fresh(now);
  if (fresh) {
    const auto& outdoor = hisenseOutdoor;
    char state[sizeof(lastState)];
    snprintf(state, sizeof(state),
      "{\"ambient_c\":%d,\"actual_hz\":%u,\"demand_hz\":%u,\"run_state\":%u,"
      "\"cycle_state\":%u,\"protection_level\":%u,\"protection_code\":%u}",
      outdoor.ambientC, unsigned(outdoor.actualHz), unsigned(outdoor.demandHz),
      unsigned(outdoor.runState), unsigned(outdoor.cycleState),
      unsigned(outdoor.protectionLevel), unsigned(outdoor.protectionCode));
    if (strcmp(state, lastState) != 0) {
      snprintf(topic, sizeof(topic), "hisense/%06x/outdoor/state", ESP.getChipId());
      if (!mqttClient.publish(topic, 1, true, state)) return;
      strcpy(lastState, state);
    }
  }
  if (fresh != online || availabilityPending) {
    snprintf(topic, sizeof(topic), "hisense/%06x/outdoor/availability", ESP.getChipId());
    if (mqttClient.publish(topic, 1, true, fresh ? "online" : "offline")) {
      online = fresh;
      availabilityPending = false;
    }
  }
}

static void hisenseSubscribeClimateCommands() {
  char topic[68];
  snprintf(topic, sizeof(topic), "hisense/%06x/+/set/+", ESP.getChipId());
  mqttClient.subscribe(topic, 0);
}

static bool hisenseClimateCommand(const char* topic, const char* value, size_t len, bool retained) {
  char prefix[28];
  const size_t prefixLen = snprintf(prefix, sizeof(prefix), "hisense/%06x/01", ESP.getChipId());
  if (strncmp(topic, prefix, prefixLen) != 0) return false;
  const char* room = topic + prefixLen;
  if (strlen(room) < 8 || room[0] != '0' || room[1] < '2' || room[1] > '7' ||
      strncmp(room + 2, "/set/", 5) != 0) return false;
  if (retained || !len || len > 8 || strlen(value) != len) return true;

  const char* field = room + 7;
  char selector;
  unsigned setting;
  if (strcmp(field, "temperature") == 0) {
    if (len < 2 || value[0] < '1' || value[0] > '2' || value[1] < '0' || value[1] > '9')
      return true;
    if (len > 2) {
      if (value[2] != '.' || len == 3) return true;
      for (size_t i = 3; i < len; ++i) if (value[i] != '0') return true;
    }
    setting = (value[0] - '0') * 10 + (value[1] - '0');
    if (!HisenseVRF::temperatureKnown(setting)) return true;
    selector = 'T';
  } else if (strcmp(field, "mode") == 0) {
    if (strcmp(value, "off") == 0) setting = 0;
    else if (strcmp(value, "cool") == 0) setting = 8;
    else if (strcmp(value, "dry") == 0) setting = 16;
    else if (strcmp(value, "fan_only") == 0) setting = 32;
    else if (strcmp(value, "heat") == 0) setting = 64;
    else return true;
    selector = 'M';
  } else if (strcmp(field, "fan") == 0) {
    if (strcmp(value, "low") == 0) setting = 8;
    else if (strcmp(value, "medium") == 0) setting = 4;
    else if (strcmp(value, "high") == 0) setting = 2;
    else return true;
    selector = 'F';
  } else if (strcmp(field, "power") == 0) {
    if (strcmp(value, "ON") == 0) setting = 1;
    else if (strcmp(value, "OFF") == 0) setting = 0;
    else return true;
    selector = 'P';
  } else return true;

  char command[22];
  snprintf(command, sizeof(command), SERIAL_MAGICSTRING "Y 0%c %c %02u", room[1], selector, setting);
  Serial.println(command);
  return true;
}

static uint8_t hisensePendingTemperature;
static char hisenseLastRoomState[6][80];

static void hisenseReceiveRoom(const uint8_t* frame, size_t length, uint32_t now) {
  if (length < 9 || frame[4] < 2 || frame[4] > 7) return;
  const uint8_t index = frame[4] - 2;
  const auto previous = hisenseRooms[index].temperature;
  if (!HisenseVRF::receive(hisenseRooms, frame, length, now)) return;
  const auto& temperature = hisenseRooms[index].temperature;
  if (temperature.fresh(now) != previous.fresh(now) ||
      (temperature.fresh(now) && temperature.raw != previous.raw)) {
    hisensePendingTemperature |= 1U << index;
  }
}

static bool hisensePublishRoomState(uint8_t index, uint32_t now) {
  const auto& room = hisenseRooms[index];
  const char* mode = room.mode.fresh(now) && room.power.fresh(now)
    ? (room.power.raw ? HisenseVRF::modeName(room.mode.raw) : "off") : "None";
  const char* fan = room.fan.fresh(now) ? HisenseVRF::fanName(room.fan.raw) : "None";
  char temperature[12] = "None";
  if (room.temperature.fresh(now)) {
    snprintf(temperature, sizeof(temperature), "%u", room.temperature.raw);
  }
  char state[sizeof(hisenseLastRoomState[0])];
  snprintf(state, sizeof(state), "{\"mode\":\"%s\",\"temperature\":\"%s\",\"fan\":\"%s\"}",
           mode, temperature, fan);
  if (strcmp(state, hisenseLastRoomState[index]) == 0) return true;
  char topic[80];
  snprintf(topic, sizeof(topic), "hisense/%06x/01%02u/state", ESP.getChipId(), index + 2);
  if (!mqttClient.publish(topic, 1, true, state)) return false;
  strcpy(hisenseLastRoomState[index], state);
  return true;
}

static void hisenseTick() {
  if(mqttConnected!=1 || !mqttClient.connected()) {hisenseMqttReconnect();return;}
  uint32_t now=millis();
  const bool reconnect = !hisenseWasConnected;
  if (OTAbusy || ESP.getMaxFreeBlockSize() < 7000) return;
  // Temperature changes arrive asynchronously, independently of the discovery cycle.
  static uint32_t lastTemperatureAttempt;
  if (!reconnect && hisensePendingTemperature && now - lastTemperatureAttempt >= 100) {
    lastTemperatureAttempt = now;
    for (uint8_t index = 0; index < 6; ++index) {
      const uint8_t mask = 1U << index;
      if ((hisensePendingTemperature & mask) && hisensePublishRoomState(index, now)) {
        hisensePendingTemperature &= ~mask;
      }
    }
  }
  if (int32_t(now - hisenseNext) < 0) return;
  if(reconnect || uint32_t(now-hisenseAnnounced)>300000) {
    hisenseDiscovery=0;hisenseAnnounced=now;hisenseWasConnected=true;
    memset(hisenseLastRoomState, 0, sizeof(hisenseLastRoomState));
  }
  hisenseNext=now+1000;
  hisensePublishOutdoor(now, reconnect);
  char base[64],topic[160];
  if(hisenseDiscovery<6) {
    const uint8_t i=hisenseDiscovery;
    snprintf(base,sizeof(base),"hisense/%06x/01%02u",ESP.getChipId(),i+2);
    snprintf(topic,sizeof(topic),"%s/climate/hisense_%06x_01%02u/config",EE.haConfigPrefix,ESP.getChipId(),i+2);
    const int len=snprintf(hisensePayload,sizeof(hisensePayload),
      "{\"name\":\"Indoor Unit 01:%02u\",\"unique_id\":\"hisense_%06x_01%02u\","
      "\"device\":{\"identifiers\":[\"hisense_%06x\"],\"name\":\"Hisense VRF\",\"manufacturer\":\"Hisense\",\"model\":\"H-NET Bridge\"},"
      "\"~\":\"%s\",\"modes\":[\"off\",\"heat\",\"cool\",\"fan_only\",\"dry\"],"
      "\"mode_state_topic\":\"~/state\",\"mode_state_template\":\"{{ value_json.mode }}\","
      "\"temperature_state_topic\":\"~/state\",\"temperature_state_template\":\"{{ value_json.temperature }}\","
      "\"fan_mode_state_topic\":\"~/state\",\"fan_mode_state_template\":\"{{ value_json.fan }}\","
      "\"mode_command_topic\":\"~/set/mode\",\"temperature_command_topic\":\"~/set/temperature\",\"fan_mode_command_topic\":\"~/set/fan\","
      "\"power_command_topic\":\"~/set/power\","
      "\"fan_modes\":[\"low\",\"medium\",\"high\"],\"optimistic\":false,\"min_temp\":17,\"max_temp\":23,\"temp_step\":1,\"precision\":1,\"temperature_unit\":\"C\","
      "\"availability_mode\":\"all\",\"availability\":[{\"topic\":\"%s\"},{\"topic\":\"~/availability\"}],"
      "\"json_attributes_topic\":\"~/attributes\"}",
      i+2,ESP.getChipId(),i+2,ESP.getChipId(),base,willTopic);
    if(len>0 && size_t(len)<sizeof(hisensePayload) && mqttClient.publish(topic,1,true,hisensePayload)) hisenseDiscovery++;
  } else if (hisenseDiscovery < 6 + hisenseOutdoorSensorCount) {
    if (hisensePublishOutdoorConfig(hisenseDiscovery - 6)) ++hisenseDiscovery;
  }
  static uint8_t index=0;
  const uint8_t i=index;
  snprintf(base,sizeof(base),"hisense/%06x/01%02u",ESP.getChipId(),i+2);
  HisenseVRF::Room &r=hisenseRooms[i];
  const bool good=HisenseVRF::available(r,now);
  if (!hisensePublishRoomState(i, now)) return;
  snprintf(hisensePayload,sizeof(hisensePayload),"{\"address\":\"01:%02u\",\"read_only\":false,\"source\":\"H-NET responses and reports\",\"bridge_uptime_s\":%lu,\"state_raw_mode\":%u,\"group_limit_known\":false}",i+2,
    (unsigned long)(now/1000),r.mode.raw);
  snprintf(topic,sizeof(topic),"%s/attributes",base);
  if(!mqttClient.publish(topic,1,true,hisensePayload)) return;
  snprintf(topic,sizeof(topic),"%s/availability",base);
  if(mqttClient.publish(topic,1,true,good?"online":"offline")) index=(index+1)%6;
}
