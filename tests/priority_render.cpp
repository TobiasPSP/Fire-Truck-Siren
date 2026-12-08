#include "engine.h"
#include "priority_mix.h"
#include "horn_engine.h"
#include "motor_control.h"
#include "wail_engine.h"
#include <cstdio>
#include <vector>
#include <cassert>
#include <chrono>
#include <cstring>
int main(int argc,char**argv){
 std::vector<int16_t> ring(Engine::RING);Engine e(ring.data());HornEngine h;MotorControl motor;WailEngine wail;WailToggle toggle;PriorityMix mixer;
 FILE* out=fopen(argv[1],"wb");assert(out);int peak=0;long clips=0;double worst=0,ms=0,wailMs=0;
 const char* mode=argc>2?argv[2]:"all";bool q=strcmp(mode,"horn")&&strcmp(mode,"wail"),hh=strcmp(mode,"siren")&&strcmp(mode,"wail"),ww=strcmp(mode,"siren")&&strcmp(mode,"horn")&&strcmp(mode,"legacy");
 int16_t pcm[512];
 for(int i=0;i<384000;){
  int n=std::min(256,384000-i);
  for(int edge:{8000,8256,240000,240256,272000,272256,352000,352256,16000,32000,48000,64000,96000,112000,128000,160000,192000,208000,224000,288000,320000})if(i<edge&&i+n>edge)n=edge-i;
  bool p=i>=32000&&i<192000,b=i>=288000&&i<320000;
  bool v=(i>=16000&&i<32000)||(i>=64000&&i<96000)||(i>=112000&&i<128000)||(i>=160000&&i<208000);
  bool button=(i>=8000&&i<8256)||(i>=240000&&i<240256)||(i>=272000&&i<272256)||(i>=352000&&i<352256);
  bool enabled=toggle.update(button);assert(enabled==((i>=8000&&i<240000)||(i>=272000&&i<352000)));
  auto t=std::chrono::steady_clock::now();
  bool power=p&&q;bool active=motor.update(power,b&&q,e.frequency());
  e.render(motor.powerEnabled(power),active,pcm,n);auto gains=PriorityMix::targets(e.frequency()/model::TOP,hh&&v);mixer.motor(pcm,n,gains.motor);if(hh)h.mix(v,pcm,n);
  auto w=std::chrono::steady_clock::now();if(ww)mixer.wail(wail,enabled,pcm,n,gains.wail);
  auto end=std::chrono::steady_clock::now();wailMs+=std::chrono::duration<double,std::micro>(end-w).count();
  double us=std::chrono::duration<double,std::micro>(end-t).count();worst=std::max(worst,us);ms+=us;
  for(int k=0;k<n;k++){assert(pcm[k*2]==pcm[k*2+1]);peak=std::max(peak,std::abs(int(pcm[k*2])));clips+=std::abs(int(pcm[k*2]))>=32767;}
  fwrite(pcm,4,n,out);i+=n;
 }
 fclose(out);printf("%s peak=%d clips=%ld host max=%.1fus total=%.2fms wail=%.2fms\n",mode,peak,clips,worst,ms/1000,wailMs/1000);assert(clips==0);
}
