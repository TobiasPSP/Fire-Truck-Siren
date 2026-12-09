#include "motor_profile.h"
#include <cassert>
#include <cmath>
#include <cstdio>
int main(){
    using namespace motor_profile;
    constexpr double top=1045,dt=.001,stop=.1;
    assert(boost(top,top)==0 && boost(.2*top,top)==0);
    assert(std::abs(boost(0,top)-.65)<1e-12);
    double previous=boost(0,top);
    for(int i=1;i<=1000;++i){
        double v=boost(top*i/1000.,top);
        assert(v<=previous && v>=0); previous=v;
    }
    assert(std::abs(drag(100,top,true)-drag(100,top,false)-375)<1e-10);
    for(bool brake : {false,true}){
        double last=0;
        for(double start : {25.,200.,478.5,522.5,1045.}){
            double f=start;int n=0;
            while(f>0 && n<200000){
                double next=coast(f,top,dt,brake,stop);
                assert(next>=0 && next<f);f=next;++n;
            }
            assert(f==0 && n*dt>last);
            assert(coast(0,top,dt,brake,stop)==0);
            last=n*dt;
            std::printf("%s %.1f Hz: %.3f s\n",brake?"brake":"coast",start,last);
        }
    }
}
