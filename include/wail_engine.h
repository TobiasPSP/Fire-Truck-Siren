#pragma once
#include "wail_data.h"
#include <algorithm>
#include <cstdint>
// GPIO3 rising edges toggle a persistent independent voice.
class WailToggle {
    bool last=false,on=false;
public:
    bool update(bool level){if(level&&!last)on=!on;last=level;return on;}
    bool enabled()const{return on;}
};
// Electronic wail: independently evolving pattern and oscillator
// The model compiler folds nine measured harmonic envelopes and phases into
// 128 periodic pattern rows of 256 phase samples. A 2D interpolator recovers
// the changing timbre without nine sine oscillators per sample. This makes
// the additional voice viable alongside the Q2 and horn on the single-core S2.
class WailEngine {
    // All DSP fixed-point; no floating point or unbounded loops.
    int16_t ring[wail_model::RING]={};
    struct State {int32_t x1=0,x2=0,y1=0,y2=0;};
    State state[wail_model::TAPS][2]={};
    // The 32-bit pattern position evolves at a constant repetition rate; the
    // 24-bit oscillator phase evolves at the frequency selected by that pattern.
    // Separating them preserves phase continuity while pitch sweeps up and down.
    uint32_t pattern=0,phase=0;
    int pos=0, gate=0, tail=0;
    // 256-sample attack/release gate corresponds to 8 ms; the longer tail
    // keeps the environmental delay taps alive after the dry signal fades.
    static constexpr int GATE_MAX=256, TAIL=4096;
    static int32_t lerp(int32_t a,int32_t b,int32_t f){return a+((b-a)*f>>8);}
    static int32_t filter(int32_t x,const wail_model::Stage &q,State &s){
        // Q14 coefficients, Q13 audio. Clamp stage to int16 range for arithmetic headroom.
        int32_t y=(q.b0*x+q.b1*s.x1+q.b2*s.x2-q.a1*s.y1-q.a2*s.y2)>>14;
        y=std::max(-16384,std::min(16383,y));s.x2=s.x1;s.x1=x;s.y2=s.y1;s.y1=y;return y;
    }
    void reset(){std::fill(ring,ring+wail_model::RING,0);for(auto &tap:state)for(auto &s:tap)s=State{};pattern=phase=0;pos=0;}
public:
    void mix(bool on,int16_t *pcm,int frames){
        // Skip a genuinely inactive voice, but continue processing the delay
        // history until the tail is complete. A mixer attenuation is not a toggle:
        // the caller still runs this engine even when ducked.
        if(!on&&!tail&&!gate)return;
        for(int i=0;i<frames;i++){
            if(on){gate=std::min(int(GATE_MAX),gate+1);tail=TAIL;}
            else if(gate){--gate;}
            else if(tail){--tail;if(!tail){reset();return;}}
            else return;
            // Use bit extraction instead of floating-point time or phase conversion.
            // Wrap both interpolation axes with masks (128 rows, 256 phase positions).
            // The two adjacent rows interpolate smoothly through the cyclic pattern seam.
            unsigned row=pattern>>25,next=(row+1)&127,rt=(pattern>>17)&255;
            unsigned p=(phase>>16)&255,p2=(p+1)&255,pf=(phase>>8)&255;
            int32_t a=lerp(wail_model::TABLE[row][p],wail_model::TABLE[row][p2],pf);
            int32_t b=lerp(wail_model::TABLE[next][p],wail_model::TABLE[next][p2],pf);
            // The gate is applied before the delay ring, so release stops feeding
            // reflections while existing reflected energy fades naturally.
            int32_t dry=(lerp(a,b,rt)*gate)>>8;
            ring[pos]=int16_t(dry);
            int32_t wet=0;
            // Three short, lowpass-filtered feed-forward delay taps reproduce acoustic
            // space. Each uses a two-stage fixed-point IIR cascade with independent state.
            // This is much cheaper than convolution with a long room impulse response.
            for(int j=0;j<wail_model::TAPS;j++){
                const auto &tap=wail_model::TAP[j];
                int idx=pos-tap.delay;if(idx<0)idx+=wail_model::RING;
                int32_t v=filter(ring[idx],tap.filter[0],state[j][0]);
                v=filter(v,tap.filter[1],state[j][1]);wet+=(v*tap.gain)>>14;
            }
            // Wet gain evolves with the wail pattern. Sum dry and wet before the
            // output gain; the external mixer can attenuate the entire voice coherently.
            int32_t g=lerp(wail_model::WET[row],wail_model::WET[next],rt);
            int32_t out=((dry+((wet*g)>>14))*wail_model::OUTPUT_GAIN)>>15;
            int32_t mixed=int32_t(pcm[2*i])+out;
            mixed=std::max(-32768,std::min(32767,mixed));pcm[2*i]=pcm[2*i+1]=int16_t(mixed);
            if(++pos==wail_model::RING)pos=0;
            // Advance phase using the interpolated frequency of the current pattern
            // position. Keep the oscillator and pattern state even while ducking, so
            // restoring the voice cannot restart its wail cycle or introduce a click.
            phase=(phase+uint32_t(lerp(wail_model::STEP[row],wail_model::STEP[next],rt)))&0xffffff;
            pattern+=wail_model::PATTERN_STEP;
        }
    }
};
