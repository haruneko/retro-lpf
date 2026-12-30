import numpy as np
pi=np.pi
print("D naive: y+=g(x-y), g=1-exp(-wc), feedback z^-1. smallest k where |pole|>=1, by roots")
def crit(N,fc,fs):
    g=1-np.exp(-2*pi*fc/fs); D=np.poly([1-g]*N)      # prod(1-(1-g)z^-1)
    def mx(k):
        p=np.concatenate([D,[0]]).astype(float); p[1]+=k*g**N; r=np.roots(p); i=np.argmax(abs(r)); return abs(r[i]),r[i]
    ks=np.linspace(0,2000,40001); lo=0
    ks=np.concatenate([np.linspace(0,60,6001),np.logspace(np.log10(60),5,3000)])
    for a,b in zip(ks[:-1],ks[1:]):
        if mx(b)[0]>=1:
            for _ in range(50):
                m=(a+b)/2
                if mx(m)[0]>=1:b=m
                else:a=m
            return b,abs(np.angle(mx(b)[1]))*fs/2/pi
    return None,None
for fs in(48000,96000,192000):
  for N in(1,2,3,4):
    print(fs,N,[ (fc,)+tuple(None if v is None else round(float(v),2 if i==0 else 0) for i,v in enumerate(crit(N,fc,fs))) for fc in(200,1000,3000,5000,10000,15000)])
