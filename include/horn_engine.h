#pragma once
#include "horn_data.h"
#include "horn_tables.h"
#include <algorithm>
#include <cstdint>
// All audio-rate operations: integer table lookup, multiply, and accumulate.
// Control state uses Q24, updated at 1 ms. Phase is unsigned modulo 2^32.
// Pneumatic air horn: phase-family surface synthesis
// The fitted horn contains 153 phase-coherent partials built from two fundamental
// phase families. Evaluating every partial at every sample exceeded the S2 real-time
// budget, especially through the long release. The offline compiler instead sums
// them into two 1D waveforms and a 2D cross-family surface at 28 release snapshots.
// This is a compact numerical representation of a synthesized model, not recorded
// audio playback. It trades flash storage for much lower, bounded CPU demand.
class HornEngine {
    static constexpr int Q=1<<24, BLOCK=32;
    // Three groups correspond to family A, family B and cross-products.
    // Keep the actual previous output gains for an interrupted/retriggered blast.
    int32_t gain[3]={}, releaseGain[3]={}, prevNominal[3]={};
    int releaseAge=1800, slice=horn_tables::COUNT-2;
    int32_t retrigger=0;
    static int32_t lerp(int32_t a,int32_t b,int32_t u){return a+(((b-a)*u)>>8);}
    // 8-bit fractions; all audio-rate work fits signed 32-bit arithmetic.
    // Use high bits of the unsigned phase accumulators as table indices and
    // the next eight bits as interpolation fractions. Power-of-two dimensions
    // make wrapping a bit mask. Only cross-family terms need a 2D lookup;
    // separable terms avoid needless bilinear interpolation.
    static int32_t wave(int g,int k,uint32_t a,uint32_t b){
        if(g==0){const auto *t=horn_tables::G0[k];unsigned i=a>>24;return lerp(t[i],t[(i+1)&255],(a>>16)&255);}
        if(g==1){const auto *t=horn_tables::G1[k];unsigned i=b>>25;return lerp(t[i],t[(i+1)&127],(b>>17)&255);}
        const auto *t=horn_tables::G2[k];unsigned x=a>>25,y=b>>26;
        unsigned x2=(x+1)&127,y2=(y+1)&63;
        int u=(a>>17)&255,v=(b>>18)&255;
        return lerp(lerp(t[x*64+y],t[x*64+y2],v),lerp(t[x2*64+y],t[x2*64+y2],v),u);
    }
    // The scalar release envelope is energy-equivalent to the group surface.
    // It is used to capture residual energy on an interrupted release, not to
    // replace the richer spectral evolution of the release tables.
    static int32_t env(int g,int k,int u){
        const int32_t *t=g==0?horn_tables::ENV0:g==1?horn_tables::ENV1:horn_tables::ENV2;
        return t[k]+int32_t((int64_t(t[k+1]-t[k])*u)>>8);
    }
    int32_t f[2]={},s[2]={},pitchEnv[2]={},delay[2]={},noiseEnv[6]={};
    uint32_t phase[2]={},step[2]={};
    int noisePos[6]={},jitterPos[2]={};
    int silentMs=2000;
    bool wasOn=false;
    // Q24 preserves weak pressure tails. Wide intermediate products are used
    // at control rate only; the per-sample path below uses smaller integer gains
    // to avoid repeated 64-bit multiplication on a 32-bit MCU.
    static int32_t mul(int32_t a,int32_t b){return int32_t((int64_t(a)*b)>>24);}
    static int32_t lookup(const int32_t* table,int32_t x){
        x=std::max(0,std::min(int(Q),x));int i=x>>16;if(i>=256)return table[256];
        return table[i]+int32_t((int64_t(table[i+1]-table[i])*(x&65535))>>16);
    }
    static int32_t release(int32_t a,int32_t c){return mul(a,c);}
    static int32_t rise(int32_t a,int32_t c){return Q-mul(Q-a,c);}
    void block(bool on,int16_t* stereo,int n){
        // Normal render path and tests use 32-sample control blocks.
        // An inactive horn past the modeled release length costs almost nothing.
        // Do not reset on button release: residual pressure and pitch evolution are
        // what distinguish a pneumatic horn from an abruptly gated electronic tone.
        bool edge=on!=wasOn;
        if(!on&&silentMs>=1800&&!wasOn)return;
        if(on)silentMs=0;else ++silentMs;
        // Two pressure envelopes per phase family approximate fast/slow discharge.
        // A partially charged horn has a shorter attack delay on re-press, preserving
        // the impression of residual pressure rather than restarting from silence.
        int32_t families[2]={};
        for(int j=0;j<2;j++){
            auto &g=horn_model::FAMILY[j];
            if(edge&&on){delay[j]=int((int64_t(g.delay)*(Q-std::max(f[j],s[j])))>>24);pitchEnv[j]=Q-std::max(f[j],s[j]);}
            else if(edge&&!on)pitchEnv[j]=f[j];
            // Pitch evolves independently of amplitude. Deterministic low-rate jitter
            // is prepared offline and read at control rate, avoiding random generation
            // and filtering in the inner audio loop.
            uint32_t base=horn_model::BASE[j];
            int32_t shift=mul(on?g.pitchAttack:g.pitchRelease,pitchEnv[j]);
            step[j]=base+uint32_t(shift)+uint32_t(horn_model::JITTER[j][jitterPos[j]]);
            if(++jitterPos[j]==horn_model::JLEN[j])jitterPos[j]=0;
            pitchEnv[j]=mul(pitchEnv[j],on?horn_model::PITCH_ATTACK:horn_model::PITCH_RELEASE);
            if(on){if(delay[j]>0)--delay[j];else{f[j]=rise(f[j],g.attack);s[j]=rise(s[j],g.attack);}}
            else{f[j]=release(f[j],g.fast);s[j]=release(s[j],g.slow);}
            families[j]=mul(g.weight,f[j])+mul(Q-g.weight,s[j]);
        }
        // Cross-family amplitude emerges only when both families build pressure.
        // Tabulated nonlinear functions replace sqrt and fractional pow at runtime.
        int32_t cross=mul(mul(lookup(horn_model::SQRT,families[0]),lookup(horn_model::SQRT,families[1])),lookup(horn_model::POW35,std::min(families[0],families[1])));
        int32_t acc[BLOCK]={};
        int32_t nominal[3]={families[0],families[1],cross};
        // Capture the instantaneous group amplitudes at release. The release tables
        // then alter harmonic balance over time, rather than fading a static tint.
        // Re-press during release crossfades from residual sound into the live model.
        if(edge&&!on){
            for(int g=0;g<3;g++)releaseGain[g]=gain[g];
            releaseAge=0;slice=0;retrigger=0;
        }
        if(edge&&on)retrigger=releaseAge<1800?Q:0;
        const int prevAge=releaseAge;
        if(!on||retrigger>0)releaseAge=std::min(1800,releaseAge+1);
        // Snapshot times are dense at the beginning of release, sparse in the
        // slow tail. A monotonic cursor finds adjacent slices without scanning the
        // whole table for every sample.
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
        // Prepare the linear per-sample gain increments once, including transition
        // between residual release and newly driven pressure. At audio rate the
        // interpolators advance by addition rather than division.
        int32_t normal[3],tail[3],dn[3],dt[3];
        for(int g=0;g<3;g++){
            normal[g]=normal0[g]*256;tail[g]=tail0[g]*256;
            dn[g]=(normal1[g]-normal0[g])*256/n;dt[g]=(tail1[g]-tail0[g])*256/n;
        }
        int32_t frac=u0*256,du=(u1-u0)*256/n;
        // The hot loop combines at most three group waveforms and their adjacent
        // release snapshots, independent of the original 153 partials. The same
        // phase coordinates drive every surface, retaining relative harmonic phase.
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
        // Noise is pre-shaped into six frequency bands offline, then amplitude
        // modulated with fitted pressure-dependent envelopes. This adds realistic
        // broadband texture at the cost of a few multiply-adds, not live filters.
        for(int j=0;j<6;j++){
            int32_t target=on?e:lookup(horn_model::NOISE_ENV[j],e);
            int32_t a=noiseEnv[j],da=(target-a)/n;int pos=noisePos[j];
            for(int i=0;i<n;i++){acc[i]+=(int32_t(horn_model::NOISE[j][pos])*(a>>9))>>9;a+=da;if(++pos==horn_model::LENGTH[j])pos=0;}
            noisePos[j]=pos;noiseEnv[j]=target;
        }
        // Advance persistent phases by the actual number of generated samples.
        // Unsigned overflow gives the desired wrap; the waveform is not restarted
        // at every block or on a button edge.
        phase[0]+=step[0]*uint32_t(n);phase[1]+=step[1]*uint32_t(n);
        wasOn=on;
        // Conservative horn level; Q2 is unchanged. Wider accumulator before saturation.
        for(int i=0;i<n;i++){int32_t mixed=int32_t(stereo[2*i])+((acc[i]*3)>>8);mixed=std::max(-32768,std::min(32767,mixed));stereo[2*i]=stereo[2*i+1]=int16_t(mixed);}
        // Once the modeled tail ends, clear pressure state so later activation
        // starts from a genuinely discharged horn. The early exit above then avoids
        // computing inaudible noise and waveforms indefinitely.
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
