#include "engine.h"
#include "motor_control.h"
#include <vector>
#include <cstdio>
#include <cassert>
#include <cmath>
int main(int argc,char**argv){
    std::vector<int16_t> ring(Engine::RING);
    FILE* out=fopen(argv[1],"wb");assert(out);
    double last=0;
    for(double start:{200.,400.,650.,900.,1045.}){
        Engine e(ring.data(),start);MotorControl motor;
        int16_t pcm[64];int ms=0;
        // Hold natural tone for 400 ms before the one-shot brake pulse.
        for(int i=0;i<400;i++){e.begin(false,false);for(int k=0;k<32;k++){pcm[2*k]=pcm[2*k+1]=e.sample();}fwrite(pcm,4,32,out);}
        double actual=e.frequency();
        while(e.frequency()>0&&ms<5000){
            bool brake=motor.update(false,ms==0,e.frequency());
            assert(brake);double old=e.frequency();
            e.render(false,brake,pcm,32);
            assert(e.frequency()<old);fwrite(pcm,4,32,out);ms++;
        }
        assert(e.frequency()==0&&ms>last);last=ms;
        assert(!motor.update(false,false,e.frequency()));
        printf("initial %.0f Hz (at brake %.1f): stop %.3f s\n",start,actual,ms/1000.);
        for(int i=0;i<600;i++){e.render(false,false,pcm,32);fwrite(pcm,4,32,out);}
    }
    fclose(out);
    // Brake latch cancels on fresh power press, even if brake stays held.
    Engine e(ring.data(),650);MotorControl m;int16_t pcm[64];
    assert(m.update(false,true,e.frequency()));e.render(false,true,pcm,32);
    double before=e.frequency();assert(!m.update(true,true,before));e.render(true,false,pcm,32);assert(e.frequency()>before);

    // Toggle on/off/on, without resetting phase or RPM.
    Engine t(ring.data(),900); MotorControl toggle;
    assert(toggle.update(false,true,t.frequency()));
    for(int k=0;k<200;k++){assert(toggle.update(false,k==0,t.frequency()));t.render(false,true,pcm,32);}
    double f=t.frequency();assert(!toggle.update(false,true,f));
    t.render(false,false,pcm,32);
    assert(t.frequency()<f&&f-t.frequency()<0.15); // passive coast only
    assert(!toggle.update(false,true,t.frequency())); // held button does not retrigger
    assert(!toggle.update(false,false,t.frequency()));
    assert(toggle.update(false,true,t.frequency()));
    // Automatic release at zero, even when brake button stays held.
    assert(!toggle.update(false,true,0));assert(!toggle.braking());
    assert(!toggle.update(false,true,0));assert(!toggle.update(false,false,0));
    // Stationary brake press cannot arm a future brake.
    assert(!toggle.update(false,true,0));
    assert(!toggle.update(true,true,0));assert(toggle.powerEnabled(true));
    // If power stayed held during braking, reaching zero releases brake
    // but does not unexpectedly restart until another power press.
    MotorControl held;
    assert(!held.update(true,false,500));assert(held.update(true,true,500));
    assert(!held.update(true,true,0));assert(!held.braking());assert(!held.powerEnabled(true));
    assert(!held.update(false,false,0));assert(!held.update(true,false,0));assert(held.powerEnabled(true));
    // Simultaneous edges: power wins.
    MotorControl simultaneous;assert(!simultaneous.update(true,true,400));assert(simultaneous.powerEnabled(true));
    puts("Toggle, held button, zero-speed release and power override passed.");
}
