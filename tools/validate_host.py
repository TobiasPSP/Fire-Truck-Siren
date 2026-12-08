"""Reproduce host WAVs and verify linear mixing; requires g++ and Python dependencies."""
import subprocess,tempfile,sys
from pathlib import Path
import numpy as np,yaml
from scipy.io import wavfile
from scipy import signal
from horn_reference import synth
R=Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as d:
 d=Path(d);exe=d/('render.exe' if sys.platform=='win32' else 'render')
 subprocess.run(['g++','-O2','-std=c++11','-I'+str(R/'include'),str(R/'tests/render.cpp'),'-o',str(exe)],check=True)
 xs=[]
 for k,arg in [('combined',[]),('horn_only',['horn']),('siren_only',['siren'])]:
  raw=d/(k+'.raw');subprocess.run([str(exe),str(raw),*arg],check=True)
  a=np.fromfile(raw,dtype='<i2').reshape(-1,2);xs.append(a)
  wavfile.write(R/'tests'/('Q2_v44_'+k+'.wav'),32000,a)
 x,h,s=xs
 assert np.array_equal(x.astype(int),h.astype(int)+s.astype(int))
 print('Exact linear sum; peak',np.max(np.abs(x.astype(int))))
 m=yaml.safe_load((R/'models/horn_v06B.yaml').read_text())
 y,_=synth(m,[(.5,1),(2,3),(3.5,4),(5,6.5)],12)
 z=h[:,0].astype(float);ref=y*32768*.75
 wavfile.write(R/'tests/Q2_v44_horn_reference_AB.wav',32000,np.int16(np.r_[ref[:256000],np.zeros(16000),z[:256000]]))
 sl=slice(169600,201600)
 f,p=signal.welch(z[sl],32000,nperseg=8192);_,q=signal.welch(ref[sl],32000,nperseg=8192)
 for lo,hi in [(40,300),(300,900),(900,2000),(2000,4000),(4000,8000),(8000,16000)]:
  k=(f>=lo)&(f<hi);print(lo,hi,'relative energy error dB',10*np.log10((sum(p[k])/sum(p))/(sum(q[k])/sum(q))))
