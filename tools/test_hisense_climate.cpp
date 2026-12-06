#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>
#include <string>
#include <fstream>
#include <iostream>
struct Message {std::string topic,payload;};
static std::vector<Message> messages;
#define SERIAL_MAGICSTRING "1P2P"
struct {
  std::string command;
  void println(const char* value) { command = value; }
} Serial;
static uint32_t clockMs=1000;
uint32_t millis(){return clockMs;}
struct {unsigned getChipId(){return 0xd2450b;} unsigned getMaxFreeBlockSize(){return 20000;}} ESP;
struct {bool up=true;void subscribe(const char*, int) {} bool connected(){return up;} unsigned publish(const char*t,int,bool,const char*p){messages.push_back({t,p});return 1;}} mqttClient;
struct {const char* haConfigPrefix="homeassistant";} EE;
static int mqttConnected=1;static bool OTAbusy=false;
char willTopic[]="P1P2/L/P1P2MQTT/bridge0";
#include "../examples/P1P2MQTT-bridge/HisenseVRFMQTT.h"
std::vector<uint8_t> hex(const char*s){std::vector<uint8_t>b;while(*s){unsigned v;assert(sscanf(s,"%2x",&v)==1);b.push_back(v);s+=2;}return b;}
void recv(const char*s){auto b=hex(s);assert(HisenseVRF::receive(hisenseRooms,b.data(),b.size(),clockMs));}
int main(int argc,char**argv){
  hisenseSubscribeClimateCommands();
  assert(hisenseClimateCommand("hisense/d2450b/0103/set/temperature", "21", 2, true));
  assert(Serial.command.empty());
  assert(hisenseClimateCommand("hisense/d2450b/0103/set/temperature", "21", 2, false));
  assert(Serial.command == "1P2PY 03 T 21");
  recv("49000F01030100BC01E1041605C087");
  recv("49000B01030100BC0202B4");
  auto&r=hisenseRooms[1];assert(HisenseVRF::available(r,clockMs));assert(r.temperature.raw==22&&r.power.raw==1&&r.fan.raw==2);
  auto request=hex("29000FCA800103B3400400160000A6");assert(!HisenseVRF::receive(hisenseRooms,request.data(),request.size(),clockMs));assert(r.power.raw==1);
  auto corrupt=hex("49000B01030100BC059021");corrupt.back()^=1;assert(!HisenseVRF::receive(hisenseRooms,corrupt.data(),corrupt.size(),clockMs));
  recv("49000B01030100BC059021");assert(std::string(HisenseVRF::modeName(r.mode.raw))=="dry");
  auto outdoorFrame = hex("F30130010000FFC0060000000000000000000000002506091B000000001B00011B00A8000000000800186408000000ED");
  assert(!hisenseOutdoor.fresh(clockMs));
  assert(hisenseOutdoor.receive(outdoorFrame.data(), outdoorFrame.size(), clockMs));
  assert(hisenseOutdoor.ambientC == 6 && hisenseOutdoor.actualHz == 0);
  outdoorFrame[9] ^= 1;
  assert(!hisenseOutdoor.receive(outdoorFrame.data(), outdoorFrame.size(), clockMs + 1));
  outdoorFrame[9] ^= 1;
  assert(hisenseOutdoor.runState == 0 && hisenseOutdoor.seen == clockMs);
  auto otherUnit = outdoorFrame;
  otherUnit[4] ^= 1;
  otherUnit.back() ^= 1;
  assert(!hisenseOutdoor.receive(otherUnit.data(), otherUnit.size(), clockMs));
  assert(!hisenseOutdoor.receive(outdoorFrame.data(), outdoorFrame.size() - 1, clockMs));

  const uint8_t changes[][2] = {{9, 0x18}, {10, 0xa4}, {17, 1}, {18, 24}, {20, 75}, {22, 0xfb}};
  for (const auto& change : changes) {
    outdoorFrame.back() ^= outdoorFrame[change[0]] ^ change[1];
    outdoorFrame[change[0]] = change[1];
  }
  assert(hisenseOutdoor.receive(outdoorFrame.data(), outdoorFrame.size(), clockMs));
  assert(hisenseOutdoor.ambientC == -5 && hisenseOutdoor.actualHz == 280 && hisenseOutdoor.demandHz == 75);
  assert(hisenseOutdoor.runState == 8 && hisenseOutdoor.cycleState == 1);
  assert(hisenseOutdoor.protectionLevel == 4 && hisenseOutdoor.protectionCode == 10);

  for(int i=0;i<19;i++){hisenseTick();clockMs+=1000;}
  assert(messages.size()==59); // 13 discoveries, 6 changed room states, 38 room metadata messages, 2 outdoor messages.
  assert(messages[0].topic == "hisense/d2450b/outdoor/state");
  assert(messages[1].topic == "hisense/d2450b/outdoor/availability" && messages[1].payload == "online");
  size_t outdoorConfigs = 0;
  for (const auto& message : messages) {
    if (message.topic.find("/sensor/hisense_d2450b_outdoor_") == std::string::npos) continue;
    ++outdoorConfigs;
    assert(message.payload.find("command_topic") == std::string::npos);
  }
  assert(outdoorConfigs == 7);
  for(auto&m:messages){assert(m.payload.size()<sizeof(hisensePayload));std::cout<<m.topic<<"\t"<<m.payload<<"\n";}
  // Reproduce the bedroom's BC confirmation between scheduled updates.
  const auto bedroom = hex("49000B01040100BC0415A2");
  clockMs -= 800;
  const size_t beforeBedroom = messages.size();
  hisenseReceiveRoom(bedroom.data(), bedroom.size(), clockMs);
  hisenseTick();
  assert(messages.size() == beforeBedroom + 1);
  assert(messages.back().topic == "hisense/d2450b/0104/state");
  assert(messages.back().payload.find("\"temperature\":\"21\"") != std::string::npos);
  clockMs += 200;
  hisenseReceiveRoom(bedroom.data(), bedroom.size(), clockMs);
  hisenseTick();
  assert(messages.size() == beforeBedroom + 1);
  clockMs += 600;
  assert(!r.mode.fresh(clockMs+HisenseVRF::TTL));
  clockMs+=HisenseVRF::TTL;assert(!HisenseVRF::available(r,clockMs));
  const auto expiryIndex = messages.size();
  hisenseTick();
  assert(messages[expiryIndex].topic == "hisense/d2450b/outdoor/availability" && messages[expiryIndex].payload == "offline");
  mqttClient.up=false;auto count=messages.size();hisenseTick();assert(messages.size()==count);
  mqttClient.up=true;clockMs+=1000;hisenseTick();assert(messages[count + 1].topic.find("/config")!=std::string::npos);
  count = messages.size();
  clockMs += 1000;
  assert(hisenseOutdoor.receive(outdoorFrame.data(), outdoorFrame.size(), clockMs));
  hisenseTick();
  assert(messages[count].topic == "hisense/d2450b/outdoor/state");
  assert(messages[count + 1].topic == "hisense/d2450b/outdoor/availability");
  assert(messages[count + 1].payload == "online");
  if(argc>1){
    std::ifstream in(argv[1],std::ios::binary);unsigned n;size_t total=0,decoded=0,outdoorDecoded=0;
    while((n=in.get())!=unsigned(EOF)){
      std::vector<uint8_t>b(n);in.read((char*)b.data(),n);assert(in);total++;clockMs+=10;
      if(HisenseVRF::receive(hisenseRooms,b.data(),b.size(),clockMs))decoded++;
      if(hisenseOutdoor.receive(b.data(),b.size(),clockMs))outdoorDecoded++;
    }
    std::cerr<<"Replay: "<<total<<" frames, "<<decoded<<" room updates, "<<outdoorDecoded<<" outdoor frames\n";
  }
}
