#pragma once
#include <Wire.h>
#include <initializer_list>
#include "status_panel.h"
// Minimal SSD1306 driver: no full-screen transfers in the audio loop.
class StatusOLED {
    StatusPanel panel;
    uint8_t address=0;
    bool send(const uint8_t* bytes,size_t count){
        Wire.beginTransmission(address);Wire.write(bytes,count);return Wire.endTransmission()==0;
    }
public:
    bool begin(){
        if(!Wire.begin(14,13,400000))return false; // SDA=14, SCL=13
        Wire.setTimeOut(2); // milliseconds; fail closed if I2C fails
        for(uint8_t a:{uint8_t(0x3c),uint8_t(0x3d)}){
            Wire.beginTransmission(a);if(Wire.endTransmission()==0){address=a;break;}
        }
        if(!address)return false;
        // Internal charge pump, 128x64, normal polarity, page addressing.
        const uint8_t init[]={0x00,0xae,0xd5,0x80,0xa8,0x3f,0xd3,0x00,0x40,0x8d,0x14,0x20,0x02,0xa1,0xc8,0xda,0x12,0x81,0xcf,0xd9,0xf1,0xdb,0x40,0xa4,0xa6,0x2e,0xaf};
        if(!send(init,sizeof(init))){address=0;return false;}
        panel.render(0);return true;
    }
    void service(uint8_t mask){
        if(!address)return;
        panel.render(mask);
        const int i=panel.dirty();if(i<0)return;
        int page=i/4,column=(i%4)*32;
        // SSD1306 Co=1 command control bytes; Co=0 data stream. One bounded
        // transaction (39 payload bytes): ~0.9 ms at 400 kHz.
        uint8_t buf[39]={0x80,uint8_t(0xb0|page),0x80,uint8_t(column&15),0x80,uint8_t(0x10|(column>>4)),0x40};
        std::memcpy(buf+7,panel.desired+i*32,32);
        if(send(buf,sizeof(buf)))panel.markSent(i);else address=0;
    }
    bool available()const{return address!=0;}
};
