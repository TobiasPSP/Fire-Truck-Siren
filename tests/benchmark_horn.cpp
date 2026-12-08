#include "horn_engine.h"
#include <chrono>
#include <cstdio>
int main(){double times[2]={};long long sum=0;for(int rep=0;rep<20;rep++){HornEngine h;int16_t p[512];for(int i=0;i<500;i++){bool on=i<250;for(auto &v:p)v=0;auto t=std::chrono::steady_clock::now();h.mix(on,p,256);times[!on]+=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-t).count();sum+=p[200];}}printf("mean steady/attack %.2f us release/silence %.2f us checksum %lld\n",times[0]/5000,times[1]/5000,sum);}
