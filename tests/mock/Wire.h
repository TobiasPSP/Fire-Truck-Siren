#pragma once
#include <stdint.h>
#include <stddef.h>
#include <vector>
#include <cassert>
#include <cstring>
// Minimal mock for host tests only: captures SSD1306 transactions.
struct MockWire {
 bool present=true,fail=false;int calls=0;uint8_t addr=0;std::vector<uint8_t> buf;uint8_t ram[1024]={};
 bool begin(int sda,int scl,uint32_t hz){assert(sda==14&&scl==13&&hz==400000);return true;}
 void setTimeOut(uint16_t ms){assert(ms==2);}
 void beginTransmission(uint8_t a){addr=a;buf.clear();}
 size_t write(const uint8_t* b,size_t n){buf.assign(b,b+n);return n;}
 uint8_t endTransmission(){
   ++calls;if(fail||!present||addr!=0x3c)return 4;
   if(buf.size()==39){assert(buf[0]==0x80&&buf[2]==0x80&&buf[4]==0x80&&buf[6]==0x40);int page=buf[1]&7,col=(buf[3]&15)|((buf[5]&15)<<4);assert(col<=96);std::memcpy(ram+page*128+col,buf.data()+7,32);}
   else if(buf.size())assert(buf[0]==0&&buf.back()==0xaf);
   return 0;
 }
};
extern MockWire Wire;
