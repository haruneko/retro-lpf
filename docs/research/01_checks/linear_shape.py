import numpy as np
pi=np.pi
def kA(N,th):  # loop gain and leading pole radius (stage cutoff=1)
    if N==2: raise SystemExit
    d=np.sin(th+pi/N); return (np.sin(th)/d)**N, np.sin(pi/N)/d
print("A: closed form vs numeric roots")
for N in(3,4):
  for z in(.99,.7,.5,.2,.01,0,-.05):
    k,A=kA(N,np.arccos(z)); p=np.roots(np.polyadd(np.poly([-1]*N),[k])); q=p[np.argmax(p.real)]
    print(N,'zeta',z,'k %.4f A %.4f'%(k,A),'roots |p| %.4f zeta %.4f'%(abs(q),-q.real/abs(q)))
w=np.logspace(-3,2,400001); s=1j*w
def H(mode,z):
    th=np.arccos(z)
    if mode=='2': return 1/(s*s+2*z*s+1),1
    if mode=='3x': return 1/(s*s+2*z*s+1)/(s+1),1
    if mode=='2lad': 
        t=np.tan(th); k=t*t; A=1/np.cos(th); return 1/((s*A+1)**2+k),A
    N=int(mode[0]); k,A=kA(N,th)
    if mode.endswith('raw'): A=1
    return 1/((s*A+1)**N+k),A
print("B: mode zeta | DCdB peak_over_DC dB, peak freq/fc, -3dB(rel DC) freq/fc, level at 8fc rel DC")
for m in('2','2lad','3','3raw','3x','4','4raw'):
  for z in(1-1e-9,.8,.6,.4,.2,.1,.05,.02):
    h,A=H(m,z); a=20*np.log10(abs(h)); i=a.argmax(); r=a-a[0]; j=np.where(r<-3.0103)[0][0]
    print(m,z,'DC %.1f pk %.1f @%.3f f3 %.3f  8fc %.1f'%(a[0],r[i],w[i],w[j],np.interp(8,w,r)))
