#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
// Output amplitude gains, not power. Q15 unity = 32768.
// All audio-rate calculations use integer arithmetic.
// Mixing is deliberately separate from synthesis. Priority affects only the
// audible amplitude, never rotor speed, oscillator phase or reflection state.
// The rules are non-cumulative: horn gain is a ceiling, not a second factor.
// Consequently activating the horn can never make an already-ducked wail louder.
class PriorityMix {
public:
    static constexpr int UNITY=32768, HALF=16384, BLOCK=256;
    struct Targets {int motor,wail;};
    static Targets targets(double rpmFraction,bool horn){
        // Calculate the control-rate gains once per block. The 5% dead band avoids
        // ducking at nearly stationary speed; the 60% ceiling preserves at least 40%
        // of the wail at full mechanical speed. Floating-point work stays outside
        // the sample loop.
        double r=std::max(0.,std::min(1.,rpmFraction));
        const int rpmGain=r<.05?UNITY:int((1.-std::min(r,.60))*UNITY+.5);
        // Horn is a 50% ceiling, never multiplicative and never boosts the wail.
        return horn?Targets{HALF,(rpmGain<HALF?rpmGain:HALF)}:Targets{UNITY,rpmGain};
    }
private:
    int motorGain=UNITY,wailGain=UNITY;
    // One reusable stereo block is enough to isolate the wail from the already
    // mixed motor and horn. No heap allocation, per-voice frame history or
    // additional audio buffer is needed in the time-critical loop.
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
        // Apply motor gain BEFORE adding horn. Scaling the mixed buffer later would
        // also reduce the priority voice, defeating the acoustic hierarchy.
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
        // When ducking is required, render the wail alone into scratch and add
        // its scaled output to the existing mix. This attenuates dry and reflections
        // together without tampering with the engine's internal filter states.
        std::memset(scratch,0,size_t(n)*2*sizeof(int16_t));
        voice.mix(enabled,scratch,n); // Keep phase and reflections running even at 0% gain.
        Ramp ramp(wailGain,target,n);
        for(int i=0;i<n;i++){
            // Force the final sample to the exact target: fixed-point step rounding
            // cannot accumulate across blocks. Use a wider sum then saturate only at
            // the PCM boundary; both stereo channels remain identical.
            int g=(i==n-1)?target:ramp.next();
            int mixed=int(pcm[2*i])+scale(scratch[2*i],g);
            pcm[2*i]=pcm[2*i+1]=int16_t(std::max(-32768,std::min(32767,mixed)));
        }
        wailGain=target;
    }
};
