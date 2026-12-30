import numpy as np, math
pi=math.pi
KC={2:2.,3:8.,4:4.}; AC={2:1.,3:math.sqrt(3),4:1.}
def coef(N,fc,th,fs,over=0.,wrong=False):
    t=min(th,pi/2)
    if N==2: k=2-2*math.cos(t);A=1.
    else:
        d=math.sin(t+pi/N); k=(math.sin(t)/d)**N; A=math.sin(pi/N)/d
    if th>=pi/2: k=KC[N]*(1+over)
    g=math.tan(pi*fc/A/fs) if wrong else math.tan(pi*fc/fs)/A
    return g/(1+g),k
class F:
    def __init__(s,N): s.N=N; s.s=[0.]*4
    def tick(s,x,G,k,sat=False,pbg=0.5):
        N=s.N; S=s.s; g1=1-G      # one-pole: y=G*u+(1-G)*s
        c=[g1*v for v in S]
        if N==2:
            y1o=c[0]; L=G*g1       # e=y1-y2 = L*u + E
            E=y1o*g1-c[1]; X=x
            if not sat: u=(X+k*E)/(1-k*L)
            else:
                u=X
                e=E+L*X
                for _ in range(60):
                    f=e-E-L*(X+math.tanh(k*e)); df=1-L*k*(1-math.tanh(k*e)**2); e-=f/df
                u=X+math.tanh(k*e)
        else:
            E=0.
            for i in range(N): E=G*E+c[i]
            L=G**N; X=x*(1+pbg*k)
            if not sat: u=(X-k*E)/(1+k*L)
            else:
                y=E
                for _ in range(60):
                    f=y-E-L*(X-math.tanh(k*y)); df=1+L*k*(1-math.tanh(k*y)**2); y-=f/df
                u=X-math.tanh(k*y)
        y=u
        for i in range(N):
            v=(y-S[i])*G; y=v+S[i]; S[i]=y+v
        return y
def Hd(N,fc,th,fs,f,pbg=.5):
    t=min(th,pi/2); z=np.exp(2j*pi*f/fs); s=(z-1)/(z+1)/math.tan(pi*fc/fs)
    if N==2: return 1/(s*s+2*math.cos(t)*s+1)
    G,k=coef(N,fc,th,fs); d=math.sin(t+pi/N); A=math.sin(pi/N)/d
    return (1+pbg*k)/((1+A*s)**N+k)
