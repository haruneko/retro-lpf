from lib import *
print("E1 modulation: SVF vs TSK, random cutoff, zeta .01, noise, 10 seeds max/worst; and zero-input growth")
def run(kind,per,seed,z,n=48000,inp=True):
    rng=np.random.default_rng(seed); f=F(2) if kind=='tsk' else F(int(kind)) if kind in'34' else None; a=b=0.; m=0; x=rng.uniform(-1,1,n)*(1 if inp else 0); x[0]=1
    for i in range(n):
        if i%per==0:
            fc=20*1000**rng.random()
            if f: G,k=coef(f.N,fc,math.acos(z),48000)
            else: g=math.tan(pi*fc/48000); d=1/(1+2*z*g+g*g)
        if f: y=f.tick(x[i],G,k)
        else:
            bp=(g*(x[i]-b)+a)*d; v=bp-a; a=bp+v; v=g*bp; y=v+b; b=y+v
        m=max(m,abs(y)); 
        if m>1e6: return m
    return m if inp else abs(y)
for kind in('svf','tsk','3','4'):
  for per in(1,8,32): print(kind,per,'noise max',['%.1f'%run(kind,per,s,.01,24000) for s in range(4)],'zero-input end',['%.1e'%run(kind,per,s,.01,24000,False) for s in range(2)])
print("E2 transparency r=0: level dB at 10k,16k,20k for fc max")
for sr,fc in((48000,20000),(48000,23000),(96000,20000),(96000,40000),(96000,46000),(192000,60000)):
    for N in(2,3,4):
        z=np.exp(2j*pi*np.array([1e4,1.6e4,2e4])/sr); s=(z-1)/(z+1)/math.tan(pi*fc/sr); print(sr,fc,N,np.round(-20*N*np.log10(abs(1+s)),1))
