#include "engine.h"
#include "motor_control.h"
#include <vector>
#include <cstdio>
#include <cassert>
#include <cmath>
int main(int argc,char**argv){
    std::vector<int16_t> memory(Engine::RING);Engine e(memory.data());MotorControl c;
    int16_t pcm[64];FILE* out=fopen(argv[1],"wb");assert(out);
    auto run=[&](bool p,bool b,int milliseconds){
        for(int i=0;i<milliseconds;i++){
            bool active=c.update(p,b,e.frequency());
            e.render(p,active,pcm,32);
            fwrite(pcm,sizeof(int16_t),64,out);
        }
    };
    run(false,false,500);run(true,false,6000);run(false,false,1000);
    double before=e.frequency();run(false,true,50);run(false,false,950);
    printf("1s after tapping brake: %.3f -> %.3f Hz\n",before,e.frequency());
    assert(c.braking());assert(e.frequency()<before*.1);
    double slow=e.frequency();run(true,false,500);
    printf("Power cancels brake: %.3f -> %.3f Hz\n",slow,e.frequency());
    assert(!c.braking()&&e.frequency()>slow);
    run(true,false,3500);
    // Brake pressed while power is held: latch remains until a NEW power edge.
    run(true,true,50);run(true,false,4000);
    assert(c.braking()&&e.frequency()==0);
    run(false,false,100);assert(!c.braking());
    run(true,false,1000);assert(e.frequency()>0);
    // Brake can remain physically held; new power edge still cancels it.
    run(false,true,100);assert(c.braking());run(true,true,1000);assert(!c.braking());
    run(false,false,300);run(false,true,50);run(false,false,4000);
    assert(!c.braking()&&e.frequency()==0);
    fclose(out);puts("All brake latch tests passed");
    MotorControl m;assert(!m.update(true,true,500)); // simultaneous power wins
}
