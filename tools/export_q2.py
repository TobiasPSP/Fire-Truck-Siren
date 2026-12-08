"""One-time migration of original v2.9 source models to portable spectral YAML."""
import argparse, json
from pathlib import Path
import numpy as np
import yaml
p=argparse.ArgumentParser(); p.add_argument('source',type=Path); p.add_argument('output',type=Path); a=p.parse_args()
def load(n): return np.load(a.source/n)
w=load('model_q2_v25_complex.npz'); s=load('model_q2_v23_sidebands.npz'); m=load('model_q2_v26_mid_sidebands.npz'); g=load('model_q2_v27_carrier_gains.npz')
f=np.linspace(40,1045,277); z=np.zeros((len(f),561+6),complex)
def interp(x,y): return np.interp(f,x,y)
def curve(x,y): return interp(x,y)
c=np.fft.rfft(w['wavetables'],axis=1)[:,1:21]/512
q=np.stack([interp(w['frequencies'],v.real)+1j*interp(w['frequencies'],v.imag) for v in c.T],axis=1)
blend=curve([0,280,350,450,650,850,1045],[0,0,.45,1,1,.65,.25])
strength=curve([40,100,170,230,330,450,735,1045],[.5,.9,1,1,.9,.85,.75,.65])/curve([40,100,170,230,330,450,735,1045],[.5,.9,1,1,.75,.45,.2,.1])
mix=curve([40,100,180,250,400,735,1045],[.65,.7,.7,.55,.3,.1,.05])
total=interp(w['frequencies'],np.linalg.norm(c[:,:12],axis=1))
rng=np.random.default_rng(26)
def taper(k): return np.clip((15000-f*k/28)/2000,0,1)
for k in range(20):
    n=(k+1)*28
    z[:,n]=q[:,k]*(interp(g['frequencies'],g['gains'][:,k]) if k<12 else 1)
    for d,sw in [(2,1-mix),(1,mix)]:
        for sign,key in [(-1,'lower'),(1,'upper')]:
            j=n+sign*d
            z[:,j]+=q[:,k]*interp(s['frequencies'],s[key][:,k])*np.exp(1j*s['phase_'+key][k])*sw*strength*(1-blend)*taper(j)
    if k<12:
        for i,j in enumerate([-3,-2,-1,1,2,3]):
            ph=s['phase_lower'][k] if j==-1 else s['phase_upper'][k] if j==1 else rng.uniform(-np.pi,np.pi)
            n2=n+2*j
            z[:,n2]+=total*interp(m['frequencies'],m['amplitudes'][:,k,i])*np.exp(1j*(np.angle(q[:,k])+ph))*blend*taper(n2)
orders=np.flatnonzero(np.max(abs(z),axis=0)>1e-10)
class Flow(list): pass
class Dumper(yaml.SafeDumper): pass
Dumper.add_representer(Flow,lambda d,x:d.represent_sequence('tag:yaml.org,2002:seq',x,flow_style=True))
def row(v): return Flow([float(f'{x:.9g}') for x in v])
def taps(pairs,cut): return [dict(delay_ms=ms,gain=g,lowpass_hz=cut) for ms,g in pairs]
data=dict(schema='siren.spectral.v1',name='Federal Q2 mechanical siren',revision='2.9',sample_rate_hz=32000,
 controls=dict(motor_power=dict(type='boolean',default=False),speed=dict(type='normalized',min=0,max=1,default=1),acceleration_multiplier=dict(min=.1,max=5,default=1),deceleration_multiplier=dict(min=.1,max=5,default=1),motor_brake=dict(type='optional',enabled=True,calibrated=False,linear_damping_per_s=2.5),reflection_strength=dict(min=0,max=3,default=3),echo_strength=dict(min=0,max=1,default=0),output_gain=dict(min=0,max=1,default=.125)),
 motor=dict(top_acoustic_hz=1045,acceleration_tau_s=1.45,coast_linear_per_s=.007481396132426563,coast_quadratic_per_hz_s=.0001102889934946532,stop_below_hz=.1),
 spectral=dict(phase_period_cycles=28,samples_per_cycle=64,frequency_grid_hz=Flow([40,1045,len(f)]),below_grid_amplitude_exponent=2.5,orders_over_period=Flow(orders.tolist()),coefficient_convention='Re((real + i*imag) * exp(i*2*pi*order*cycles/period))',coefficients=[row(np.stack([v.real,v.imag],axis=1).ravel()) for v in z[:,orders]]),
 noise=dict(bands_hz=[Flow(v.tolist()) for v in w['bands']],rms_by_speed=[row([interp(w['frequencies'],v)[i] for v in w['noise_rms'].T]) for i in range(len(f))]),
 acoustics=dict(reflections=dict(speed_curve=[Flow(v) for v in zip([0,280,350,450,650,850,1045],[0,0,.45,1,1,.65,.25])],taps=taps([(17,.105),(37,.12),(71,.085),(113,.055)],4200)+taps([(9,.07),(24,-.058),(48,.08),(59,.065),(86,-.055),(102,.06),(137,.052),(164,-.044),(192,.037),(227,.025)],2800)),echo=dict(speed_curve=[Flow(v) for v in zip([0,100,280,450,1045],[.25,.25,.35,1,1])],taps=[dict(delay_ms=ms,gain=g,lowpass_hz=cut) for ms,g,cut in [(310,.25,3400),(480,.19,2800),(730,.14,2200),(1090,.09,1700)]])))
a.output.write_text('# Portable Q2 v2.9 model. Acoustic frequency is not mechanical RPM.\n# Each spectral row contains interleaved real/imaginary coefficients.\n'+yaml.dump(data,Dumper=Dumper,sort_keys=False,width=100000))
print('exported',len(f),'rows',len(orders),'orders')
