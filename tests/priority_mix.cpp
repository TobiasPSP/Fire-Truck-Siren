#include "priority_mix.h"
#include <cassert>
#include <cstdio>
#include <cmath>
struct ConstantWail {int frames=0;void mix(bool,int16_t *p,int n){frames+=n;for(int i=0;i<n*2;i++)p[i]+=10000;}};
int main(){
 for(int i=0;i<=100;i++){
   auto g=PriorityMix::targets(i/100.,false);
   assert(g.motor==32768);
   assert(std::abs(g.wail-(i<5?32768:32768*(1-std::min(i/100.,.60))))<=1);
   auto h=PriorityMix::targets(i/100.,true);assert(h.motor==16384&&h.wail==std::min(16384,g.wail));
 }
 assert(PriorityMix::targets(.60,false).wail==PriorityMix::targets(1.,false).wail);
 assert(PriorityMix::targets(1.,true).wail==13107);
 PriorityMix m;ConstantWail w;int16_t p[512];
 auto fill=[&](){std::fill(p,p+512,10000);};
 fill();m.motor(p,256,16384);assert(p[0]>9900&&p[510]==5000);
 for(int i=1;i<256;i++)assert(p[2*i]<=p[2*i-2]);
 fill();m.motor(p,256,16384);for(auto x:p)assert(x==5000);
 fill();m.wail(w,true,p,256,0);assert(p[0]>19900&&p[510]==10000&&w.frames==256);
 fill();m.wail(w,true,p,256,0);for(auto x:p)assert(x==10000);assert(w.frames==512);
 fill();m.wail(w,true,p,256,16384);assert(p[0]<10050&&p[510]==15000);assert(w.frames==768);
 fill();m.wail(w,true,p,256,32768);assert(p[0]>15000&&p[510]==20000);
 puts("All RPM targets, non-cumulative horn ceiling, sample ramps, exact endpoints, muted phase continuity passed");
}
