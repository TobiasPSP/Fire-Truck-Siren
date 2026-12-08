"""Generate compact phase/time wavetable from v0.2B YAML; no audio samples."""
import sys,yaml,numpy as np
from pathlib import Path
from scipy import signal
m=yaml.safe_load(Path(sys.argv[1]).read_text());p=m['pattern'];s=m['source'];a=m['acoustics'];fs=32000
# Separate the repeating pattern coordinate from oscillator phase.
# Sample harmonic amplitudes along the pattern, not absolute audio time;
# a firmware oscillator can then advance continuously as pitch changes.
ROWS=128;N=256;period=p['rise_s']+p['high_hold_s']+p['fall_s']+p['low_hold_s']
w=np.arange(ROWS)/ROWS*period;rise=p['rise_s'];hold=p['high_hold_s'];fall=p['fall_s'];lh=p['low_hold_s'];end=p['observed_duration_s']
# Map the observed excerpt into the chosen cyclic pattern, with a
# closure toward its first harmonic envelope during the low hold.
# This mitigates a spectral seam when the pattern wraps.
u=np.interp(w,[0,rise,rise+hold,rise+hold+fall,period],[0,rise,rise+hold,end,end])
t=np.array(s['time_s']);freq=np.array(s['frequency_hz']);closure=np.clip((w-rise-hold-fall)/max(lh,1/fs),0,1)
def profile(v):return np.interp(u,t,v)*(1-closure)+v[0]*closure
f=np.interp(u,t,freq);f=np.where(w>=rise+hold+fall,p['low_hz'],f);f=np.where((w>=rise+hold)&(w<rise+hold+fall),f-(freq[-1]-p['low_hz'])*np.clip((w-rise-hold)/fall,0,1)**4,f);f=np.maximum(p['low_hz'],f)
# Generate each row from harmonic amplitudes and relative phases,
# not a segment of the original recording. Summing offline replaces
# multiple per-sample oscillators with one interpolated table lookup.
# Correct the linear interpolation response with sinc-squared compensation.
ph=np.arange(N)*2*np.pi/N;table=np.zeros((ROWS,N))
for j,(amp,offset) in enumerate(zip(s['harmonic_amplitude_by_time'],s['phase_rad'])):
 h=j+1;table+=profile(amp)[:,None]*np.cos(h*ph[None,:]+offset)/np.sinc(h/N)**2
q=np.rint(table*8192).astype(int);assert abs(q).max()<32768
arr=lambda v:'{'+','.join(str(int(x)) for x in v)+'}'
out=['#pragma once','#include <stdint.h>','namespace wail_model {','constexpr int FS=32000, ROWS=128, N=256, TAPS=3;',
 f'constexpr uint32_t PATTERN_STEP={round(2**32/(period*fs))}u;',
 f'constexpr int OUTPUT_GAIN={round(m["controls"]["output_gain"]["default"]*4*32768)};',
 'static constexpr uint32_t STEP[ROWS]='+arr(np.rint(f/fs*2**24))+';',
 'static constexpr int16_t WET[ROWS]='+arr(np.rint(profile(a['wet_gain_by_time'])*m['controls']['reflection_strength']['default']*16384))+';',
 'static const int16_t TABLE[ROWS][N]={']
out.extend(arr(v)+',' for v in q);out+=['};','struct Stage {int16_t b0,b1,b2,a1,a2;};','struct Tap {int delay,gain; Stage filter[2];};','static constexpr Tap TAP[TAPS]={']
# Convert fitted lowpass reflection filters to two fixed-point biquads.
# The device only needs short delay history and a handful of filter states,
# not a lengthy convolution or a full room simulation.
for tap in a['taps']:
 sos=signal.butter(a['filter_order'],tap['lowpass_hz'],fs=fs,output='sos')
 # Balance cascade gains to avoid quantization of tiny first-stage outputs.
 assert len(sos)==2
 dc=[sum(row[:3])/sum(row[3:]) for row in sos]
 for i in range(2):sos[i,:3]/=dc[i]
 stages=[arr(np.rint(row[[0,1,2,4,5]]*16384)) for row in sos]
 out.append('{%d,%d,{%s}},'%(round(tap['delay_ms']*fs/1000),round(tap['gain']*16384),','.join(stages)))
out+=['};',f'constexpr int RING={max(round(t["delay_ms"]*fs/1000) for t in a["taps"])+1};','}']
Path(sys.argv[2]).write_text('\n'.join(out)+'\n')
print('table bytes',q.size*2,'ring bytes',2*(max(round(t["delay_ms"]*fs/1000) for t in a["taps"])+1),'peak Q13',abs(q).max())
