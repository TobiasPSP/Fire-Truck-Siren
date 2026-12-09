#pragma once
#include <algorithm>
#include <cmath>

// v5.6 motor physics, independent of the acoustic lookup tables.
// Constant friction and quadratic drag are fitted; low-speed boosts are
// listening-guided corrections. The active brake torque is independent.
namespace motor_profile {
constexpr double A=0.84864,C=0.00011982,BRAKE_HZ_PER_S=375.;
constexpr double BOOST_START=.20,BOOST_MAX=.65,BOOST_SHAPE=3.;
constexpr double FINAL_RAMP_START=.06,FINAL_RAMP_SECONDS=3.,FINAL_BOOST=1.;
inline double boost(double f,double top){
    if(f>=top*BOOST_START || top<=0.)return 0.;
    const double x=std::max(0.,std::min(1.,1.-f/(top*BOOST_START)));
    return BOOST_MAX*std::expm1(BOOST_SHAPE*x)/std::expm1(BOOST_SHAPE);
}
inline double drag(double f,double top,bool brake,double ramp=0.){
    // Blend the current speed-dependent boost toward +100% passive drag.
    double extra=boost(f,top);
    extra+=(FINAL_BOOST-extra)*ramp;
    return (A+C*f*f)*(1.+extra)+(brake?BRAKE_HZ_PER_S:0.);
}
inline double coast(double f,double top,double dt,bool brake,double stop,double elapsed=0.,bool started=false){
    if(f<=stop)return 0.;
    // Midpoint integration samples both speed and ramp time consistently.
    const double u0=started?std::min(1.,elapsed/FINAL_RAMP_SECONDS):0.;
    const double um=started?std::min(1.,(elapsed+.5*dt)/FINAL_RAMP_SECONDS):0.;
    const double mid=std::max(0.,f-.5*dt*drag(f,top,brake,u0));
    const double next=f-dt*drag(mid,top,brake,um);
    return next<=stop?0.:next;
}
}
