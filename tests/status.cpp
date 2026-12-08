#include "status_oled.h"
#include "motor_control.h"
#include <cassert>
#include <cstdio>
MockWire Wire;
int main(){
 LampToggle l;assert(!l.update(false));assert(l.update(true));assert(l.update(true));assert(l.update(false));assert(!l.update(true));assert(!l.update(false));
 assert(statusMask(true,false,true,false,true)==21);
 StatusLEDs led;
 assert(led.update(0,false,false,false,false,false,false)==0);
 assert(led.update(100,true,false,false,false,false,false)==1);
 assert(led.update(183,true,true,false,false,false,false)==1);
 assert(led.update(184,true,true,false,false,false,false)==0);
 assert(led.update(267,true,true,false,false,false,false)==1);
 assert(led.update(290,false,true,false,false,false,false)==1);
 assert(led.update(300,false,true,true,true,true,true)==31);
 assert(led.update(549,false,true,true,true,true,true)==31);
 assert(led.update(550,false,true,true,true,true,true)==29);
 assert(led.update(800,false,true,true,false,false,false)==3);
 assert(led.update(801,false,false,false,false,false,false)==0);
 StatusLEDs wrap;assert(wrap.update(0xfffffff0u,true,true,true,false,false,false)==3);
 assert(wrap.update(68,true,true,true,false,false,false)==2);
 StatusLEDs rate;int motorEdges=0,brakeEdges=0;uint8_t prev=rate.update(0,true,true,true,false,false,false);
 for(uint32_t t=1;t<=10000;t++){uint8_t m=rate.update(t,true,true,true,false,false,false);motorEdges+=bool((m^prev)&1);brakeEdges+=bool((m^prev)&2);prev=m;}
 assert(motorEdges==120&&brakeEdges==40);
 StatusPanel panel;
 for(int mask=0;mask<32;mask++){
  panel.render(mask);int n=0,c;
  const int bits[4]={4,0,3,2};
  for(int y=0;y<64;y++)for(int x=0;x<128;x++){
   bool expected=false;
   if(y>=24&&y<40)expected=((status_art::ICONS[x/32][y-24]>>(x%32))&1u)&&((mask&(1<<bits[x/32]))||((x+2*(y-24))%4==0));
   if((mask&2)&&y>=42&&y<44&&x>=38&&x<58)expected=true;
   assert(bool((panel.desired[(y/8)*128+x]>>(y%8))&1)==expected);
  }
  while((c=panel.dirty())>=0){panel.markSent(c);++n;assert(n<=32);}
  assert(!std::memcmp(panel.sent,panel.desired,1024));
  if(mask==0||mask==3||mask==21||mask==31){
   char path[40];snprintf(path,sizeof(path),"status_%d.raw",mask);FILE*f=fopen(path,"wb");assert(f);fwrite(panel.desired,1,1024,f);fclose(f);
  }
 }
 StatusOLED oled;assert(oled.begin());int before=Wire.calls;
 for(int i=0;i<32;i++){oled.service(0);}assert(Wire.calls-before==32);
 panel.render(0);assert(!std::memcmp(Wire.ram,panel.desired,1024));
 before=Wire.calls;oled.service(0);assert(Wire.calls==before);
 for(int i=0;i<32;i++){oled.service(21);}panel.render(21);assert(!std::memcmp(Wire.ram,panel.desired,1024));
 Wire.fail=true;oled.service(31);assert(!oled.available());before=Wire.calls;oled.service(0);assert(Wire.calls==before);
 Wire.fail=false;Wire.present=false;StatusOLED missing;assert(!missing.begin());before=Wire.calls;missing.service(31);assert(Wire.calls==before);
 puts("LED blink rates, phase, rollover, all 32 status masks, latch, I2C addressing, no redundant transfer, fault isolation passed");
}
