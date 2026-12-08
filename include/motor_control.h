#pragma once
// Inputs are debounced levels. Brake toggles on rising edges.
// Separate operator intent from motor physics. A latched brake should
// survive button release, yet not arm itself on a motionless rotor.
// The power-inhibit state prevents an unexpected restart after a complete
// braking stop with the power button held. No audio or timing lives here:
// the same state machine is directly testable on a desktop.
class MotorControl {
    bool lastPower=false,lastBrake=false,latched=false,inhibitPower=false;
public:
    bool update(bool power,bool brake,double frequency){
        // Rising edges, not continuous button levels, implement toggles.
        // This avoids repeated toggle events on every 8 ms audio iteration.
        const bool powerEdge=power&&!lastPower;
        const bool brakeEdge=brake&&!lastBrake;
        lastPower=power;lastBrake=brake;
        // A fresh power press wins, including simultaneous rising edges.
        if(!power||powerEdge)inhibitPower=false;
        if(powerEdge)latched=false;
        else if(brakeEdge&&frequency>0)latched=!latched;
        // Release automatically at zero. If power was held throughout braking,
        // do not unexpectedly restart; wait for its next rising edge.
        if(frequency<=0){
            if(latched&&power)inhibitPower=true;
            latched=false;
        }
        return latched;
    }
    bool braking()const{return latched;}
    bool powerEnabled(bool power)const{return power&&!inhibitPower;}
};
