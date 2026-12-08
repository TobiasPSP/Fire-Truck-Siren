"""Refit v3.1 motor curve to recording 2 timing track (from research archive)."""
import argparse
import numpy as np
from scipy.optimize import least_squares
p=argparse.ArgumentParser();p.add_argument('timing_npz');a=p.parse_args()
d=np.load(a.timing_npz);t=d['t'];f=d['f'];runs=[]
for lo,hi in [(15.9,22.55),(31.4,37.5)]:
    s=(t>=lo)&(t<=hi);runs.append((t[s]-t[s][0],f[s]))
def pred(x,y,a,k):
    v=y[0]/1045;r=(1+k*v)/(1-v)*np.exp(a*(1+k)*x)
    return 1045*(r-1)/(r+k)
def residual(p):return np.concatenate([pred(x,y,*p)-y for x,y in runs])
z=least_squares(residual,[1,-.4],bounds=([.1,-.95],[3,1]),loss='soft_l1',f_scale=3).x
print('tau:',1/z[0],'shape:',z[1])
for i,(x,y) in enumerate(runs):
    print(i+1,'old RMSE',np.sqrt(np.mean((pred(x,y,1/1.45,0)-y)**2)),'new RMSE',np.sqrt(np.mean((pred(x,y,*z)-y)**2)))
