"""Compare the original horn recording (supplied separately) to firmware PCM."""
import sys
from pathlib import Path
import numpy as np
from scipy.io import wavfile
from scipy import signal
r=Path(__file__).resolve().parents[1]
f,x=wavfile.read(sys.argv[1]);fs,y=wavfile.read(r/'tests/Q2_v44_horn_only.wav')
def mono(a):
    a=a.astype(float)
    return a.mean(axis=1) if a.ndim==2 else a
def ps(a,fs,t0,t1):
    a=mono(a)[int(t0*fs):int(t1*fs)]
    fr,p=signal.welch(a,fs,nperseg=8192)
    return np.array([sum(p[(fr>=lo)&(fr<hi)])/sum(p) for lo,hi in [(40,300),(300,900),(900,2000),(2000,4000),(4000,8000),(8000,16000)]])
def tail(a,fs,start,stop,off):
    a=mono(a)
    rms=lambda t,u: np.sqrt(np.mean(a[int(t*fs):int(u*fs)]**2))
    return np.round([20*np.log10(rms(off+t,off+t+.07)/rms(start,stop)) for t in [.12,.22,.35,.55]],2)
print('Normalized band energy error dB:',10*np.log10(ps(y,fs,5.3,6.3)/ps(x,f,3.88,4.74)))
print('Original release dB:',tail(x,f,3.88,4.74,4.866))
print('Firmware release dB:',tail(y,fs,5.3,6.3,6.5))
