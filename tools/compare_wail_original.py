"""Compare the original short recording to one cycle of the actual firmware PCM."""
import sys,yaml
from pathlib import Path
from scipy.io import wavfile
from scipy import signal
import numpy as np
R=Path(__file__).resolve().parents[1];m=yaml.safe_load((R/'models/Fire_QSiren_Wail.yaml').read_text())
fs,x=wavfile.read(sys.argv[1]);assert fs==44100 and x.ndim==1
x=signal.resample_poly(x.astype(float)/32768,320,441);f,v=wavfile.read(R/'tests/Q2_v50_wail.wav')
p=m['pattern'];cycle=sum(p[k] for k in ['rise_s','high_hold_s','fall_s','low_hold_s']);start=8000+round(3*cycle*f)
y=v[start:start+len(x),0].astype(float)/32768/m['controls']['output_gain']['default']
for label,lo,hi in [('whole',0,len(x)/f),('rise',0,.154),('plateau',.25,.39),('fall',.41,.55)]:
 a=x[round(lo*f):round(hi*f)];b=y[round(lo*f):round(hi*f)]
 print(label,'RMS error before output gain',20*np.log10(np.std(b)/np.std(a)))
 fr,q=signal.welch(a,f,nperseg=1024);_,r=signal.welch(b,f,nperseg=1024)
 print([round(10*np.log10(r[(fr>=l)&(fr<h)].sum()/q[(fr>=l)&(fr<h)].sum()),2) for l,h in [(350,700),(700,1300),(1300,2000),(2000,3000),(3000,4000),(4000,6000),(6000,8500),(8500,11000)]])
