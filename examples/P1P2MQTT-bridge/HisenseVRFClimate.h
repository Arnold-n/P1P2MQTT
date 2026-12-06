#pragma once
#include <stdint.h>
#include <stddef.h>
// Receive-only decoding. No serial/MQTT/write dependency; replayable on host.
namespace HisenseVRF {
static const uint32_t TTL = 300000;
struct Value {
  uint8_t raw = 0; bool known = false; uint32_t seen = 0;
  void set(uint8_t v, bool valid, uint32_t now) { raw=v; known=valid; seen=now; }
  bool fresh(uint32_t now) const { return known && uint32_t(now-seen)<TTL; }
};
struct Room { Value temperature, mode, power, fan; };
inline const char* modeName(uint8_t v) {
  switch(v) { case 0x08: case 0x88:return "cool"; case 0x40:case 0xc0:return "heat";
    case 0xa0:return "fan_only";case 0x90:return "dry";default:return nullptr; }
}
inline const char* fanName(uint8_t v) {
  switch(v) {case 8:return "low";case 4:return "medium";case 2:return "high";default:return nullptr;}
}
inline bool temperatureKnown(uint8_t v) { return v >= 17 && v <= 23; }
inline bool stateKnown(uint8_t v) { return v==0xe0 || v==0xe1 || v==0xe3 || v==0xe4 || v==0xe5; }
inline bool receive(Room rooms[6], const uint8_t* b, size_t n, uint32_t now) {
  if(n<9 || n>143 || b[2]!=n || b[1]!=0) return false;
  uint8_t x=0;for(size_t i=1;i<n;i++) x^=b[i];if(x) return false;
  if((b[0]!=0x49 && b[0]!=0x19) || b[3]!=1 || b[4]<2 || b[4]>7 || b[5]!=1 || b[6]!=0) return false;
  Room &r=rooms[b[4]-2];
  if(b[0]==0x49 && b[7]==0xbf && n==26) {
    r.temperature.set(b[12],temperatureKnown(b[12]),now);
    r.mode.set(b[13],modeName(b[13])!=nullptr,now);
    r.power.set(b[9]&1,stateKnown(b[9]),now);
    r.fan.set(b[10],fanName(b[10])!=nullptr,now);
    return true;
  }
  if(b[0]==0x49 && b[7]==0xbc && (n==11 || n==13 || n==15)) {
    bool used=false;
    for(size_t i=8;i+1<n-1;i+=2) {
      const uint8_t id=b[i],v=b[i+1];
      if(id==4) {r.temperature.set(v,temperatureKnown(v),now);used=true;}
      if(id==5) {r.mode.set(v,modeName(v)!=nullptr,now);used=true;}
      if(id==2) {r.fan.set(v,fanName(v)!=nullptr,now);used=true;}
      if(id==1) {r.power.set(v&1,stateKnown(v),now);used=true;}
    }
    return used;
  }
  if(b[0]==0x19 && ((b[7]==0xff && n==28) || (b[7]==3 && n==10))) {
    uint8_t v=b[b[7]==3?8:11];r.temperature.set(v,temperatureKnown(v),now);return true;
  }
  if(b[0]==0x19 && b[7]==1 && (n==12 || n==14)) {
    r.power.set(b[8]&1,b[8]==0x40 || b[8]==0x41,now);return true;
  }
  return false;
}
inline bool available(const Room &r,uint32_t now) {
  return r.temperature.fresh(now) && r.mode.fresh(now) && r.power.fresh(now) && r.fan.fresh(now);
}
}
