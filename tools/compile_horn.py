"""Generate fixed-point horn tables from approved v0.6B YAML, no recorded audio."""
import numpy as np,yaml,sys
from scipy import signal
from pathlib import Path
src,dst=map(Path,sys.argv[1:]);m=yaml.safe_load(src.read_text());d=m['source'];fs=m['sample_rate_hz'];assert fs==32000
# This compiler is the expensive half of the design. Move trigonometry,
# nonlinear envelope functions, filters and noise shaping to a desktop
# where their cost is irrelevant to the embedded 32 kHz deadline.
# The output is deterministic synthesized data; no original PCM is stored.
Q=1<<24;B=32;dt=B/fs;rng=np.random.default_rng(42)
def q(v):return round(float(v)*Q)
def decay(t):return q(np.exp(-dt/t))
def phase(f):return round(f/fs*2**32)&0xffffffff
def arr(a):return '{'+','.join(str(int(v)) for v in a)+'}'
lines=['#pragma once','#include <stdint.h>','namespace horn_model {','constexpr int N=%d, BANDS=6, FS=32000;'%len(d['partials']),'struct Partial {int8_t a,b; uint32_t offset; int32_t amp,weight,fast,slow;};','static constexpr Partial PARTS[N]={']
for p in d['partials']:
 a,b=p['orders'];w,t1,t2=p['release_curve'];lines.append('{%d,%d,%du,%d,%d,%d,%d},'%(a,b,round(p['phase_rad']/(2*np.pi)*2**32)&0xffffffff,q(p['amplitude']),q(w),decay(t1),decay(t2)))
lines+=['};','struct Family {int32_t delay,attack,fast,slow,weight; int32_t pitchAttack,pitchRelease;};','static constexpr Family FAMILY[2]={']
for j,g in enumerate(d['envelope_families']):
 lines.append('{%d,%d,%d,%d,%d,%d,%d},'%(round(g['attack_delay_s']*1000),decay(g['attack_tau_s']),decay(g['release_fast_tau_s']),decay(g['release_slow_tau_s']),q(g['release_fast_weight']),round(phase(d['phase_reference_hz'][j])*d['pitch_attack_offsets_fraction'][j]),round(phase(d['phase_reference_hz'][j])*d['pitch_release_offsets_fraction'][j])))
lines+=['};','static constexpr uint32_t BASE[2]='+arr([phase(f) for f in d['phase_reference_hz']])+';','constexpr int32_t PITCH_ATTACK=%d,PITCH_RELEASE=%d,RETRIGGER=%d;'%(decay(d['pitch_attack_tau_s']),decay(d['pitch_release_tau_s']),decay(.012))]
lines+=['static constexpr int16_t SINE[2048]='+arr(np.rint(32767*np.cos(2*np.pi*np.arange(2048)/2048)))+';']
# Attack cross-term = sqrt(A*B)*min(A,B)^.35, via 257-point curves.
u=np.arange(257)/256
for name,p in [('SQRT',.5),('POW35',.35)]:
 lines+=['static constexpr int32_t %s[257]=%s;'%(name,arr(np.rint(Q*u**p)))]
dec=d['release_spectral_exponents'];vals=[]
for lo,hi in d['noise_bands_hz']:
 k=np.interp(np.sqrt(lo*hi),dec['frequency_hz'],dec['noise_exponent']);vals.append(arr(np.rint(Q*u**k)))
lines+=['static constexpr int32_t NOISE_ENV[6][257]={'+','.join(vals)+'};']
# independent generated band-limited periodic noise, preweighted to model RMS;
# rounded prime-like lengths prevent synchronized repetition.
lengths=[8191,8179,8167,8147,8123,8117]
for j,((lo,hi),rms,n) in enumerate(zip(d['noise_bands_hz'],d['noise_rms'],lengths)):
 z=rng.standard_normal(n);f=np.fft.rfftfreq(n,1/fs);sos=signal.butter(2,[lo,hi],fs=fs,btype='bandpass',output='sos');_,h=signal.sosfreqz(sos,worN=f,fs=fs);z=np.fft.irfft(np.fft.rfft(z)*h,n);z=z/np.std(z)*rms
 lines+=['static constexpr int16_t NOISE%d[%d]=%s;'%(j,n,arr(np.rint(z*32768)))]
lines+=['static constexpr const int16_t* NOISE[6]={NOISE0,NOISE1,NOISE2,NOISE3,NOISE4,NOISE5};','static constexpr int LENGTH[6]='+arr(lengths)+';']
# deterministic low-rate pitch variation (same order structure as Python).
for j,n in enumerate([2039,2053]):
 z=rng.standard_normal(n);freq=np.fft.rfftfreq(n,1/1000);_,h=signal.sosfreqz(signal.butter(2,12,fs=1000,output='sos'),worN=freq,fs=1000);z=np.fft.irfft(np.fft.rfft(z)*h,n);z=z/np.std(z)*.0008
 lines+=['static constexpr int32_t JITTER%d[%d]=%s;'%(j,n,arr(np.rint(z*phase(d['phase_reference_hz'][j]))))]
lines+=['static constexpr const int32_t* JITTER[2]={JITTER0,JITTER1};','static constexpr int JLEN[2]={2039,2053};','}']
dst.write_text('\n'.join(lines)+'\n')
# V4.2: pressure-release surfaces, derived entirely from the harmonic model.
# Single-family tables need only one phase axis. Cross terms retain both.
# Use more snapshots during the fast-changing initial pressure release and
# fewer during the slow tail. This preserves time-dependent harmonic balance
# while avoiding hundreds of larger 2D flash surfaces.
times=np.array([0,2,4,6,8,12,16,20,25,32,40,50,64,80,100,128,160,200,256,320,400,512,640,800,1024,1280,1600,1800])
out=['#pragma once','#include <stdint.h>','namespace horn_tables {','constexpr int COUNT=%d;'%len(times),'static constexpr uint16_t TIMES[COUNT]='+arr(times)+';']
# Partition partials according to their two integer harmonic orders.
# If either order is zero, the partial needs only one phase coordinate.
# Only genuine cross-family partials require the larger 2D surface.
# This factorization saves both flash and interpolation operations.
for g,(nx,ny) in enumerate([(256,1),(1,128),(128,64)]):
 ps=[p for p in d['partials'] if (0 if p['orders'][1]==0 else 1 if p['orders'][0]==0 else 2)==g]
 a=np.arange(nx)[:,None]/nx;b=np.arange(ny)[None,:]/ny
 surfaces=[]; curves=[]; weights=[]
 for p in ps:
  i,j=p['orders'];w,t1,t2=p['release_curve']
  # Divide by the interpolation response (sinc squared on each axis)
  # to compensate for the predictable amplitude loss of linear table
  # interpolation, preserving the fitted harmonic spectrum.
  surfaces.append((p['amplitude']*np.cos(2*np.pi*(i*a+j*b)+p['phase_rad'])/(np.sinc(i/nx)**2*np.sinc(j/ny)**2)).ravel())
  curves.append(w*np.exp(-times/1000/t1)+(1-w)*np.exp(-times/1000/t2))
  weights.append(p['amplitude']**2)
 curves=np.array(curves)
 # Offline matrix multiplication combines every phase-coherent partial
 # with its own release curve. Runtime evaluates a few summed surfaces
 # instead of revisiting all 153 oscillators and envelopes per sample.
 data=curves.T@np.array(surfaces)
 assert np.max(abs(data))<1
 out.append('static const int16_t G%d[COUNT][%d]={'%(g,nx*ny))
 out.extend(arr(np.rint(v*32768))+',' for v in data);out.append('};')
 # Energy-equivalent gain for reconciling brief interrupted blasts.
 out.append('static constexpr int32_t ENV%d[COUNT]=%s;'%(g,arr(np.rint(Q*np.sqrt(np.average(curves**2,axis=0,weights=weights))))))
out.append('}')
dst.with_name('horn_tables.h').write_text('\n'.join(out)+'\n')
