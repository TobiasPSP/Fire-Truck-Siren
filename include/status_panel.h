#pragma once
#include <stdint.h>
#include <cstring>
#include "status_icons.h"
// Bit order: rotor moving, brake latch, horn held, wail latch, lamps latch.
inline uint8_t statusMask(bool motor,bool brake,bool horn,bool wail,bool lamps){
    return uint8_t(motor)|(uint8_t(brake)<<1)|(uint8_t(horn)<<2)|(uint8_t(wail)<<3)|(uint8_t(lamps)<<4);
}
// Independent, rollover-safe blink phases; begin each activation illuminated.
// LED timing is independent of audio and OLED state. A power command blinks
// at 6 Hz, actual rotor movement without power is steady, and braking is
// 2 Hz. Using elapsed milliseconds instead of delays avoids starving I2S.
// Unsigned subtraction handles the normal millis() rollover.
class StatusLEDs {
    bool wasPowered=false,wasBraking=false;
    uint32_t powerStart=0,brakeStart=0;
public:
    uint8_t update(uint32_t now,bool powered,bool moving,bool braking,bool horn,bool wail,bool lamps){
        if(powered&&!wasPowered)powerStart=now;
        if(braking&&!wasBraking)brakeStart=now;
        wasPowered=powered;wasBraking=braking;
        // Exact 6 Hz average: alternate every 1/12 second.
        // Compute phase from absolute elapsed time since activation, rather than
        // counting 83 ms ticks. 6 Hz is 12 edges/s; integer division avoids the
        // frequency drift of repeatedly rounding an 83.333 ms half-period.
        bool motor=powered?((uint64_t(now-powerStart)*12/1000)%2==0):moving;
        bool brake=braking&&((now-brakeStart)/250%2==0);
        return statusMask(motor,brake,horn,wail,lamps);
    }
};
// Persistent lamp state changes only on a fresh press; release and a long
// hold leave the state untouched. Starting false keeps the lamp off at boot.
class LampToggle {
    bool last=false,on=false;
public:
    bool update(bool level){if(level&&!last)on=!on;last=level;return on;}
    bool enabled()const{return on;}
};
// SSD1306 RAM is organized as eight pages of 128 bytes (eight vertical
// pixels per byte). The desired framebuffer and last successful transmission
// are tracked separately, so only dirty regions need bus bandwidth.
// This keeps the display algorithm independent of Arduino and testable.
class StatusPanel {
public:
    static constexpr int BYTES=1024, CHUNK=32;
    uint8_t desired[BYTES]={},sent[BYTES]={};
    uint8_t mask=255;
    // 32 chunks, initially unknown (OLED RAM is not guaranteed to start at zero).
    uint32_t valid=0;
    int cursor=0;
    void pixel(int x,int y){desired[(y>>3)*128+x]|=uint8_t(1u<<(y&7));}
    // Render only on a status change, not every audio block. Four 32x16 icon
    // cells accommodate the requested physical aspect ratio without a font
    // renderer or external graphics library.
    void render(uint8_t next){
        if(mask==next)return;
        mask=next;std::memset(desired,0,sizeof(desired));
        // Logical cells: lights, rotor, wail, horn; centered vertically.
        const int bits[4]={4,0,3,2};
        for(int i=0;i<4;i++){
            const bool active=(mask>>bits[i])&1;
            for(int y=0;y<16;y++)for(int x=0;x<32;x++){
                // Stagger the sparse dither so thin curves remain recognizable.
                // A static 25% spatial mask suggests gray without temporal PWM. Temporal
                // dithering would require continual I2C traffic and might produce flicker
                // or interfere with the audio deadline.
                if(((status_art::ICONS[i][y]>>x)&1u)&&(active||((x+2*y)%4==0)))pixel(i*32+x,24+y);
            }
        }
        // Brake indicator is separate from the rotor icon, not a fifth icon.
        if(mask&2)for(int y=42;y<44;y++)for(int x=38;x<58;x++)pixel(x,y);
    }
    // Round-robin search over 32 chunks. Initially all are invalid because
    // the display's RAM contents at startup are not assumed. Advance the cursor
    // only after successful transfer for fair incremental refresh.
    int dirty(){
        for(int n=0;n<32;n++){
            int i=(cursor+n)&31;
            if(!(valid&(1u<<i))||std::memcmp(desired+i*CHUNK,sent+i*CHUNK,CHUNK))return i;
        }
        return -1;
    }
    void markSent(int i){std::memcpy(sent+i*CHUNK,desired+i*CHUNK,CHUNK);valid|=1u<<i;cursor=(i+1)&31;}
};
