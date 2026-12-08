#include "engine.h"
#include "priority_mix.h"
#include "horn_engine.h"
#include "motor_control.h"
#include "wail_engine.h"
#include <vector>
#include <cassert>
#include <cstdio>
#include <chrono>
int main(){
 std::vector<int16_t> ring(Engine::RING);Engine e(ring.data());HornEngine h;WailEngine w;MotorControl m;WailToggle toggle;PriorityMix mixer;
 uint32_t rng=42;bool p=false,b=false,horn=false,button=false;int peak=0;long clipped=0;double sum=0,ws=0,max=0;
 int16_t pcm[512];
 for(int k=0;k<7500;k++){
  // Long overlap, then pseudorandom held/released inputs, finally complete stop.
  if(k<2000){p=true;horn=true;button=(k==0);}
  else if(k<7000){if(k%17==0){rng=1664525u*rng+1013904223u;p=(rng>>30)&1;horn=(rng>>29)&1;b=(rng>>28)&1;button=(rng>>27)&1;}}
  else {p=false;horn=false;b=true;button=false;}
  auto a=std::chrono::steady_clock::now();bool active=m.update(p,b,e.frequency());e.render(m.powerEnabled(p),active,pcm,256);auto gains=PriorityMix::targets(e.frequency()/model::TOP,horn);mixer.motor(pcm,256,gains.motor);h.mix(horn,pcm,256);
  auto c=std::chrono::steady_clock::now();mixer.wail(w,toggle.update(button),pcm,256,gains.wail);auto d=std::chrono::steady_clock::now();
  double us=std::chrono::duration<double,std::micro>(d-a).count();sum+=us;max=std::max(max,us);ws+=std::chrono::duration<double,std::micro>(d-c).count();
  for(int j=0;j<512;j++){int v=std::abs(int(pcm[j]));peak=std::max(peak,v);if(v>=32767)clipped++;}
 }
 printf("60 s stress: peak %d / 32767, clipped %ld; host mean %.2f us/block, wail %.2f us/block, max %.2f us\n",peak,clipped,sum/7500,ws/7500,max);assert(!clipped);
 // Verify held button, second press, and finite off-tail.
 WailToggle t;assert(t.update(true));assert(t.update(true));assert(t.update(false));assert(!t.update(true));assert(!t.update(true));assert(!t.update(false));assert(t.update(true));
 WailEngine z;for(int k=0;k<100;k++){for(auto &v:pcm)v=0;z.mix(true,pcm,256);}
 for(int k=0;k<20;k++){for(auto &v:pcm)v=0;z.mix(false,pcm,256);}for(auto v:pcm)assert(v==0);
}
