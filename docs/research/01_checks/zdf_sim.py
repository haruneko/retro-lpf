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
fs=48000
print("C1 impulse response vs analytic, max err dB (20..20k)")
for N in(2,3,4):
  for fc in(200,5000,15000):
    f=F(N); G,k=coef(N,fc,math.acos(.1),fs); n=48000
    h=np.array([f.tick(1. if i==0 else 0.,G,k) for i in range(n)]); X=np.fft.rfft(h); fr=np.fft.rfftfreq(n,1/fs)[20:20001]
    print(N,fc,'%.2e'%np.max(np.abs(20*np.log10(abs(X[20:20001])/abs(Hd(N,fc,math.acos(.1),fs,fr))))))
def freq(y,fs):
    y=np.array(y); i=np.where((y[:-1]<0)&(y[1:]>=0))[0]; t=i-y[i]/(y[i+1]-y[i]); return (len(t)-1)/(t[-1]-t[0])*fs
print("C2 self-osc freq with tanh in feedback, over=0.05/0.3; cents error; amplitude")
for N in(2,3,4):
  for fc in(200,1000,5000,10000,16000):
    for ov in(.05,.3):
      f=F(N); G,k=coef(N,fc,pi/2,fs,ov); y=[f.tick(1. if i==0 else 0.,G,k,True) for i in range(40000)]
      y=y[20000:]; fq=freq(y,fs); print(N,fc,ov,'%.1f Hz %.1f cent peak %.3f'%(fq,1200*math.log2(fq/fc),max(map(abs,y))))
print("C3 N=3: tan(pi*fc/sqrt3/fs) vs tan(pi fc/fs)/sqrt3")
for fc in(1000,5000,10000):
    g=math.tan(pi*fc/math.sqrt(3)/fs); fo=math.atan(math.sqrt(3)*g)*fs/pi; print(fc,round(fo,1),round(1200*math.log2(fo/fc),1),'cent')
print("C3b if A keeps growing past 90deg: limit cycle flat by")
for z in(-.02,-.05,-.1):
    th=math.acos(z)
    for N in(3,4):
        A=math.sin(pi/N)/math.sin(th+pi/N); print(N,z,round(1200*math.log2(AC[N]/A),1))
print("C4 random cutoff jumps every sample/every 32, zeta .01, linear: max |out| for white noise in +-1 vs static max")
rng=np.random.default_rng(1)
for N in(2,3,4):
  for per in(1,8,32,0):
    f=F(N); m=0; x=rng.uniform(-1,1,96000)
    for i in range(96000):
        if i==0 or (per and i%per==0): G,k=coef(N,1000 if not per else 20*1000**rng.random(),math.acos(.01),fs)
        m=max(m,abs(f.tick(x[i],G,k)))
    print(N,per,'%.2f'%m)
print("C5 knob: th=90*(1-(1-r)^2)*... table peak over DC dB")
w=np.logspace(-2,1,20001); s=1j*w
for r in(0,.1,.2,.3,.4,.5,.6,.7,.8,.9,.95):
    q=min(r/.95,1); th=pi/2*(1-(1-q)**2); z=math.cos(th); o=[]
    for N in(2,3,4):
        if N==2: h=1/(s*s+2*z*s+1);k=2-2*z;dc=0
        else:
            d=math.sin(th+pi/N);k=(math.sin(th)/d)**N;A=math.sin(pi/N)/d;h=1/((1+A*s)**N+k); dc=20*math.log10((1+.5*k)/(1+k))
        a=20*np.log10(abs(h)/abs(h[0])); o.append('k%.3f pk%.1f dc%.1f'%(k,a.max(),dc))
    print(r,'zeta %.4f'%z,o)
print("C6 digital vs analog dB error at f, 4pole/2pole zeta .1")
for N in(2,4):
  for fc in(1000,5000,10000):
    for ff in(10000,16000,20000):
      row=[]
      for sr in(44100,48000,96000,192000):
        d=20*np.log10(abs(Hd(N,fc,math.acos(.1),sr,np.array([float(ff)]))))[0]
        a=20*np.log10(abs(Hd(N,fc,math.acos(.1),1e8,np.array([float(ff)]))))[0]; row.append(round(d-a,1))
      print(N,fc,ff,row)
print("C7 tap of 4-pole ladder: peak over DC, f3, zeta"); w=np.logspace(-3,1.5,200001); s=1j*w
for k in(0,1,2,3,3.6,3.9):
    o=[]
    for t in(2,3,4):
        h=20*np.log10(abs((1+s)**(4-t)/(k+(1+s)**4))); r=h-h[0]; o.append('y%d pk%.1f@%.2f f3 %.2f 8fc %.1f'%(t,r.max(),w[r.argmax()],w[np.where(r<-3.01)[0][0]],np.interp(8,w,r)))
    print(k,o)
