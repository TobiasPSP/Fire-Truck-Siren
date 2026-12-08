"""Portable pneumatic horn synth; uses YAML only, no source recording."""
import argparse
from pathlib import Path
import numpy as np
from scipy import signal
from scipy.io import wavfile
from scipy.integrate import cumulative_trapezoid
import yaml
R=Path(__file__).parent
def synth(model,events,duration,seed=23,pitch=1,fill=1,drain=1,variant='complex'):
    fs=model['sample_rate_hz'];d=model['source'];n=round(duration*fs)
    t=np.arange(n)/fs;rng=np.random.default_rng(seed)
    # Two effective excitation states per family. Attack and release advance
    # continuously from current state, including retrigger before full drain.
    env=[]; phase=[]
    releasing=np.ones(n,dtype=bool)
    for on,off in events:releasing[round(on*fs):round(off*fs)]=False
    decay=d.get("release_spectral_exponents")
    # Smooth release coloration across valve transitions; state remains continuous.
    relblend=signal.sosfilt(signal.butter(1,80,fs=fs,output="sos"),releasing.astype(float))
    for j,g in enumerate(d['envelope_families']):
        a=np.zeros(n);f=np.full(n,d['phase_reference_hz'][j]*pitch)
        fast=slow=0.;last=0
        for on,off in events+[(duration,duration)]:
            i=round(on*fs);end=round(off*fs)
            if i>last:
                u=np.arange(i-last)/fs
                af=fast*np.exp(-u*drain/g['release_fast_tau_s']);ass=slow*np.exp(-u*drain/g['release_slow_tau_s'])
                a[last:i]=g['release_fast_weight']*af+(1-g['release_fast_weight'])*ass
                f[last:i]*=1+d['pitch_release_offsets_fraction'][j]*np.exp(-u/d['pitch_release_tau_s'])*min(1,fast)
                fast*=np.exp(-(i-last)/fs*drain/g['release_fast_tau_s']);slow*=np.exp(-(i-last)/fs*drain/g['release_slow_tau_s'])
            if end>i:
                u=np.arange(end-i)/fs;delay=g['attack_delay_s']/fill*(1-max(fast,slow))
                eff=np.maximum(u-delay,0)*fill/g['attack_tau_s']
                af=1-(1-fast)*np.exp(-eff);ass=1-(1-slow)*np.exp(-eff)
                a[i:end]=g['release_fast_weight']*af+(1-g['release_fast_weight'])*ass
                f[i:end]*=1+d['pitch_attack_offsets_fraction'][j]*np.exp(-u/d['pitch_attack_tau_s'])*(1-max(fast,slow))
                fast=1-(1-fast)*np.exp(-max((end-i)/fs-delay,0)*fill/g['attack_tau_s']);slow=1-(1-slow)*np.exp(-max((end-i)/fs-delay,0)*fill/g['attack_tau_s'])
            last=end
        # gentle stochastic pitch motion; phase is always integrated, not reset
        noise=signal.sosfilt(signal.butter(2,12,fs=fs,output='sos'),rng.standard_normal(n))
        noise/=np.std(noise)+1e-12
        f*=1+.0008*noise
        phase.append(2*np.pi*cumulative_trapezoid(f,dx=1/fs,initial=0));env.append(a)
    out=np.zeros(n)
    for p in d['partials']:
        i,j=p['orders']; amp=p['amplitude'];ph=p['phase_rad']
        if variant=='simple' and i and j:continue
        if not i: e=env[1]
        elif not j:e=env[0]
        else:e=np.sqrt(env[0]*env[1])*np.minimum(env[0],env[1])**.35
        if decay:
            hz=abs(i*d["phase_reference_hz"][0]+j*d["phase_reference_hz"][1])*pitch
            k=np.interp(hz,decay["frequency_hz"],decay["exponent"])
            e=e*(1-relblend)+np.power(e,k)*relblend
        if "release_curve" in p:
            # Release starts at the actual current partial amplitude. Retrigger
            # blends residual continuously into the original attack envelope.
            weight,fasttau,slowtau=p["release_curve"]
            e=e.copy()
            last=0
            for on,off in events+[(duration,duration)]:
                start=round(on*fs);stop=round(off*fs)
                if start>last and last>0:
                    u=(np.arange(start-last)+1)/fs*drain
                    e[last:start]=e[last-1]*(weight*np.exp(-u/fasttau)+(1-weight)*np.exp(-u/slowtau))
                if stop>start and start>0:
                    u=(np.arange(stop-start)+1)/fs*fill
                    e[start:stop]+= (e[start-1]-e[start])*np.exp(-u/.012)
                last=stop
        out+=amp*e*np.cos(i*phase[0]+j*phase[1]+ph)
    for (lo,hi),rms in zip(d['noise_bands_hz'],d['noise_rms']):
        z=signal.sosfilt(signal.butter(2,[lo,hi],fs=fs,btype='bandpass',output='sos'),rng.standard_normal(n))
        e=np.maximum(env[0],env[1])
        if decay:
            k=np.interp(np.sqrt(lo*hi),decay["frequency_hz"],decay["noise_exponent"])
            e=e*(1-relblend)+np.power(e,k)*relblend
        out+=rms*z/(np.std(z)+1e-12)*e
    return out,env
def write(p,fs,y,gain=1):wavfile.write(p,fs,np.int16(np.clip(y*gain,-1,1)*32767))
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--model',type=Path,default=R/'horn_v06B.yaml');p.add_argument('--pitch',type=float,default=1);p.add_argument('--fill',type=float,default=1);p.add_argument('--drain',type=float,default=1);p.add_argument('--output',type=Path,default=R/'horn_demo.wav');a=p.parse_args()
    m=yaml.safe_load(a.model.read_text())
    y,_=synth(m,[(.5,1.1),(1.6,2.4),(3.1,4.7),(5.5,5.75),(6.2,6.32),(6.4,6.72)],8.5,pitch=a.pitch,fill=a.fill,drain=a.drain)
    write(a.output,m['sample_rate_hz'],y,1.65)
