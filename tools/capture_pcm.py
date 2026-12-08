"""Capture actual target-generated stereo PCM from diagnostic_capture firmware."""
import argparse, time, wave
import serial
p=argparse.ArgumentParser();p.add_argument('port');p.add_argument('--output',default='Q2_device_capture.wav');a=p.parse_args()
with serial.Serial(a.port,115200,timeout=10) as s:
    time.sleep(2);s.reset_input_buffer();s.write(b'c')
    deadline=time.monotonic()+15
    while time.monotonic()<deadline:
        if b'Q2PCM32000_12S' in s.readline():break
    else:raise SystemExit('Capture header not received; reset board and check capture environment.')
    count=32000*12*4;data=bytearray()
    while len(data)<count:
        chunk=s.read(min(8192,count-len(data)))
        if not chunk:raise SystemExit(f'Capture stalled at {len(data)} of {count} bytes')
        data.extend(chunk)
        print(f'\r{len(data)}/{count}',end='',flush=True)
with wave.open(a.output,'wb') as w:
    w.setparams((2,2,32000,0,'NONE','not compressed'));w.writeframes(data)
print('\nSaved',a.output)
# Compare against host running the identical firmware PCM path and button sequence.
from pathlib import Path
import numpy as np
from scipy.io import wavfile
ref=Path(__file__).resolve().parents[1]/'tests/Q2_v31_capture_reference.wav'
if ref.exists():
    _,expected=wavfile.read(ref); actual=np.frombuffer(data,dtype='<i2').reshape(-1,2)
    err=actual.astype(float)-expected.astype(float)
    print('Exact sample match:',np.mean(actual==expected)*100,'%')
    print('Peak absolute error:',np.max(abs(err)),'PCM counts')
    print('Waveform correlation:',np.corrcoef(actual[:,0],expected[:,0])[0,1])
