"""Reproduce the exact portable firmware PCM and compare to approved v0.2B."""
import subprocess,tempfile,sys
from pathlib import Path
import numpy as np,yaml
from scipy.io import wavfile
from scipy import signal
from wail_reference import render
R=Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as d:
 d=Path(d);exe=d/('render.exe' if sys.platform=='win32' else 'render')
 subprocess.run(['g++','-O2','-std=c++11','-I'+str(R/'include'),str(R/'tests/render.cpp'),'-o',str(exe)],check=True)
 xs={}
 for k in ['all','legacy','siren','horn','wail']:
  raw=d/(k+'.raw');subprocess.run([str(exe),str(raw),k],check=True)
  a=np.fromfile(raw,dtype='<i2').reshape(-1,2);xs[k]=a
  wavfile.write(R/'tests'/('Q2_v50_'+k+'.wav'),32000,a)
 assert np.array_equal(xs['all'].astype(int),xs['legacy'].astype(int)+xs['wail'].astype(int))
 assert np.array_equal(xs['legacy'].astype(int),xs['siren'].astype(int)+xs['horn'].astype(int))
 print('Exact independent linear sum, peak',np.max(np.abs(xs['all'].astype(int))))
 m=yaml.safe_load((R/'models/Fire_QSiren_Wail.yaml').read_text())
 x,_,_=render(m,cycles=13,reflection=m['controls']['reflection_strength']['default'])
 ref=signal.resample_poly(x,320,441)*m['controls']['output_gain']['default']*32768
 z=xs['wail'][8000:240000,0].astype(float)
 lo=32000;hi=min(len(z),len(ref))-3200;v=z[lo:hi];r=ref[lo:hi]
 print('RMS error dB',20*np.log10(np.std(v)/np.std(r)))
 f,p=signal.welch(v,32000,nperseg=4096);_,q=signal.welch(r,32000,nperseg=4096)
 for l,h in [(350,700),(700,1300),(1300,2000),(2000,3000),(3000,4000),(4000,6000),(6000,8500),(8500,11000)]:
  k=(f>=l)&(f<h);print(l,h,10*np.log10(sum(p[k])/sum(q[k])))
 wavfile.write(R/'tests/Q2_v50_wail_reference_AB.wav',32000,np.round(np.r_[ref[:128000],np.zeros(16000),z[:128000]]).astype(np.int16))
