'use strict';
/* Versión web del motor de Source/dsp: Drive, EQ, ancho, altavoz no lineal, ruido y medidores.
   Salida de 8 canales: 0-1 limpia, 2-3 hacia la convolución, 4-5 ruido, 6-7 entrada sin tocar. */
const DRV=[[40,8,0,1,0,6000,.25],[75,.95,-1,2,0,1700,.95],[520,.16,-9,4,-9,8500,.1],[170,.4,-6,3,-4,5000,.25],[110,.26,-8,4,-4,7500,.2],[360,.18,-8,4,-8,7000,.12],[60,1.1,-1,2,3,3800,.7]];
const lin=d=>Math.pow(10,d/20),TAU=Math.PI*2;
function svf(i,hz,db,q,sr){const A=Math.pow(10,db/40);let g=Math.tan(Math.PI*Math.min(hz,sr*.47)/sr),k,m0=1,m1,m2;
  if(i===0){g/=Math.sqrt(A);k=1/q;m1=k*(A-1);m2=A*A-1;}else if(i===4){g*=Math.sqrt(A);k=1/q;m0=A*A;m1=k*(1-A)*A;m2=1-A*A;}else{k=1/(q*A);m1=k*(A*A-1);m2=0;}
  const a1=1/(1+g*(g+k));return{g,k,m0,m1,m2,a1,a2:g*a1,a3:g*g*a1};}
class Noise{constructor(sr){this.sr=sr;this.r=0x1234567;this.lp=[new Float64Array(15),new Float64Array(15)];this.pk=[[0,0,0],[0,0,0]];this.cars=[{w:sr*.7,p:1},{w:sr*3.1,p:1}];this.hum=this.eng=this.slow=0;this.cur=-1;this.fade=1;
  this.v=Array.from({length:9},(_,i)=>({f0:92+17*i,left:sr*.05*i,pan:.12+.76*((i*5)%9)/8,ph:0,amp:0,tg:0,tl:0,on:1,f:[500,1500,2500],ft:[500,1500,2500],s:new Float64Array(6)}));}
 w(){let r=this.r;r^=r<<13;r^=r>>>17;r^=r<<5;this.r=r;return r*4.6566129e-10;}
 u(){return .5+.5*this.w();}
 k(h){return 1-Math.exp(-TAU*Math.min(h,this.sr*.4)/this.sr);}
 pink(c,w){const p=this.pk[c];p[0]=.99765*p[0]+w*.099046;p[1]=.963*p[1]+w*.2965164;p[2]=.57*p[2]+w*1.0526913;return(p[0]+p[1]+p[2]+w*.1848)*.25;}
 render(L,R,n,type,d){if(this.cur<0)this.cur=type;[this.traffic,this.room,this.chat][this.cur].call(this,L,R,n);const kc=this.k(d[5]),kb=this.k(140),kh=this.k(26),st=1/(this.sr*.02),up=type===this.cur;
  for(let i=0;i<n;i++){this.fade=Math.min(1,Math.max(0,this.fade+(up?st:-st)));for(let c=0;c<2;c++){const o=c?R:L,s=this.lp[c];s[10]+=kc*(o[i]-s[10]);s[11]+=kc*(s[10]-s[11]);s[12]+=kb*(s[11]-s[12]);const v=s[11]+d[6]*s[12];s[13]+=kh*(v-s[13]);s[14]+=kh*(v-s[13]-s[14]);o[i]=(v-s[13]-s[14])*this.fade;}}
  if(!up&&this.fade<=0)this.cur=type;}
 traffic(L,R,n){const kr=this.k(75),k2=this.k(130),t1=this.k(1100),t0=this.k(320);for(const c of this.cars)if(c.p>=1&&c.w<=0){c.p=0;c.s=1/(this.sr*(2.6+3.2*this.u()));c.d=this.u()>.5?1:-1;c.z=.5+.8*this.u();}
  for(let i=0;i<n;i++){let a=0,b=0;for(const c of this.cars){if(c.p>=1){c.w--;continue;}c.p+=c.s;if(c.p>=1){c.w=this.sr*(1+5*this.u());continue;}const x=(c.p-.5)*7,q=c.z/(1+x*x*1.6),p=.5+.42*c.d*x/Math.sqrt(1+x*x);a+=q*(1-p);b+=q*p;}
   this.eng=(this.eng+27.5/this.sr*(1+.02*this.slow))%1;this.slow+=.0002*(this.w()*30-this.slow);const e=this.eng*TAU,m=(Math.sin(e)+.8*Math.sin(2*e+.7)+.35*Math.sin(3*e))*.021,cm=this.w();
   for(let c=0;c<2;c++){const s=this.lp[c],w=this.w(),p=c?b:a;s[0]+=kr*(.75*cm+.66*w-s[0]);s[1]+=k2*(s[0]-s[1]);s[2]+=t1*(w-s[2]);s[3]+=t0*(s[2]-s[3]);(c?R:L)[i]=2.1*s[1]*(1+1.3*p)+(s[2]-s[3])*(.1+.8*p)+1.2*s[3]*(.16+.9*p)+m;}}}
 room(L,R,n){const k1=this.k(190),k2=this.k(850);for(let i=0;i<n;i++){this.hum=(this.hum+60/this.sr)%1;this.slow+=.00005*(this.w()*60-this.slow);const e=this.hum*TAU,h=.03*Math.sin(2*e)+.016*Math.sin(e)+.01*Math.sin(4*e+1),cm=this.w();
   for(let c=0;c<2;c++){const s=this.lp[c],p=this.pink(c,.55*cm+.8*this.w());s[4]+=k1*(p-s[4]);s[5]+=k2*(p-s[5]);s[6]+=k2*(s[5]-s[6]);(c?R:L)[i]=.25*(s[4]*(1+.12*this.slow)+.62*s[6]+.04*p)+h;}}}
 chat(L,R,n){for(let i=0;i<n;i++){const p=this.pink(0,this.w())*.045;L[i]=p;R[i]=.7*p+.035*this.pink(1,this.w());}const ka=this.k(14),kf=1-Math.pow(1-this.k(9),n),LV=[1,.55,.28];
  for(const v of this.v){if(v.left<=0)this.syl(v);v.left-=n;const C=[];for(let b=0;b<3;b++){v.f[b]+=kf*(v.ft[b]-v.f[b]);const g=Math.tan(Math.PI*Math.min(v.f[b],this.sr*.42)/this.sr),k=b?.11:.16,a1=1/(1+g*(g+k));C.push([k,a1,g*a1,g*g*a1]);}
   const inc=v.f0/this.sr,gl=Math.sqrt(1-v.pan)*1.65,gr=Math.sqrt(v.pan)*1.65,s=v.s;
   for(let i=0;i<n;i++){v.amp+=ka*(v.tg-v.amp);v.ph+=inc;if(v.ph>=1)v.ph--;const pu=v.ph<.42?v.ph*v.ph*(.42-v.ph)*34-.18:-.18;v.tl+=.35*(pu-v.tl);const x=(v.on?(pu-.55*v.tl)*2.4+.05*this.w():.3*this.w())*v.amp;let y=0;
    for(let b=0;b<3;b++){const[k,a1,a2,a3]=C[b],j=b*2,v3=x-s[j+1],v1=a1*s[j]+a2*v3,v2=s[j+1]+a2*s[j]+a3*v3;s[j]=2*v1-s[j];s[j+1]=2*v2-s[j+1];y+=LV[b]*k*v1;}L[i]+=y*gl;R[i]+=y*gr;}}}
 syl(v){const VW=[[730,1090,2440],[530,1840,2480],[390,1990,2550],[570,840,2410],[440,1020,2240],[300,870,2240]],r=this.u(),ps=r<.16;v.on=r<.86?1:0;v.tg=ps?0:v.on?.45+.75*this.u():.35;const t=VW[Math.min(5,Math.floor(this.u()*6))],z=.92+.3*(v.f0-90)/150;
  for(let b=0;b<3;b++)v.ft[b]=(v.on?t[b]:1700+1500*b)*z;v.f0=Math.min(250,Math.max(85,v.f0*(1+.09*this.w())));v.left+=this.sr*(ps?.25+.7*this.u():v.on?.11+.16*this.u():.05+.05*this.u());}
}
class StreetDSP{constructor(sr){this.sr=sr;this.P=null;this.drive=1;this.width=1;this.comp=1;this.ng=0;this.b=Array.from({length:5},()=>({s:new Float64Array(4)}));this.env=0;this.lo=[0,0,0,0];this.d=DRV[1].slice();this.noise=new Noise(sr);
  const kf=(f,Q)=>{const K=Math.tan(Math.PI*f/sr);return[K,1+K/Q+K*K,Q];};{const[K,a,Q]=kf(1681.974450955533,.7071752369554196),V=Math.pow(10,3.999843853973347/20),B=Math.pow(V,.4996667741545416);this.sh=[(V+B*K/Q+K*K)/a,2*(K*K-V)/a,(V-B*K/Q+K*K)/a,2*(K*K-1)/a,(1-K/Q+K*K)/a];}
  {const[K,a,Q]=kf(38.13547087602444,.5003270373238773);this.hp=[1,-2,1,2*(K*K-1)/a,(1-K/Q+K*K)/a];}this.z=new Float64Array(8);this.reset();this.m={i:[0,0],o:[0,0]};this.kl=1-Math.exp(-TAU*150/sr);this.lq=[0,0,0,0];this.e=[0,0,0,0,0,0,0];}
 reset(){this.sum=0;this.cnt=0;this.last=[];this.hist=new Float64Array(1200);this.hits=new Float64Array(1200);this.st=-100;this.int=-100;}
 set(P){this.P=P;}
 process(iL,iR,O,n){const P=this.P,sr=this.sr;if(!P)return;const[cl,cr,vl,vr,nl,nr,dl,dr]=O,k=1-Math.exp(-n/(.012*sr)),td=lin(P.drive),tw=P.mono?0:P.width/100,tc=P.auto?lin(-P.drive-(P.eqComp||0)):1;
  const d0=this.drive,w0=this.width,c0=this.comp;this.drive+=k*(td-d0);this.width+=k*(tw-w0);this.comp+=k*(tc-c0);
  for(let i=0;i<n;i++){dl[i]=iL[i];dr[i]=iR[i];const u=(i+1)/n,g=d0+(this.drive-d0)*u;cl[i]=iL[i]*g;cr[i]=iR[i]*g;this.m.i[0]=Math.max(this.m.i[0],Math.abs(iL[i]));this.m.i[1]=Math.max(this.m.i[1],Math.abs(iR[i]));}
  for(let q=0;q<5;q++){const b=this.b[q],t=P.eq[q],db=P.eqon?t[1]:0;if(b.db===undefined){b.hz=t[0];b.db=db;b.q=t[2];b.c=svf(q,b.hz,b.db,b.q,sr);}
   if(Math.abs(db)<.004&&Math.abs(b.db)<.0005){b.db=0;b.hz=t[0];b.q=t[2];b.s.fill(0);b.c=svf(q,b.hz,0,b.q,sr);continue;}
   const o=b.c;b.db+=k*(db-b.db);b.hz*=Math.pow(t[0]/b.hz,k);b.q+=k*(t[2]-b.q);const c=b.c=svf(q,b.hz,b.db,b.q,sr);
   for(let h=0;h<2;h++){const x=h?cr:cl;let a=b.s[h*2],e=b.s[h*2+1];for(let i=0;i<n;i++){const u=(i+1)/n,mx=(y,z)=>y+u*(z-y),a1=mx(o.a1,c.a1),a2=mx(o.a2,c.a2),a3=mx(o.a3,c.a3),v0=x[i],v3=v0-e,v1=a1*a+a2*v3,v2=e+a2*a+a3*v3;a=2*v1-a;e=2*v2-e;x[i]=mx(o.m0,c.m0)*v0+mx(o.m1,c.m1)*v1+mx(o.m2,c.m2)*v2;}b.s[h*2]=a;b.s[h*2+1]=e;}}
  const D=DRV[P.dev];for(let i=0;i<7;i++)this.d[i]+=k*(D[i]-this.d[i]);const d=this.d,g=Math.tan(Math.PI*d[0]/sr),q=1.41421,a1=1/(1+g*(g+q)),a2=g*a1,a3=g*a2,th=lin(d[2]),at=1-Math.exp(-1/(.0015*sr)),re=1-Math.exp(-1/(.14*sr)),sl=1-1/Math.max(1,d[3]),lo=this.lo;
  const simOn=!P.mode&&P.sim&&!P.byp;
  for(let i=0;i<n;i++){const u=(i+1)/n,w=w0+(this.width-w0)*u,cg=c0+(this.comp-c0)*u,m=.5*(cl[i]+cr[i]),s=.5*(cl[i]-cr[i])*w;let l=m+s,r=m-s;
   if(simOn){let x=[l,r];for(let c=0;c<2;c++){const j=c*2,v3=x[c]-lo[j+1],v1=a1*lo[j]+a2*v3,v2=lo[j+1]+a2*lo[j]+a3*v3;lo[j]=2*v1-lo[j];lo[j+1]=2*v2-lo[j+1];x[c]+=d[1]*Math.tanh(v2/d[1])-v2;}
    const p=Math.max(Math.abs(x[0]),Math.abs(x[1]));this.env+=(p>this.env?at:re)*(p-this.env);const gr=this.env>th&&sl>0?Math.pow(th/this.env,sl):1;vl[i]=x[0]*gr*cg;vr[i]=x[1]*gr*cg;}else{vl[i]=vr[i]=0;}
   l*=cg;r*=cg;cl[i]=l;cr[i]=r;}
  const tn=!simOn||P.nmute||P.noise<.05?0:lin(-37+39*Math.pow(P.noise/100,.75)),n0=this.ng;this.ng+=k*(tn-n0);
  if(tn>0||this.ng>1e-5){this.noise.render(nl,nr,n,P.ntype,d);for(let i=0;i<n;i++){const z=n0+(this.ng-n0)*(i+1)/n;nl[i]*=z;nr[i]*=z;}}else{nl.fill(0);nr.fill(0);}
  this.meter(cl,cr,n);}
 bq(c,o,x){const z=this.z,y=c[0]*x+z[o];z[o]=c[1]*x-c[3]*y+z[o+1];z[o+1]=c[2]*x-c[4]*y;return y;}
 meter(l,r,n){let ll=0,rr=0,lr=0,lm=0,ls=0;const q=this.lq,k=this.kl;for(let i=0;i<n;i++){const a=l[i],b=r[i],x=this.bq(this.hp,2,this.bq(this.sh,0,a)),y=this.bq(this.hp,6,this.bq(this.sh,4,b));this.sum+=x*x+y*y;if(++this.cnt>=this.sr*.1)this.block();ll+=a*a;rr+=b*b;lr+=a*b;
   q[0]+=k*(.5*(a+b)-q[0]);q[1]+=k*(q[0]-q[1]);q[2]+=k*(.5*(a-b)-q[2]);q[3]+=k*(q[2]-q[3]);lm+=q[1]*q[1];ls+=q[3]*q[3];}
  const f=Math.exp(-n/(this.sr*.4)),s=Math.exp(-n/(this.sr*1.5)),e=this.e;e[0]=e[0]*f+ll;e[1]=e[1]*f+rr;e[2]=e[2]*f+lr;e[3]=e[3]*s+.25*(ll+rr+2*lr);e[4]=e[4]*s+.25*(ll+rr-2*lr);e[5]=e[5]*s+lm;e[6]=e[6]*s+ls;}
 block(){const L=p=>p>1e-10?-.691+10*Math.log10(p):-100;this.last.push(this.sum/this.cnt);if(this.last.length>30)this.last.shift();this.sum=this.cnt=0;const m=c=>this.last.slice(-c).reduce((a,b)=>a+b,0)/c;if(this.last.length<4)return;this.st=L(m(this.last.length));const p=m(4),db=L(p);if(db<-70)return;const b=Math.min(1199,Math.floor((db+70)*10));this.hist[b]+=p;this.hits[b]++;
  let s=0,c=0;for(let i=0;i<1200;i++){s+=this.hist[i];c+=this.hits[i];}const g=L(s/c)-10;s=c=0;for(let i=Math.max(0,Math.ceil((g+70)*10));i<1200;i++){s+=this.hist[i];c+=this.hits[i];}if(c)this.int=L(s/c);}
 take(){const e=this.e,m=this.m,D=Math.sqrt(e[0]*e[1]),r={i:m.i,st:this.st,int:this.int,corr:D>1e-9?e[2]/D:1,side:e[3]+e[4]>1e-9?100*e[4]/(e[3]+e[4]):0,low:e[5]+e[6]>1e-9?100*e[6]/(e[5]+e[6]):0};this.m={i:[0,0],o:[0,0]};return r;}
}
