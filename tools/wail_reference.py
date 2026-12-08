"""Parametric Fire QSiren Wail. Only YAML is needed; no PCM source."""
from pathlib import Path
import numpy as np
from scipy import signal, ndimage
import yaml
from scipy.io import wavfile
R=Path(__file__).parent
def smooth(v,sigma):
    return ndimage.gaussian_filter1d(v,sigma,axis=-1,mode='nearest')
def render(m,cycles=1,reflection=1.,seed=42,reference=False,low_hz=None,high_hz=None,rise_s=None,high_hold_s=None,fall_s=None,low_hold_s=None):
    fs=m['sample_rate_hz'];p=m['pattern'];s=m['source'];a=m['acoustics']
    low=p['low_hz'] if low_hz is None else low_hz;high=p['high_hz'] if high_hz is None else high_hz
    rise=p['rise_s'] if rise_s is None else rise_s;hold=p['high_hold_s'] if high_hold_s is None else high_hold_s;fall=p['fall_s'] if fall_s is None else fall_s;lh=p['low_hold_s'] if low_hold_s is None else low_hold_s
    if not 0<low<high or min(rise,hold,fall,lh)<0 or min(rise,fall)<=0:raise ValueError('invalid pattern')
    ref_time=np.array(s['time_s']);ref_freq=np.array(s['frequency_hz'])
    end=p['observed_duration_s'];r0=p['rise_s'];h0=r0+p['high_hold_s']
    if reference:
        t=np.arange(round(end*fs))/fs;u=t;f=np.interp(t,ref_time,ref_freq);closure=np.zeros_like(t)
    else:
        period=rise+hold+fall+lh; t=np.arange(round(cycles*period*fs))/fs;w=t%period
        u=np.interp(w,[0,rise,rise+hold,rise+hold+fall,period],[0,r0,h0,end,end])
        f0=np.interp(u,ref_time,ref_freq)
        # Exact periodic low endpoint; recording ends mid-transition.
        f0=np.where(w>=rise+hold+fall, p['low_hz'],f0)
        end_orig=ref_freq[-1]
        f0=np.where((w>=rise+hold)&(w<rise+hold+fall),f0-(end_orig-p['low_hz'])*np.clip((w-rise-hold)/fall,0,1)**4,f0)
        f0=np.maximum(p['low_hz'],f0)
        f=low+(high-low)*(f0-p['low_hz'])/(p['high_hz']-p['low_hz'])
        closure=np.clip((w-rise-hold-fall)/max(lh,1/fs),0,1)
    def profile(values, time=u, blend=closure):
        return np.interp(time,ref_time,values)*(1-blend)+values[0]*blend
    phase=2*np.pi*np.cumsum(f)/fs
    amps=np.array(s['harmonic_amplitude_by_time']);phases=np.array(s['phase_rad'])
    dry=np.zeros(len(t))
    for j in range(len(phases)):
        amp=profile(amps[j]); h=j+1
        # anti-alias taper at adjusted pitches
        aa=np.clip((fs*.47-h*f)/(fs*.04),0,1)
        dry+=amp*aa*np.cos(h*phase+phases[j])
    # Pure causal reflections. No noise, per-band normalization or FFT processing.
    wet=np.zeros_like(dry)
    for tap in a['taps']:
        d=round(tap['delay_ms']*fs/1000)
        if d:
            # Synthesize a stationary low-frequency prehistory for the observed fragment.
            prephase=phase[0]+np.arange(-d,0)*2*np.pi*low/fs
            pre=sum(amps[h-1,0]*np.cos(h*prephase+phases[h-1]) for h in range(1,len(phases)+1))
            z=np.r_[pre,dry[:-d]] if d<len(dry) else pre[-len(dry):]
        else:z=dry
        filtered=signal.sosfilt(signal.butter(a['filter_order'],tap['lowpass_hz'],fs=fs,output='sos'),z)
        wet+=tap['gain']*filtered
    wet*=profile(np.array(a['wet_gain_by_time']))
    y=dry+reflection*wet
    if not reference:
        n=min(round(.008*fs),len(y)//2);fade=np.linspace(0,1,n);y[:n]*=fade;y[-n:]*=fade[::-1]
    return y,dry,f
def write(path,fs,y,gain=1):
    y=np.asarray(y)*gain
    if np.max(abs(y))>1:raise ValueError('peak exceeds full scale; lower gain')
    wavfile.write(path,fs,np.round(y*32767).astype(np.int16))
if __name__=='__main__':
    import argparse
    p=argparse.ArgumentParser();p.add_argument('--model',type=Path,default=R/'Fire_QSiren_Wail.yaml');p.add_argument('--output',type=Path,default=R/'Fire_QSiren_Wail_demo.wav');p.add_argument('--cycles',type=int,default=8);p.add_argument('--reflection',type=float,default=1);p.add_argument('--low-hz',type=float);p.add_argument('--high-hz',type=float);p.add_argument('--rise-s',type=float);p.add_argument('--high-hold-s',type=float);p.add_argument('--fall-s',type=float);p.add_argument('--low-hold-s',type=float);args=p.parse_args()
    m=yaml.safe_load(args.model.read_text());y,_,_=render(m,args.cycles,args.reflection,low_hz=args.low_hz,high_hz=args.high_hz,rise_s=args.rise_s,high_hold_s=args.high_hold_s,fall_s=args.fall_s,low_hold_s=args.low_hold_s)
    write(args.output,m['sample_rate_hz'],y,min(.65,.94/(max(abs(y))+1e-12)))
