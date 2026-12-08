#pragma once
#include "horn_data.h"
#include "horn_tables.h"
#include <algorithm>
#include <cstdint>
// All audio-rate operations: integer table lookup, multiply, and accumulate.
// Control state uses Q24, updated at 1 ms. Phase is unsigned modulo 2^32.
class HornEngine {
    static constexpr int Q=1<<24, BLOCK=32;
    int32_t gain[3]={}, releaseGain[3]={}, prevNominal[3]={};
    int releaseAge=1800, slice=horn_tables::COUNT-2;
    int32_t retrigger=0;
    static int32_t lerp(int32_t a,int32_t b,int32_t u){return a+(((b-a)*u)>>8);}
    // 8-bit fractions; all audio-rate work fits signed 32-bit arithmetic.
    static int32_t wave(int g,int k,uint32_t a,uint32_t b){
        if(g==0){const auto *t=horn_tables::G0[k];unsigned i=a>>24;return lerp(t[i],t[(i+1)&255],(a>>16)&255);}
        if(g==1){const auto *t=horn_tables::G1[k];unsigned i=b>>25;return lerp(t[i],t[(i+1)&127],(b>>17)&255);}
        const auto *t=horn_tables::G2[k];unsigned x=a>>25,y=b>>26;
        unsigned x2=(x+1)&127,y2=(y+1)&63;
        int u=(a>>17)&255,v=(b>>18)&255;
        return lerp(lerp(t[x*64+y],t[x*64+y2],v),lerp(t[x2*64+y],t[x2*64+y2],v),u);
    }
    static int32_t env(int g,int k,int u){
        const int32_t *t=g==0?horn_tables::ENV0:g==1?horn_tables::ENV1:horn_tables::ENV2;
        return t[k]+int32_t((int64_t(t[k+1]-t[k])*u)>>8);
    }
    int32_t f[2]={},s[2]={},pitchEnv[2]={},delay[2]={},noiseEnv[6]={};
    uint32_t phase[2]={},step[2]={};
    int noisePos[6]={},jitterPos[2]={};
    int silentMs=2000;
    bool wasOn=false;
    static int32_t mul(int32_t a,int32_t b){return int32_t((int64_t(a)*b)>>24);}
    static int32_t lookup(const int32_t* table,int32_t x){
        x=std::max(0,std::min(int(Q),x));int i=x>>16;if(i>=256)return table[256];
        return table[i]+int32_t((int64_t(table[i+1]-table[i])*(x&65535))>>16);
    }
    static int32_t release(int32_t a,int32_t c){return mul(a,c);}
    static int32_t rise(int32_t a,int32_t c){return Q-mul(Q-a,c);}
    void block(bool on,int16_t* stereo,int n){
        // Normal render path and tests use 32-sample control blocks.
        bool edge=on!=wasOn;
        if(!on&&silentMs>=1800&&!wasOn)return;
        if(on)silentMs=0;else ++silentMs;
        int32_t families[2]={};
        for(int j=0;j<2;j++){
            auto &g=horn_model::FAMILY[j];
            if(edge&&on){delay[j]=int((int64_t(g.delay)*(Q-std::max(f[j],s[j])))>>24);pitchEnv[j]=Q-std::max(f[j],s[j]);}
            else if(edge&&!on)pitchEnv[j]=f[j];
            uint32_t base=horn_model::BASE[j];
            int32_t shift=mul(on?g.pitchAttack:g.pitchRelease,pitchEnv[j]);
            step[j]=base+uint32_t(shift)+uint32_t(horn_model::JITTER[j][jitterPos[j]]);
            if(++jitterPos[j]==horn_model::JLEN[j])jitterPos[j]=0;
            pitchEnv[j]=mul(pitchEnv[j],on?horn_model::PITCH_ATTACK:horn_model::PITCH_RELEASE);
            if(on){if(delay[j]>0)--delay[j];else{f[j]=rise(f[j],g.attack);s[j]=rise(s[j],g.attack);}}
            else{f[j]=release(f[j],g.fast);s[j]=release(s[j],g.slow);}
            families[j]=mul(g.weight,f[j])+mul(Q-g.weight,s[j]);
        }
        int32_t cross=mul(mul(lookup(horn_model::SQRT,families[0]),lookup(horn_model::SQRT,families[1])),lookup(horn_model::POW35,std::min(families[0],families[1])));
        int32_t acc[BLOCK]={};
        int32_t nominal[3]={families[0],families[1],cross};
        if(edge&&!on){
            for(int g=0;g<3;g++)releaseGain[g]=gain[g];
            releaseAge=0;slice=0;retrigger=0;
        }
        if(edge&&on)retrigger=releaseAge<1800?Q:0;
        const int prevAge=releaseAge;
        if(!on||retrigger>0)releaseAge=std::min(1800,releaseAge+1);
        while(slice<horn_tables::COUNT-2&&prevAge>=horn_tables::TIMES[slice+1])++slice;
        const int span=horn_tables::TIMES[slice+1]-horn_tables::TIMES[slice];
        const int u0=std::max(0,std::min(256,(prevAge-horn_tables::TIMES[slice])*256/span));
        const int u1=std::max(0,std::min(256,(releaseAge-horn_tables::TIMES[slice])*256/span));
        const int32_t r0=retrigger;
        if(on){retrigger=mul(retrigger,horn_model::RETRIGGER);if(retrigger<4096)retrigger=0;}
        uint32_t a=phase[0],b=phase[1];
        // At most six interpolated group surfaces for release; no partial loop.
        int32_t normal0[3],normal1[3],tail0[3],tail1[3];
        for(int g=0;g<3;g++){
            normal0[g]=on?mul(Q-r0,prevNominal[g])>>9:0;
            normal1[g]=on?mul(Q-retrigger,nominal[g])>>9:0;
            tail0[g]=(!on||r0)?mul(releaseGain[g],on?r0:Q)>>9:0;
            tail1[g]=(!on||retrigger)?mul(releaseGain[g],on?retrigger:Q)>>9:0;
        }
        int32_t normal[3],tail[3],dn[3],dt[3];
        for(int g=0;g<3;g++){
            normal[g]=normal0[g]*256;tail[g]=tail0[g]*256;
            dn[g]=(normal1[g]-normal0[g])*256/n;dt[g]=(tail1[g]-tail0[g])*256/n;
        }
        int32_t frac=u0*256,du=(u1-u0)*256/n;
        for(int i=0;i<n;i++){
            int32_t sum=0;
            int u=frac>>8;frac+=du;
            for(int g=0;g<3;g++){
                if(on){
                    int w=normal[g]>>8;normal[g]+=dn[g];
                    if(w)sum+=(wave(g,0,a,b)*w)>>15;
                }
                if(tail0[g]||tail1[g]){
                    int w=tail[g]>>8;tail[g]+=dt[g];
                    sum+=(lerp(wave(g,slice,a,b),wave(g,slice+1,a,b),u)*w)>>15;
                }
            }
            acc[i]=sum*64;
            a+=step[0];b+=step[1];
        }
        for(int g=0;g<3;g++){
            int32_t residual=mul(releaseGain[g],env(g,slice,u1));
            gain[g]=on?mul(Q-retrigger,nominal[g])+mul(retrigger,residual):residual;
            prevNominal[g]=nominal[g];
        }
        int32_t e=std::max(families[0],families[1]);
        for(int j=0;j<6;j++){
            int32_t target=on?e:lookup(horn_model::NOISE_ENV[j],e);
            int32_t a=noiseEnv[j],da=(target-a)/n;int pos=noisePos[j];
            for(int i=0;i<n;i++){acc[i]+=(int32_t(horn_model::NOISE[j][pos])*(a>>9))>>9;a+=da;if(++pos==horn_model::LENGTH[j])pos=0;}
            noisePos[j]=pos;noiseEnv[j]=target;
        }
        phase[0]+=step[0]*uint32_t(n);phase[1]+=step[1]*uint32_t(n);
        wasOn=on;
        // Conservative horn level; Q2 is unchanged. Wider accumulator before saturation.
        for(int i=0;i<n;i++){int32_t mixed=int32_t(stereo[2*i])+((acc[i]*3)>>8);mixed=std::max(-32768,std::min(32767,mixed));stereo[2*i]=stereo[2*i+1]=int16_t(mixed);}
        if(!on&&silentMs>=1800){
            for(int j=0;j<3;j++)gain[j]=releaseGain[j]=prevNominal[j]=0;
            releaseAge=1800;retrigger=0;
            for(int j=0;j<2;j++)f[j]=s[j]=pitchEnv[j]=0;
            for(auto &v:noiseEnv)v=0;
        }
    }
public:
    void mix(bool on,int16_t* stereo,int frames){while(frames){int n=std::min(frames,int(BLOCK));block(on,stereo,n);stereo+=2*n;frames-=n;}}
};
