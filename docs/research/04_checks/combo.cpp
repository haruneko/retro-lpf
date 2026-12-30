// 01(構造)と 02(歪み)を組み合わせた確認。fs は内部レート。
// comp: 0=補償なし 1=入力×(1+ck) 2=帰還の中で補償 k*tanh(y-c*x)
#include <cmath>
#include <cstdio>
#include <vector>
#include <complex>
#include <algorithm>
using namespace std; const double PI=acos(-1.0);
struct F{int N,comp,it; double k,g,s[4]={0,0,0,0}; double c=0.5;
 F(int n,double q,double over,double fc,double fs,int comp_,int it_=2):N(n),comp(comp_),it(it_){
  double th=PI/2*(1-(1-q)*(1-q)),A=1; if(N==2)k=2-2*cos(th); else{k=pow(sin(th)/sin(th+PI/N),N);A=sin(PI/N)/sin(th+PI/N);}
  k*=over; g=tan(PI*fc/fs)/A;}
 double op(double x){double G=g/(1+g),b=1-G,u;
  if(N==2){double a=k*G*b,c0=G*b*x+b*b*s[0]-b*s[1]; double w=c0/(1-a);
   for(int i=0;i<it;i++){double t=tanh(w);w-=(w-a*t-c0)/(1-a*(1-t*t));} u=x+k*tanh(w);}
  else{double S=0;for(int i=0;i<N;i++)S=G*S+b*s[i]; double Gn=pow(G,N),a=k*Gn,xi=x,off=0; if(comp==1)xi=x*(1+c*k); if(comp==2)off=c*x;
   double c0=Gn*xi+S-off,w=c0/(1+a); for(int i=0;i<it;i++){double t=tanh(w);w-=(w+a*t-c0)/(1+a*(1-t*t));} u=xi-k*tanh(w);}
  double y=u;for(int i=0;i<N;i++){double v=(y-s[i])*G;y=v+s[i];s[i]=y+v;} return y;}};
double db(double x){return 20*log10(max(x,1e-15));}
double amp(const vector<double>&v,double f,double fs){complex<double>a=0;double W=0;int n=v.size();for(int i=0;i<n;i++){double w=.5-.5*cos(2*PI*i/n);W+=w;a+=w*v[i]*polar(1.0,-2*PI*f*i/fs);}return 2*abs(a)/W;}
int main(){double fs=96000;int M=96000;
 puts("== 低音 94Hz / fc1k: N comp q | 入力dBFS | 出力ゲインdB  THD dB  ピーク");
 for(int N:{2,3,4})for(int comp:{0,1,2}){if(N==2&&comp)continue;for(double q:{0.5,0.8,1.0})for(double in:{-24.,-12.,0.,12.}){
  F f(N,q,1,1000,fs,comp);double A=pow(10,in/20),pk=0;vector<double>v(M);for(int i=0;i<M+48000;i++){double y=f.op(A*sin(2*PI*94*i/fs));if(i>=48000){v[i-48000]=y;pk=max(pk,fabs(y));}}
  double a1=amp(v,94,fs),h=0;for(int j=2;j<9;j++){double a=amp(v,94*j,fs);h+=a*a;}
  printf("%d %d %.1f | %4.0f | %6.1f %6.1f %6.2f\n",N,comp,q,in,db(a1/A),db(sqrt(h)/a1),pk);}}
 puts("== 自己発振: N fc over -> 音程(cent) 音量dBFS");
 for(int N:{2,3,4})for(double fc:{200.,5000.,15000.})for(double ov:{1.05,1.3}){F f(N,1,ov,fc,fs,2);f.op(.5);for(int i=0;i<400000;i++)f.op(0);
  double p=0,z0=-1,z=0;int c=0;double pr=f.op(0);for(int i=0;i<200000;i++){double y=f.op(0);p=max(p,fabs(y));if(pr<0&&y>=0){z=i-y/(y-pr);if(z0<0)z0=z;else c++;}pr=y;}
  printf("%d %5.0f %.2f -> %7.1f %6.1f\n",N,fc,ov,c?1200*log2(c*fs/(z-z0)/fc):NAN,db(p));}
 puts("== Newton 2回 vs 40回(0dBFS矩形波331.7Hz q=.95) 誤差dB");
 for(int N:{2,3,4})for(int comp:{1,2})for(double fc:{1000.,5000.,20000.}){if(N==2&&comp==2)continue;F a(N,.95,1,fc,fs,comp,2),b(N,.95,1,fc,fs,comp,40);double e=0,p=0;for(int i=0;i<96000;i++){double x=fmod(331.7*i/fs,1)<.5?1:-1,ya=a.op(x),yb=b.op(x);e+=pow(ya-yb,2);p+=yb*yb;}printf("%d %d %5.0f %6.0f\n",N,comp,fc,10*log10(max(e/p,1e-30)));}
 puts("== 折り返し 0dBFS帯域制限ノコギリ1101Hz q=.95: 20kHz以下の倍音以外/全体 dB");
 for(int N:{2,3,4})for(int comp:{1,2})for(double fc:{2000.,10000.,18000.}){if(N==2&&comp==2)continue;F f(N,.95,1,fc,fs,comp);int n=9600*4;double f0=1100;vector<double>v(n);for(int i=0;i<n+96000;i++){double x=0;for(int h=1;h*f0<20000;h++)x+=sin(2*PI*h*f0*i/fs)/h;x*=2/PI*.85;double y=f.op(x);if(i>=96000)v[i-96000]=y;}
  double tot=0,har=0,bad=0;double df=fs/n;for(int b=4;b*df<20000;b+=1){double fr=b*df;if(fabs(remainder(fr,100))>1e-6)continue;complex<double>a=0;for(int i=0;i<n;i++)a+=v[i]*polar(1.0,-2*PI*double((long long)b*i%n)/n);double e=norm(a);tot+=e;(fabs(remainder(fr,f0))<1e-6?har:bad)+=e;}
  printf("%d %d %5.0f %6.0f\n",N,comp,fc,10*log10(max(bad/tot,1e-30)));}
 puts("== 全つまみ乱数+12dBFS雑音の最大出力dBFS(内部fs)");
 for(int N:{2,3,4})for(int comp:{1,2}){if(N==2&&comp==2)continue;F f(N,1,1,1000,fs,comp);unsigned r=1;auto R=[&]{r=r*1664525u+1013904223u;return r/4294967296.0;};double p=0;for(int i=0;i<3000000;i++){if(i%32==0){F h(N,R(),1+.05*R(),20*pow(1100,R()),fs,comp);f.k=h.k;f.g=h.g;}p=max(p,fabs(f.op(4*(2*R()-1))));}printf("%d %d %6.1f %s\n",N,comp,db(p),isfinite(p)?"ok":"NG");}
}
