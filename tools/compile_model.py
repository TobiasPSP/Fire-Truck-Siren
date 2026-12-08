"""Compile a self-contained spectral YAML model into ESP32 flash data."""
import argparse
from pathlib import Path
import numpy as np
from scipy import signal
import yaml
p=argparse.ArgumentParser();p.add_argument('model',type=Path);p.add_argument('output',type=Path);a=p.parse_args()
d=yaml.safe_load(a.model.read_text()); assert d['schema']=='siren.spectral.v1'
s=d['spectral']; fs=d['sample_rate_hz']; lo,hi,rows=s['frequency_grid_hz']; period=s['phase_period_cycles']; n=period*s['samples_per_cycle']
assert fs==32000 and 0<lo<hi and rows>=2 and n>=2
# The YAML stores complex spectral coefficients at different rotor
# speeds, over a multi-cycle phase period that preserves modulation.
# Keep phase relationships rather than independently matching magnitudes.
orders=np.array(s['orders_over_period'],int); c=np.array(s['coefficients'],float)
assert c.shape==(rows,2*len(orders)) and np.all(np.isfinite(c)) and np.all((orders>0)&(orders<n//2)) and len(set(orders))==len(orders)
# An inverse FFT evaluates all coherent partials offline at once.
# Quantizing to signed 16-bit Q13 samples puts the resulting bank in
# flash; the MCU only interpolates phase and speed instead of evaluating
# hundreds of oscillators. Check headroom before quantization.
z=np.zeros((rows,n//2+1),complex);z[:,orders]=(c[:,::2]+1j*c[:,1::2])*n/2
w=np.fft.irfft(z,n=n,axis=1); scale=1/8192; assert abs(w).max()<3.99; w=np.rint(w/scale).astype(np.int16)
noise=np.array(d['noise']['rms_by_speed']); bands=d['noise']['bands_hz'];assert noise.shape==(rows,len(bands))
def fl(x): 
    x=float(x);assert np.isfinite(x)
    return f'{x:.10e}f'
def arr(values):return '{'+','.join(fl(v) for v in values)+'}'
out=['#pragma once','#include <stdint.h>','namespace model {']
def const(k,v,typ='float'):out.append(f'constexpr {typ} {k} = {fl(v) if typ=="float" else int(v)};')
for k,v in dict(FS=fs,ROWS=rows,N=n,PERIOD=period,BANDS=len(bands)).items():const(k,v,'int')
for k,v in dict(LO=lo,HI=hi,SCALE=scale,LOW_EXP=s['below_grid_amplitude_exponent']).items():const(k,v)
m=d['motor'];ctrl=d['controls']
for k,v in dict(TOP=m['top_acoustic_hz']*ctrl['speed']['default'],TAU=m['acceleration_tau_s']/ctrl['acceleration_multiplier']['default'],ACCEL_SHAPE=m.get('acceleration_shape',0),B=m['coast_linear_per_s']*ctrl['deceleration_multiplier']['default'],C=m['coast_quadratic_per_hz_s']*ctrl['deceleration_multiplier']['default'],STOP=m['stop_below_hz'],BRAKE_HZ_PER_S=ctrl['motor_brake']['constant_deceleration_hz_per_s'] if ctrl['motor_brake']['enabled'] else 0,REFLECT=ctrl['reflection_strength']['default'],ECHO=ctrl['echo_strength']['default'],GAIN=ctrl['output_gain']['default']).items():const(k,v)
assert 0<=ctrl['speed']['default']<=1 and 0<=ctrl['reflection_strength']['default']<=3 and 0<=ctrl['echo_strength']['default']<=1
# Emit immutable tables as static const so the firmware can access flash
# directly. Keep model parameters separate from the oscillator engine;
# changing the model need not change its runtime algorithm.
out.append('static const int16_t TABLE[ROWS][N] = {')
out.extend('{'+','.join(map(str,v))+'},' for v in w);out.append('};')
out.append('static const float NOISE[ROWS][BANDS] = {');out.extend(arr(v)+',' for v in noise);out.append('};')
# Periodic, independently filtered noise, not recorded audio. Circular filtering
# avoids discontinuities at the wrap; different loop lengths avoid common repeats.
rng=np.random.default_rng(42)
lengths=[32749,32719,32693,32687,32653]
assert len(bands)<=len(lengths)
out.append('static const int16_t NOISE_TEXTURE[BANDS][32768] = {')
for (low,high),length in zip(bands,lengths):
    white=rng.standard_normal(length)
    sos=signal.butter(2,[low,high],fs=fs,btype='bandpass',output='sos')
    v=signal.sosfilt(sos,np.tile(white,3))[-length:];v/=np.std(v)
    out.append('{'+','.join(map(str,np.rint(v*4096).astype(np.int16)))+'},')
out.append('};')
out.append('static const int NOISE_LENGTH[BANDS] = {'+','.join(map(str,lengths[:len(bands)]))+'};')
out.append('struct Tap { int delay,gain,b0,b1,a1,group; };')
taps=[]
# Compile reflection delays to integer sample offsets and IIR coefficients
# to Q14. Keep short and long reflection groups separate to make the
# optional long echo inexpensive when disabled.
for i,key in enumerate(['reflections','echo']):
    ac=d['acoustics'][key];curve=ac['speed_curve']
    out.append(f'static const float CURVE{i}[][2] = {{'+','.join(arr(v) for v in curve)+'};')
    for t in ac['taps']:
        b,aa=signal.butter(1,t['lowpass_hz'],fs=fs)
        taps.append((round(t['delay_ms']*fs/1000),t['gain'],b[0],b[1],aa[1],i))
const('RING',max(t[0] for t in taps)+1,'int');const('TAPS',len(taps),'int')
const('SHORT_RING',max([t[0] for t in taps if t[5]==0]+[0])+1,'int')
out.append('static const Tap TAP[TAPS] = {')
out.extend('{'+str(t[0])+','+','.join(str(round(v*16384)) for v in t[1:5])+','+str(t[5])+'},' for t in taps)
out.append('};\n}')
a.output.parent.mkdir(parents=True,exist_ok=True);a.output.write_text('\n'.join(out)+'\n')
print(f'{rows} x {n} wavetable: {w.nbytes:,} flash bytes; {max(t[0] for t in taps)+1} delay samples')
