#pragma once
// Inputs are debounced levels. Brake is a one-shot latch, not a held button.
class MotorControl {
    bool lastPower=false,lastBrake=false,latched=false;
public:
    bool update(bool power,bool brake,double frequency){
        const bool powerEdge=power&&!lastPower;
        const bool brakeEdge=brake&&!lastBrake;
        lastPower=power;lastBrake=brake;
        // A fresh power press always cancels braking, even if brake remains held.
        // On simultaneous rising edges, power wins.
        if(powerEdge)latched=false;
        else if(brakeEdge)latched=true;
        // If power was already held when braking began, prevent automatic restart
        // at zero: require a release and new power press.
        if(frequency<=0&&!power)latched=false;
        return latched;
    }
    bool braking()const{return latched;}
};
