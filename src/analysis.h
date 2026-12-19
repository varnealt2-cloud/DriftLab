// DriftLab. All coordinates are Raw Input counts, +Y down. No game or OS calls.
#pragma once
#include <stdint.h>
#define N 24
#define BLOCKS 6
#define CAP 65536
#define M 80
#define DEG 0.017453292519943295
typedef struct { int dx,dy,us; } Sample;
typedef struct { int n,err; Sample p[CAP]; } Sweep;
typedef struct {
    int n,span,ms,gap;
    double x,y,xx,yy,xy,tilt,peak,bow,bend,trace[M+1];
} Trial;
typedef struct { double avg,lo,hi; } Interval;
typedef struct {
    Trial t[N];
    int mode, setting, hz, cpi, retries;
    char stamp[24];
} Session;
typedef struct {
    double path,bend,peak,drift,right,left,slow,fast,range,ms[2],width[2],gap;
    double cell[4],sim,held,held0,arc[2];
    int delta,eligible,agree,speedOK,quality;
    Interval angle;
    // Continuous rotation model (degrees, Raw Accel sign convention).
    // phi minimises the mean squared vertical path error over all 24 strokes.
    double phi,phiRight,phiLeft,phiHalf;
    Interval phiCI;           // block estimates, Student t, df=5
    double gain,gainRight,gainLeft;   // held-out mean-square reduction, negative if worse
    double ms0,share[4];      // rotation, left/right mismatch, stroke-to-stroke, curve+wobble
    int fixable,settled;
} Result;
typedef struct { Interval gain; int comparable; } Comparison;

static double mag(double a){return a<0?-a:a;}
static double larger(double a,double b){return a>b?a:b;}
static double root(double x){return __builtin_sqrt(x<0?0:x);}
static int nearest(double x){
    if(!(x==x))return 0;
    if(x>=2147483646)return 2147483646;
    if(x<=-2147483646)return -2147483646;
    return (int)(x+(x>=0?.5:-.5));
}
// All accepted slopes have |y/x| <= .47. Series error below .000001 degrees.
static double degrees(double x){
    double s=0;
    for(int k=25;k>=1;k-=2) s=1.0/k-x*x*s;
    return s*x/DEG;
}
// Search limited to +/-15 degrees. No per-report rounding or mutation.
static void rotation(int d,double *c,double *s){
    double x=d*DEG,q=x*x;
    *c=1-q*(.5-q*(1./24-q*(1./720-q*(1./40320-q/3628800))));
    *s=x*(1-q*(1./6-q*(1./120-q*(1./5040-q/362880))));
}
// Four conditions per block. Line up both directions before averaging.
static int cell(int i){
    static const int order[N]={0,1,3,2, 2,3,1,0, 1,0,2,3, 3,2,0,1, 0,2,1,3, 3,1,2,0};
    return order[i];
}
static int signFor(int i){return cell(i)&1?-1:1;}
static void push(Sweep *r,int dx,int dy,int us){
    if(r->err)return;
    if(r->n>=CAP || us<0 || us>6000000 || dx>1000000 || dx< -1000000 ||
       dy>1000000 || dy< -1000000 || (r->n && us<r->p[r->n-1].us)){r->err=1;return;}
    r->p[r->n++]=(Sample){dx,dy,us};
}
static const char *measure(Sweep *r,int i,Trial *out){
    if(r->err==2)return "Another device or absolute input detected. Use only your test mouse.";
    if(r->err)return "Read error, overflow or timeout. Try a shorter sweep.";
    Trial t={0};
    int dir=signFor(i),first=-1,last=0,moves=0;
    double x=0,y=0,back=0,maxStep=0;
    for(int k=0;k<r->n;k++){
        Sample a=r->p[k];
        if(!a.dx&&!a.dy)continue;
        if(first<0)first=a.us;
        else if(a.us-last>t.gap)t.gap=a.us-last;
        last=a.us; moves++;
        double u=dir*a.dx,v=dir*a.dy;
        if(u<0)back-=u;
        maxStep=larger(maxStep,mag(u));
        x+=u;y+=v;
    }
    if(moves<12 || x<400)return x<0?"Wrong direction. Follow the arrow.":"Too little data. Move farther in one continuous sweep.";
    if(x>500000 || mag(y)>.47*x)return "Outside the horizontal test range. Check your start and end.";
    if(back>.06*x || maxStep>.18*x)return "Reversal or large jump. Stop before releasing Space.";
    if(last-first<40000 || last-first>4000000 || t.gap>180000)
        return "Timing outside limits. Sweep smoothly for 0.05 to 4 seconds.";
    t.n=r->n;t.ms=(last-first+500)/1000;t.span=(int)x;
    double len=root(x*x+y*y);
    t.x=x/len;t.y=y/len;t.tilt=degrees(y/x);
    // Integrate every segment using absolute horizontal travel as weight.
    // Turns at fixed X also contribute to peak excursion. No temporal filtering.
    double u=0,v=0,dist=0,area=0;
    int j=1;
    for(int k=0;k<r->n;k++){
        double a=u,b=v;
        u+=dir*r->p[k].dx/len;v+=dir*r->p[k].dy/len;
        if(mag(v)>.60)return "Excessive vertical excursion. Check the sweep and retry.";
        double w=mag(u-a);
        dist+=w;
        t.xx+=w*(a*a+a*u+u*u)/3;
        t.yy+=w*(b*b+b*v+v*v)/3;
        t.xy+=w*(2*a*b+a*v+u*b+2*u*v)/6;
        t.peak=larger(t.peak,mag(v)*100);
        area+=w*((a+u)*(-t.y)+(b+v)*t.x)/2;
        // First crossing display samples only. Statistics use all segments above.
        while(j<=M && u>a && u+1e-10>=j*t.x/M){
            t.trace[j]=100*(b+(v-b)*(j*t.x/M-a)/(u-a));j++;
        }
    }
    t.trace[M]=100*t.y;
    t.xx/=dist;t.yy/=dist;t.xy/=dist;
    t.bend=100*root(t.xx*t.y*t.y+t.yy*t.x*t.x-2*t.xy*t.x*t.y);
    t.bow=100*dir*area/dist;
    *out=t;return 0;
}
// Arctangent in radians. One half-angle reduction keeps |x| <= tan(pi/8),
// where the 21-term series error is below 1e-17.
static double arctan(double x){
    int neg=x<0,inv;if(neg)x=-x;
    inv=x>1;if(inv)x=1/x;
    x=x/(1+root(1+x*x));
    double q=x*x,s=0;
    for(int k=41;k>=1;k-=2)s=1.0/k-q*s;
    s*=2*x;
    if(inv)s=1.5707963267948966-s;
    return neg?-s:s;
}
static double arctan2(double y,double x){
    if(x>0)return arctan(y/x);
    if(x<0)return arctan(y/x)+(y<0?-3.141592653589793:3.141592653589793);
    return y>0?1.5707963267948966:y<0?-1.5707963267948966:0;
}
// The eigenvector solution spans +/-90 degrees, even for horizontal endpoints.
static void rotd(double deg,double *c,double *s){
    double x=deg*DEG,q=x*x,a=1,b=1;
    for(int k=20;k>=2;k-=2){
        a=1-q*a/(k*(k-1));b=1-q*b/(k*(k+1));
    }
    *c=a;*s=b*x;
}
// Mean squared vertical position after rotating a stroke by deg.
// Same transform as Raw Accel: y' = x sin + y cos, applied to every report.
static double msAt(const Trial *t,double deg){
    double c,s;rotd(deg,&c,&s);
    return larger(0,s*s*t->xx+2*c*s*t->xy+c*c*t->yy);
}
// Closed-form least squares rotation for pooled second moments:
// minimises xx sin^2 + 2 xy sin cos + yy cos^2.
static double bestAngle(double xx,double xy,double yy){
    return arctan2(-2*xy,xx-yy)/2/DEG;
}
// Pools strokes i in [first,end) by direction; dir: 0 any, +1 right, -1 left.
static double poolAngle(const Session *s,int first,int end,int dir){
    double xx=0,xy=0,yy=0;
    for(int i=first;i<end;i++){
        if(dir&&signFor(i)!=dir)continue;
        xx+=s->t[i].xx;xy+=s->t[i].xy;yy+=s->t[i].yy;
    }
    return bestAngle(xx,xy,yy);
}
// If the observed Y already includes a fixed multiplier q, a further
// driver turn d gives y' = q*x*sin(d) + y*cos(d). Refit in those axes.
static inline double driverAngle(const Session *s,int end,double q){
    if(q==1)return poolAngle(s,0,end,0);
    double xx=0,xy=0,yy=0;
    for(int i=0;i<end;i++){
        xx+=s->t[i].xx;xy+=s->t[i].xy;yy+=s->t[i].yy;
    }
    return bestAngle(q*q*xx,q*xy,yy);
}
static inline int driverGainOK(const Session *s,double q,double d){
    double c,sn;rotd(d,&c,&sn);sn*=q;
    double before[2]={0},after[2]={0};
    for(int i=N/2;i<N;i++){
        const Trial *t=&s->t[i];int side=cell(i)&1;
        before[side]+=t->yy;
        after[side]+=sn*sn*t->xx+2*sn*c*t->xy+c*c*t->yy;
    }
    for(int k=0;k<2;k++)if(!(before[k]>0 && after[k]<=.95*before[k]))return 0;
    return 1;
}
static double meanMS(const Session *s,int first,int end,int dir,double deg){
    double a=0;int n=0;
    for(int i=first;i<end;i++){
        if(dir&&signFor(i)!=dir)continue;
        a+=msAt(&s->t[i],deg);n++;
    }
    return n?a/n:0;
}
static double score(const Trial *t,int d){
    if(!d)return 100*root(t->yy);
    double c,s;rotation(d,&c,&s);
    return 100*root(s*s*t->xx+2*c*s*t->xy+c*c*t->yy);
}
// Nominal Student interval, df=5, treating whole blocks as replicates.
static Interval interval(const double *v){
    double a=0,z=0;
    for(int i=0;i<BLOCKS;i++)a+=v[i]/BLOCKS;
    for(int i=0;i<BLOCKS;i++)z+=(v[i]-a)*(v[i]-a);
    double h=2.570582*root(z/(BLOCKS*(BLOCKS-1)));
    return (Interval){a,a-h,a+h};
}
static double loss(const Session *s,int d,int first,int end){
    double a=0;
    for(int i=first;i<end;i++)a+=score(&s->t[i],d);
    return a/(end-first);
}
// The decision model.
// phi: one rotation minimising the mean squared vertical path error over all
// 24 origin-anchored strokes (closed form, exact). This is what Raw Accel's
// "Degrees of rotation" applies to every report.
// Diagnostic index in (% of chord)^2. This is not measured path energy:
// curvature and tilt can reinforce or cancel within a real stroke.
//   [0] constant tilt          mean chord tilt, both directions   -> rotation fixes
//   [1] left/right mismatch    direction means around the mean    -> not a rotation
//   [2] stroke-to-stroke       each stroke around its direction   -> consistency
//   [3] curve and wobble       each path around its own chord     -> technique
// [0..2] are an exact analysis of variance of chord tilt. A straight stroke
// tilted by T has mean squared height (100 sin T)^2 / 3 over its length.
static void rotationModel(const Session *s,Result *r){
    double means[BLOCKS],tilt[N];
    r->phi=poolAngle(s,0,N,0);
    r->phiRight=poolAngle(s,0,N,1);
    r->phiLeft=poolAngle(s,0,N,-1);
    for(int b=0;b<BLOCKS;b++)means[b]=poolAngle(s,b*4,b*4+4,0);
    r->phiCI=interval(means);
    double m=0,mr=0,ml=0,within=0,curve=0;
    for(int i=0;i<N;i++){
        tilt[i]=100*s->t[i].y;   // normalized vertical endpoint
        m+=tilt[i]/N;
        if(signFor(i)>0)mr+=tilt[i]/(N/2);else ml+=tilt[i]/(N/2);
        curve+=s->t[i].bend*s->t[i].bend/N;
    }
    for(int i=0;i<N;i++){double d=tilt[i]-(signFor(i)>0?mr:ml);within+=d*d/N;}
    double parts[4]={m*m/3,((mr-m)*(mr-m)+(ml-m)*(ml-m))/2/3,within/3,curve};
    double total=parts[0]+parts[1]+parts[2]+parts[3];
    r->ms0=total;
    for(int k=0;k<4;k++)r->share[k]=total>0?parts[k]/total:0;
    // Cross-validation: fit on the first 12 strokes, judge on the last 12.
    r->phiHalf=poolAngle(s,0,N/2,0);
    double h0=meanMS(s,N/2,N,0,0),h1=meanMS(s,N/2,N,0,r->phiHalf);
    double r0=meanMS(s,N/2,N,1,0),r1=meanMS(s,N/2,N,1,r->phiHalf);
    double l0=meanMS(s,N/2,N,-1,0),l1=meanMS(s,N/2,N,-1,r->phiHalf);
    r->gain=h0>0?1-h1/h0:0;r->gainRight=r0>0?1-r1/r0:0;r->gainLeft=l0>0?1-l1/l0:0;
    int clear=(r->phiCI.lo>0&&r->phi>0)||(r->phiCI.hi<0&&r->phi<0);
    // Opposing directions or paces, and a repeatable bow with flat
    // endpoints, must not be mistaken for a correctable axis offset.
    int stable=r->share[0]>.5 && r->agree>=18 && r->range<2;
    for(int k=0;k<4;k++)if(r->cell[k]*r->phi>=0)stable=0;
    r->fixable=s->mode!=1&&r->quality&&r->speedOK&&stable&&clear&&
        mag(r->phi)>=.15&&mag(r->phi)<=30&&r->gain>=.05&&r->gainRight>=.05&&r->gainLeft>=.05;
    // Small residual bias is different from a wide interval crossing zero.
    r->settled=r->quality&&r->speedOK&&mag(r->phi)<.15&&r->bend<.5&&
        mag(r->right-r->left)<.5&&r->range<1 && r->path<.6;
}
static Result analyze(const Session *s){
    Result r={0};double means[BLOCKS]={0},lo=90,hi=-90;
    for(int i=0;i<N;i++){
        const Trial *t=s->t+i;int q=cell(i),p=q/2;
        means[i/4]+=t->tilt/4;
        r.cell[q]+=t->tilt/6;r.ms[p]+=t->ms/12.;r.width[p]+=t->span/12.;
        r.arc[q%2]+=t->bow/12;
        r.bend+=t->bend/N;r.peak+=t->peak/N;r.drift+=100*mag(t->y)/N;
        r.gap=larger(r.gap,t->gap/1000.);
    }
    for(int k=0;k<4;k++){
        if(r.cell[k]<lo)lo=r.cell[k];
        if(r.cell[k]>hi)hi=r.cell[k];
    }
    r.angle=interval(means);r.range=hi-lo;
    r.right=(r.cell[0]+r.cell[2])/2;r.left=(r.cell[1]+r.cell[3])/2;
    r.slow=(r.cell[0]+r.cell[1])/2;r.fast=(r.cell[2]+r.cell[3])/2;
    r.path=loss(s,0,0,N);
    double best=loss(s,0,0,N/2);
    for(int d=-15;d<=15;d++){
        double v=loss(s,d,0,N/2);
        if(v<best-1e-8){best=v;r.delta=d;}
    }
    r.sim=loss(s,r.delta,0,N);
    r.held=loss(s,r.delta,N/2,N);r.held0=loss(s,0,N/2,N);
    int wins[4]={0};
    for(int i=0;i<N;i++){
        const Trial *t=s->t+i;
        if(t->tilt*r.angle.avg>0)r.agree++;
        if(i>=N/2 && score(t,r.delta)<score(t,0))wins[cell(i)]++;
    }
    r.speedOK=r.width[1]*r.ms[0]>1.2*r.width[0]*r.ms[1];
    r.quality=r.gap<=80 && s->retries<=6;
    r.eligible=s->mode!=1 && r.delta && r.delta>=-14 && r.delta<=14 &&
        r.quality && r.speedOK && r.agree>=20 &&
        (r.angle.lo>.5||r.angle.hi<-.5) && r.range<2 &&
        r.held<.90*r.held0 && mag(r.angle.avg+r.delta)<mag(r.angle.avg);
    for(int k=0;k<4;k++)if(wins[k]<2)r.eligible=0;
    rotationModel(s,&r);
    return r;
}
static Comparison compare(const Session *a,const Session *b){
    double g[BLOCKS]={0};int ok=a->hz==b->hz && a->cpi==b->cpi;
    if(b->mode!=4 && a->setting!=b->setting)ok=0;
    Result x=analyze(a),y=analyze(b);
    for(int k=0;k<BLOCKS;k++)
        g[k]=loss(a,0,k*4,k*4+4)-loss(b,0,k*4,k*4+4);
    for(int k=0;k<2;k++){
        if(mag(y.width[k]/x.width[k]-1)>.20 || mag(y.ms[k]/x.ms[k]-1)>.30)ok=0;
    }
    if(!x.quality||!y.quality||!x.speedOK||!y.speedOK||a->mode==1||b->mode==1)ok=0;
    return (Comparison){interval(g),ok};
}
