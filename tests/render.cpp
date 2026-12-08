#include "engine.h"
#include "motor_control.h"
#include "horn_engine.h"
#include <cstdio>
#include <vector>
#include <cassert>
#include <chrono>
#include <cstring>
int main(int argc,char**argv){
 std::vector<int16_t> ring(Engine::RING);Engine e(ring.data());HornEngine h;MotorControl motor;
 FILE* out=fopen(argv[1],"wb");assert(out);int peak=0;long clips=0;double worst=0,ms=0;
 bool hornOnly=argc>2&&strcmp(argv[2],"horn")==0, sirenOnly=argc>2&&strcmp(argv[2],"siren")==0;
 int16_t pcm[512];
 for(int i=0;i<384000;){
  int n=std::min(256,384000-i);
  for(int edge:{16000,32000,48000,64000,96000,112000,128000,160000,192000,208000,224000,288000,320000})if(i<edge&&i+n>edge)n=edge-i;
  bool p=i>=32000&&i<192000,b=i>=288000&&i<320000;
  bool v=(i>=16000&&i<32000)||(i>=64000&&i<96000)||(i>=112000&&i<128000)||(i>=160000&&i<208000);
  auto t=std::chrono::steady_clock::now();
  bool power=p&&!hornOnly;bool active=motor.update(power,b&&!hornOnly,e.frequency());
  e.render(motor.powerEnabled(power),active,pcm,n);if(!sirenOnly)h.mix(v,pcm,n);
  double us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-t).count();worst=std::max(worst,us);ms+=us;
  for(int k=0;k<n;k++){assert(pcm[k*2]==pcm[k*2+1]);peak=std::max(peak,std::abs(int(pcm[k*2])));clips+=std::abs(int(pcm[k*2]))>=32767;}
  fwrite(pcm,4,n,out);i+=n;
 }
 fclose(out);printf("peak=%d clips=%ld host max=%.1fus total=%.2fms\n",peak,clips,worst,ms/1000);assert(clips==0);
}
