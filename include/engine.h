#pragma once
#include "model_data.h"
#include "motor_profile.h"
#include <cmath>
#include <cstdint>
#include <algorithm>
// Mechanical Q2 acoustic engine
// -----------------------------
// The offline model describes a family of rotor-synchronous waveforms at different
// speeds, not a recording to replay. Two-dimensional interpolation reconstructs the
// timbre as the virtual rotor accelerates or coasts. One continuous phase controls
// the whole waveform, keeping harmonic and modulation relationships coherent.
// The 32 kHz inner loop is intentionally small: move expensive floating-point
// motor equations, gain curves and table-row selection to 1 ms control blocks.
class Engine {
    // All audio-rate DSP uses 32-bit fixed-point arithmetic on the S2.
    // Floating point is restricted to motor/control updates once per block.
    // External delay-ring storage lets setup choose internal RAM first and PSRAM
    // only if necessary. A signed 16-bit delay sample saves memory and bandwidth;
    // only recent dry audio, not the entire generated signal, needs to be retained.
    int16_t *ring;
    // f is the acoustic fundamental in Hz, proportional to rotor RPM.
    // Physical speed and oscillator phase are different states: changing speed
    // changes the phase increment, never the existing phase.
    double f=0;
    // Final natural coast ramp, timed in rendered audio seconds.
    double lowElapsed=0.;
    bool lowStarted=false;
    uint32_t phase=0, step=0;
    int row=0, frac=0, lowGain=16384, wetGain[2]={}, noiseGain[model::BANDS]={};
    int prevIn[model::TAPS]={}, prevOut[model::TAPS]={}, noisePos[model::BANDS]={};
    int pos=0, remaining=0;
    // The phase accumulator is a fixed-point table address, not a float angle.
    // 20 fractional bits carry sub-sample phase precision; the upper 12 fractional
    // bits are sufficient for linear interpolation. Explicit wrap supports a
    // non-power-of-two table length without modulo in the audio-rate loop.
    static constexpr int PHASE_BITS=20;
    static constexpr uint32_t PHASE_WRAP=uint32_t(model::N)<<PHASE_BITS;
    static int interpolate(int a,int b,int x){return a+((b-a)*x>>12);}
    template<size_t N> static double curve(const float (&a)[N][2],double hz){
        for(size_t i=1;i<N;i++)if(hz<=a[i][0])return a[i-1][1]+(a[i][1]-a[i-1][1])*(hz-a[i-1][0])/(a[i][0]-a[i-1][0]);
        return a[N-1][1];
    }
    static int16_t sat(int x){return (int16_t)std::max(-32768,std::min(32767,x));}
public:
    // At 32 kHz, 32 samples = 1 ms. This keeps changes in speed/timbre small
    // while amortizing exp(), pow() and curve interpolation over 32 samples.
    static constexpr int BLOCK=32;
    // Only allocate the longer delay history when the optional long-echo group
    // is enabled. The ordinary reflection group needs far less RAM.
    static constexpr int RING=model::ECHO>0?model::RING:model::SHORT_RING;
    explicit Engine(int16_t *buffer,double initialHz=0):ring(buffer),f(initialHz){std::fill(ring,ring+RING,0);}
    double frequency() const{return f;}
    void begin(bool power,bool brake,int count=BLOCK){
        // Use elapsed audio time rather than wall-clock loop timing: the physical
        // trajectory is reproducible in desktop renders and on the target.
        const double dt=double(count)/model::FS;
        double next;
        if(power&&!brake){
            lowElapsed=0.;lowStarted=false;
            // Analytic solution for the calibrated acceleration law. The speed-dependent
            // term reduces acceleration as the rotor approaches its terminal speed;
            // neither a linear RPM ramp nor an arbitrary fixed duration reproduces this.
            // Solving once per control block avoids a per-sample differential equation.
            if(model::TOP<=0)next=0;
            else{
                const double k=model::ACCEL_SHAPE,v=f/model::TOP;
                const double e=std::exp((1+k)*dt/model::TAU);
                const double q=(1+k*v)*e, z=1-v;
                next=model::TOP*(q-z)/(q+k*z);
            }
        }
        else {
            // The acoustic model is independent of the coast law. A small
            // control-rate solver implements the listening-approved low-speed
            // drag increase; the phase accumulator and waveform bank stay intact.
            // The final ramp applies only during uninterrupted passive coast.
            // Power, active braking and standstill reset its timer.
            if(brake || f<=model::STOP || f>model::TOP*motor_profile::FINAL_RAMP_START){
                lowElapsed=0.;lowStarted=false;
            }else lowStarted=true;
            next=motor_profile::coast(f,model::TOP,dt,brake,model::STOP,lowElapsed,lowStarted);
            if(lowStarted)lowElapsed=std::min(motor_profile::FINAL_RAMP_SECONDS,lowElapsed+dt);
            if(next==0.){lowElapsed=0.;lowStarted=false;}
            if(next<model::STOP)next=0;
        }
        // Integral of speed approximated by trapezoidal rule over 1ms.
        // Fixed-point phase never resets on button changes.
        double hz=(f+next)*.5;
        step=uint32_t(std::llround(hz*PHASE_WRAP/(model::PERIOD*model::FS)));
        // The waveform bank spans the calibrated frequency range. Clamp the row
        // index, then retain a fractional position so the harmonic spectrum morphs
        // between adjacent rows rather than switching abruptly.
        double r=std::max(0.,std::min(double(model::ROWS-1),(hz-model::LO)*(model::ROWS-1)/(model::HI-model::LO)));
        row=std::min(int(r),model::ROWS-2);frac=int((r-row)*4096+.5);
        // Below the lowest measured table row, fade the signal with a power law
        // instead of extrapolating the spectrum. Evaluate that law and the fitted
        // reflection gain curves at control rate; store quantized gains for DSP.
        lowGain=int(16384*std::pow(std::min(1.,hz/model::LO),model::LOW_EXP)+.5);
        wetGain[0]=int(16384*model::REFLECT*curve(model::CURVE0,hz)+.5);
        wetGain[1]=int(16384*model::ECHO*curve(model::CURVE1,hz)+.5);
        for(int h=0;h<model::BANDS;h++)noiseGain[h]=int(8192*(model::NOISE[row][h]+(model::NOISE[row+1][h]-model::NOISE[row][h])*frac/4096.)+.5);
        f=next;remaining=count;
    }
    int16_t sample(){
        // Bilinear interpolation: two phase samples in each of two speed rows.
        // Four table reads replace evaluation of many sinusoidal partials and their
        // modulations. The phase and speed fractions are independent, preventing
        // the audible stepping of nearest-neighbor table lookup.
        int i=phase>>PHASE_BITS,k=i+1;if(k==model::N)k=0;
        int b=(phase & ((1u<<PHASE_BITS)-1))>>(PHASE_BITS-12);
        int u=interpolate(model::TABLE[row][i],model::TABLE[row][k],b);
        int v=interpolate(model::TABLE[row+1][i],model::TABLE[row+1][k],b);
        int dry=interpolate(u,v,frac);
        // Independent prefiltered synthetic band textures carry aperiodic energy
        // missing from the coherent waveform. Runtime only scales and wraps them;
        // no random generator, FFT or per-band noise filter is needed here.
        for(int h=0;h<model::BANDS;h++){
            dry+=(model::NOISE_TEXTURE[h][noisePos[h]]*noiseGain[h])>>12;
            if(++noisePos[h]==model::NOISE_LENGTH[h])noisePos[h]=0;
        }
        dry=(dry*lowGain)>>14;
        // Store dry sound before adding any reflections. Feed-forward delay taps
        // create the environmental body without recirculating a potentially unstable
        // feedback signal. The separate wet groups allow short reflections and long
        // echoes to be configured independently.
        ring[pos]=sat(dry);
        int wet[2]={};
        for(int t=0;t<model::TAPS;t++){
            const auto &q=model::TAP[t];
            if(q.group==1&&model::ECHO==0)continue;
            // Circular indexing replaces copying or shifting delay-line samples.
            // Each delay has a small causal first-order filter to shape its spectrum;
            // precomputed coefficients make the recurrence integer multiply/shift only.
            int idx=pos-q.delay;if(idx<0)idx+=RING;
            int x=ring[idx], y=(q.b0*x+q.b1*prevIn[t]-q.a1*prevOut[t])>>14;
            prevIn[t]=x;prevOut[t]=y;
            wet[q.group]+=(q.gain*y)>>14;
        }
        if(++pos==RING)pos=0;
        int output=dry+((wetGain[0]*wet[0])>>14)+((wetGain[1]*wet[1])>>14);
        phase+=step;if(phase>=PHASE_WRAP)phase-=PHASE_WRAP;
        --remaining;
        // Internal signal Q13, output signed 16-bit. No float in sample().
        constexpr int volume=int(model::GAIN*16384+.5f);
        return sat((output*volume)>>12);
    }
    void render(bool power,bool brake,int16_t *stereo,int frames){
        // The outer I2S block may be bigger than a control block. Split it here so
        // the simulator evolves at 1 ms resolution independent of DMA buffer size.
        // Identical left/right samples permit a mono I2S amplifier to use either.
        while(frames){int n=frames<BLOCK?frames:BLOCK;begin(power,brake,n);
            for(int i=0;i<n;i++){int16_t s=sample();*stereo++=s;*stereo++=s;}
            frames-=n;
        }
    }
};
