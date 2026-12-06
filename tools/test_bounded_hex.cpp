#include "../BoundedHex.h"
#include <array>
#include <cassert>
#include <random>
#include <string>
#include <iostream>

int main() {
  struct Buffer { uint8_t before; uint8_t data[144]; uint8_t after; } buffer{};
  buffer.before = 0xA5; buffer.after = 0x5A;
  uint16_t size;
  for (unsigned n : {0, 1, 2, 48, 65, 143, 144, 145, 255, 256, 499, 1000}) {
    const std::string input(n * 2, 'A');
    const bool ok = p1p2ParseHex(input.c_str(), buffer.data, 144, size);
    assert(ok == (n <= 144));
    assert(size == (ok ? n : 0));
    if(ok) for(unsigned i=0;i<n;++i) assert(buffer.data[i] == 0xAA);
    assert(buffer.before == 0xA5 && buffer.after == 0x5A);
  }
  assert(p1p2ParseHex(" 29 00\t30\r\n6b",buffer.data,144,size) && size == 4);
  assert(buffer.data[0] == 0x29 && buffer.data[3] == 0x6B);
  for(const char* input : {"A", "AA B", "-1", "0x29", "29 GG", "29 0", "2 9"}) {
    assert(!p1p2ParseHex(input,buffer.data,144,size) && size == 0);
  }
  assert(!p1p2ParseHex(nullptr,buffer.data,144,size));
  assert(!p1p2ParseHex("AA",nullptr,144,size));
  assert(!p1p2ParseHex("AA",buffer.data,0,size));
  const uint8_t frame[] = {0x29,0,9,1,0,2,0,0xF1,0xFB};
  assert(p1p2ValidHFrame(frame,sizeof(frame),false));
  std::array<uint8_t,144> longFrame{};
  for(unsigned length : {9,48,65,143,144}) {
    longFrame.fill(0);
    longFrame[0]=0x29; longFrame[2]=length; longFrame[length-1]=length;
    assert(p1p2ValidHFrame(longFrame.data(),length,false) == (length<=143));
  }
  const uint8_t ack[] = {0x41,0x06};
  assert(p1p2ValidHFrame(ack,2,false));
  const uint8_t pseudo[] = {0,0,0x0D,1,2,3,0x0D};
  assert(p1p2ValidHFrame(pseudo,sizeof(pseudo),true));
  assert(!p1p2ValidHFrame(pseudo,sizeof(pseudo),false));
  const uint8_t broken[] = {0x29,0,9,1,0,2,0,0xF1,0};
  assert(!p1p2ValidHFrame(broken,sizeof(broken),false));
  std::mt19937 rng(651);
  for(unsigned iteration=0;iteration<100000;++iteration) {
    std::string input;
    for(unsigned n=rng()%1024;n;--n) input.push_back(static_cast<char>(1+rng()%126));
    p1p2ParseHex(input.c_str(),buffer.data,144,size);
    assert(size <= 144 && buffer.before == 0xA5 && buffer.after == 0x5A);
  }
  std::cout << "PASS: boundaries, malformed input, sentinels, 100000 randomized lines\n";
}
