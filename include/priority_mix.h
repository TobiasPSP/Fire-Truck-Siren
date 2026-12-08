#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
// Output amplitude gains, not power. Q15 unity = 32768.
// All audio-rate calculations use integer arithmetic.
class PriorityMix {
public:
    static constexpr int UNITY=32768, HALF=16384, BLOCK=256;
    struct Targets {int motor,wail;};
    static Targets targets(double rpmFraction,bool horn){
        double r=std::max(0.,std::min(1.,rpmFraction));
        const int rpmGain=r<.05?UNITY:int((1.-std::min(r,.60))*UNITY+.5);
        // Horn is a 50% ceiling, never multiplicative and never boosts the wail.
        return horn?Targets{HALF,(rpmGain<HALF?rpmGain:HALF)}:Targets{UNITY,rpmGain};
    }
private:
    int motorGain=UNITY,wailGain=UNITY;
    int16_t scratch[BLOCK*2]={};
    static int scale(int sample,int gain){return sample*gain/UNITY;}
    // Interpolate linearly from previous endpoint to new target over each audio block.
    // Q8 accumulator avoids audio-rate division other than power-of-two scaling.
    struct Ramp {
        int32_t value,step;
        Ramp(int from,int to,int n):value(from*256),step((to-from)*256/n){}
        int next(){value+=step;return value/256;}
    };
public:
    void motor(int16_t *pcm,int n,int target){
        if(motorGain==UNITY&&target==UNITY)return;
        Ramp ramp(motorGain,target,n);
        for(int i=0;i<n;i++){
            int g=(i==n-1)?target:ramp.next();
            pcm[2*i]=pcm[2*i+1]=int16_t(scale(pcm[2*i],g));
        }
        motorGain=target;
    }
    template<class Wail> void wail(Wail &voice,bool enabled,int16_t *pcm,int n,int target){
        // Fast path preserves original mixing exactly when no attenuation is needed.
        if(wailGain==UNITY&&target==UNITY){voice.mix(enabled,pcm,n);return;}
        std::memset(scratch,0,size_t(n)*2*sizeof(int16_t));
        voice.mix(enabled,scratch,n); // Keep phase and reflections running even at 0% gain.
        Ramp ramp(wailGain,target,n);
        for(int i=0;i<n;i++){
            int g=(i==n-1)?target:ramp.next();
            int mixed=int(pcm[2*i])+scale(scratch[2*i],g);
            pcm[2*i]=pcm[2*i+1]=int16_t(std::max(-32768,std::min(32767,mixed)));
        }
        wailGain=target;
    }
};
