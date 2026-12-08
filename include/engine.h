#pragma once
#include "model_data.h"
#include <cmath>
#include <cstdint>
#include <algorithm>
class Engine {
    // All audio-rate DSP uses 32-bit fixed-point arithmetic on the S2.
    // Floating point is restricted to motor/control updates once per block.
    int16_t *ring;
    double f=0, coastGain=1;
    uint32_t phase=0, step=0;
    int row=0, frac=0, lowGain=16384, wetGain[2]={}, noiseGain[model::BANDS]={};
    int prevIn[model::TAPS]={}, prevOut[model::TAPS]={}, noisePos[model::BANDS]={};
    int pos=0, remaining=0;
    static constexpr int PHASE_BITS=20;
    static constexpr uint32_t PHASE_WRAP=uint32_t(model::N)<<PHASE_BITS;
    static int interpolate(int a,int b,int x){return a+((b-a)*x>>12);}
    template<size_t N> static double curve(const float (&a)[N][2],double hz){
        for(size_t i=1;i<N;i++)if(hz<=a[i][0])return a[i-1][1]+(a[i][1]-a[i-1][1])*(hz-a[i-1][0])/(a[i][0]-a[i-1][0]);
        return a[N-1][1];
    }
    static int16_t sat(int x){return (int16_t)std::max(-32768,std::min(32767,x));}
public:
    static constexpr int BLOCK=32;
    static constexpr int RING=model::ECHO>0?model::RING:model::SHORT_RING;
    explicit Engine(int16_t *buffer,double initialHz=0):ring(buffer),f(initialHz){std::fill(ring,ring+RING,0);}
    double frequency() const{return f;}
    void begin(bool power,bool brake,int count=BLOCK){
        const double dt=double(count)/model::FS;
        double next;
        if(power&&!brake){
            if(model::TOP<=0)next=0;
            else{
                const double k=model::ACCEL_SHAPE,v=f/model::TOP;
                const double e=std::exp((1+k)*dt/model::TAU);
                const double q=(1+k*v)*e, z=1-v;
                next=model::TOP*(q-z)/(q+k*z);
            }
        }
        else {
            double b=model::B+(brake?model::BRAKE:0), decay=std::exp(-b*dt);
            next=f*decay/(1+model::C/b*f*(1-decay));
            if(next<model::STOP)next=0;
        }
        // Integral of speed approximated by trapezoidal rule over 1ms.
        // Fixed-point phase never resets on button changes.
        double hz=(f+next)*.5;
        step=uint32_t(std::llround(hz*PHASE_WRAP/(model::PERIOD*model::FS)));
        double r=std::max(0.,std::min(double(model::ROWS-1),(hz-model::LO)*(model::ROWS-1)/(model::HI-model::LO)));
        row=std::min(int(r),model::ROWS-2);frac=int((r-row)*4096+.5);
        double targetGain=1;
        if(!power&&!brake&&model::COAST_FADE_START_HZ>model::COAST_FADE_END_HZ){
            const double x=std::max(0.,std::min(1.,(hz-model::COAST_FADE_END_HZ)/
                (model::COAST_FADE_START_HZ-model::COAST_FADE_END_HZ)));
            targetGain=x*x*(3-2*x);
        }
        // Blend when power or brake changes so a low-speed restart does not click.
        coastGain+=(targetGain-coastGain)*std::min(1.,dt/.08);
        if(coastGain<1e-5)coastGain=0;
        lowGain=int(16384*coastGain*std::pow(std::min(1.,hz/model::LO),model::LOW_EXP)+.5);
        wetGain[0]=int(16384*model::REFLECT*curve(model::CURVE0,hz)+.5);
        wetGain[1]=int(16384*model::ECHO*curve(model::CURVE1,hz)+.5);
        for(int h=0;h<model::BANDS;h++)noiseGain[h]=int(8192*(model::NOISE[row][h]+(model::NOISE[row+1][h]-model::NOISE[row][h])*frac/4096.)+.5);
        f=next;remaining=count;
    }
    int16_t sample(){
        int i=phase>>PHASE_BITS,k=i+1;if(k==model::N)k=0;
        int b=(phase & ((1u<<PHASE_BITS)-1))>>(PHASE_BITS-12);
        int u=interpolate(model::TABLE[row][i],model::TABLE[row][k],b);
        int v=interpolate(model::TABLE[row+1][i],model::TABLE[row+1][k],b);
        int dry=interpolate(u,v,frac);
        for(int h=0;h<model::BANDS;h++){
            dry+=(model::NOISE_TEXTURE[h][noisePos[h]]*noiseGain[h])>>12;
            if(++noisePos[h]==model::NOISE_LENGTH[h])noisePos[h]=0;
        }
        dry=(dry*lowGain)>>14;
        ring[pos]=sat(dry);
        int wet[2]={};
        for(int t=0;t<model::TAPS;t++){
            const auto &q=model::TAP[t];
            if(q.group==1&&model::ECHO==0)continue;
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
        while(frames){int n=frames<BLOCK?frames:BLOCK;begin(power,brake,n);
            for(int i=0;i<n;i++){int16_t s=sample();*stereo++=s;*stereo++=s;}
            frames-=n;
        }
    }
};
