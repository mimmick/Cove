# Trains src/foresight_net.h from the records of tests/foresight_play.cpp: python3 tests/train_foresight.py <folder with d*.bin> <epochs>
import numpy as np, sys, glob, time
if len(sys.argv)<4: raise SystemExit("usage: train_foresight.py records_dir epochs output_header [namespace [H1 H2]]")
NI=36; H1,H2=(int(sys.argv[5]),int(sys.argv[6])) if len(sys.argv)>6 else (24,12); TAU=6.0
fs=sorted(glob.glob(sys.argv[1]+'/d*.bin')); D=[np.fromfile(f,'f4').reshape(-1,2*NI+3) for f in fs]
hold=max(1,len(D)//8); tr=np.concatenate(D[:-hold]); te=np.concatenate(D[-hold:])
def split(d):
    own=d[:,2*NI+1].copy().view('i4'); y=np.exp(-d[:,2*NI]/TAU)*(1-2*own); return d[:,:NI].copy(),d[:,NI:2*NI].copy(),y.astype('f4'),d[:,2*NI],own
A,B,Y,_,_=split(tr); a,b,y,tt,ow=split(te); print('records',len(A),len(a))
rng=np.random.default_rng(1)
H=np.flatnonzero(tr[:,2*NI+2].copy().view('i4'))  # right after a touch is when they ask it most, so those count three times
P=[rng.normal(0,1/np.sqrt(NI),(NI+1,H1)).astype('f4'),rng.normal(0,1.2/np.sqrt(H1),(H1+1,H2)).astype('f4'),rng.normal(0,.1,(H2+1,1)).astype('f4')]
def one(x): return np.concatenate([x,np.ones((len(x),1),'f4')],1)
def fwd(P,x):
    x0=one(x); h=np.maximum(x0@P[0],0); h1=one(h); g=np.maximum(h1@P[1],0); g1=one(g); return x0,h1,g1,(g1@P[2])[:,0]
def pred(P,a,b): return np.tanh(fwd(P,a)[3]-fwd(P,b)[3])
M=[np.zeros_like(p) for p in P]; V=[np.zeros_like(p) for p in P]; k=0; t0=time.time(); EP=int(sys.argv[2]); BS=2048
def report(P):
    q=pred(P,a,b); s=tt<8; return 'mse %.4f (none %.4f) r2 %.3f right about who scores within 8 s %.1f%%'%(((q-y)**2).mean(),(y**2).mean(),1-((q-y)**2).mean()/(y**2).mean(),100*((q[s]>0)==(ow[s]==0)).mean())
for e in range(EP):
    idx=rng.permutation(np.concatenate([np.arange(len(A)),H,H]))
    for i in range(0,len(idx)-BS,BS):
        j=idx[i:i+BS]; G=[0,0,0]; ca=fwd(P,A[j]); cb=fwd(P,B[j]); q=np.tanh(ca[3]-cb[3]); d=(2*(q-Y[j])*(1-q*q)/BS)[:,None]
        for c,s in((ca,1),(cb,-1)):
            x0,h1,g1,_=c; dd=d*s; G[2]=G[2]+g1.T@dd; dg=(dd@P[2][:-1].T)*(g1[:,:-1]>0); G[1]=G[1]+h1.T@dg; dh=(dg@P[1][:-1].T)*(h1[:,:-1]>0); G[0]=G[0]+x0.T@dh
        k+=1; lr=3e-3*(.5*(1+np.cos(np.pi*k/(EP*(len(idx)//BS)))))+1e-5
        for z in range(3):
            M[z]=.9*M[z]+.1*G[z]; V[z]=.999*V[z]+.001*G[z]**2; P[z]-=(lr*M[z]/(1-.9**k)/(np.sqrt(V[z]/(1-.999**k))+1e-8)).astype('f4')
    if e%4==3 or e==EP-1: print(e,'%.0fs'%(time.time()-t0),report(P),flush=True)
# eight bits for each weight
S=[np.abs(p).max()/127 for p in P]; Q=[np.round(p/s).astype(int) for p,s in zip(P,S)]; print('in 8 bits',report([(q*s).astype('f4') for q,s in zip(Q,S)]))
namespace=sys.argv[4] if len(sys.argv)>4 else 'foresight'
o='// Made by tests/train_foresight.py. Do not edit\n#pragma once\n#include <cstdint>\nnamespace '+namespace+' {\nconstexpr int H1 = %d, H2 = %d;\nconstexpr float S1 = %.8gf, S2 = %.8gf, S3 = %.8gf;\n'%(H1,H2,*S)
for n,q in zip(('W1','W2','W3'),Q):
    w=q.T.ravel(); o+='constexpr int8_t %s[%d] = {\n'%(n,len(w))+'\n'.join('    '+' '.join('%d,'%v for v in w[i:i+30]) for i in range(0,len(w),30))+'\n};\n'
open(sys.argv[3],'w').write(o+'}\n')
