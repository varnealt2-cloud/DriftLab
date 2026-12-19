#include <stdio.h>
#include <math.h>
#include <stdlib.h>
// Remain active under -DNDEBUG and optimized Zig builds.
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL at line %d: %s\n",__LINE__,#x); exit(1); } } while(0)
#include "checks.h"
static Sweep r;
static Session a,b;
static Result run(Session *s,double angle,double curve,int hz,int type){
    for(int i=0;i<N;i++){
        double x=angle;
        if(type==1)x*=signFor(i);
        if(type==2 && cell(i)>1)x=-angle;
        if(type==3 && i>=12)x=-angle;
        if(type==4)x+=((i*11)%7-3)*.13;
        synthetic(&r,i,tan(x*DEG),curve,hz);
        CHECK(!measure(&r,i,s->t+i));
    }
    return analyze(s);
}
int main(void){
    CHECK(selfcheck(&r));
    int rates[]={125,250,500,1000,2000,4000,8000};
    puts("Hz    Given(deg) Recovered  Fit  RMS before   Held-out rotated (%)");
    double worst=0;
    for(int j=0;j<7;j++){
        for(int k=-12;k<=12;k++){
            Result y=run(&a,k,0,rates[j],0);
            worst=fmax(worst,fabs(y.angle.avg-k));
            CHECK(fabs(y.angle.avg-k)<.004 && y.delta==-k);
            CHECK(y.held<.01 && !!y.eligible==(k!=0));
            if(k==4 || k==-3)printf("%4d  %+5d      %+8.4f  %+3d  %9.4f     %.4f\n",rates[j],k,y.angle.avg,y.delta,y.path,y.held);
        }
    }
    printf("175 angle/rate cases. Max absolute angle error %.6f degrees\n",worst);
    Result y=run(&a,0,.04,8000,0);
    printf("4%% peak parabola: peak %.4f, bend %.4f, end error %.4f, eligible %d\n",y.peak,y.bend,y.drift,y.eligible);
    CHECK(!y.eligible && fabs(y.peak-4)<.01 && fabs(y.bend-4*sqrt(8./15))<.01);
    CHECK(y.arc[0]>2.6 && y.arc[1]>2.6);
    for(int k=1;k<=3;k++)CHECK(!run(&a,4,0,1000,k).eligible);
    y=run(&a,3,.01,2000,4);
    printf("Mixed tilt, noise and curve: %.3f deg [%.3f, %.3f], candidate %+d, holdout %.3f -> %.3f\n",y.angle.avg,y.angle.lo,y.angle.hi,y.delta,y.held0,y.held);
    CHECK(y.eligible && y.delta==-3 && y.bend>.6);
    run(&b,0,.01,2000,4);
    Comparison c=compare(&a,&b);
    CHECK(c.comparable && c.gain.lo>0 && compare(&b,&a).gain.hi<0);
    CHECK(compare(&b,&b).gain.avg==0);
    b.hz=500;CHECK(!compare(&a,&b).comparable);
    b.hz=0;b.retries=8;CHECK(!compare(&a,&b).comparable);
    CHECK(!run(&a,.2,0,8000,0).eligible);
    CHECK(!run(&a,16,0,8000,0).eligible);
    synthetic(&r,0,0,0,125); CHECK(measure(&r,1,a.t));
    push(&r,-3000,0,1001000);CHECK(measure(&r,0,a.t));
    r.n=r.err=0;CHECK(measure(&r,0,a.t));
    for(int i=0;i<48000;i++)push(&r,1,i%2?1:-1,i*125);
    CHECK(r.n==48000 && !r.err);CHECK(measure(&r,0,a.t));
    for(int i=0;i<48000;i++)push(&r,1,1,6000000);
    CHECK(r.err && r.n==CAP);
    // Independent of the measurement series approximation: libm reference.
    for(int k=-15;k<=15;k++){
        double co,si;rotation(k,&co,&si);
        CHECK(fabs(sin(k*DEG)-si)<1e-11 && fabs(cos(k*DEG)-co)<1e-11);
        CHECK(fabs(co*co+si*si-1)<1e-11);
    }
    // Variable speed and a non-parabolic S path with zero endpoint drift.
    r.n=r.err=0;
    int lastX=0,lastY=0;
    for(int k=1;k<=8000;k++){
        double u=k/8000.;u=u*u;
        int x=nearest(6000*u),y=nearest(180*sin(2*3.141592653589793*u));
        push(&r,x-lastX,y-lastY,k*125); lastX=x;lastY=y;
    }
    CHECK(!measure(&r,0,a.t) && a.t[0].tilt==0);
    CHECK(fabs(a.t[0].bend-3/sqrt(2))<.01 && fabs(a.t[0].bow)<.01);
    printf("Variable-speed S path: bend %.4f, signed bow %.4f, peak %.4f\n",a.t[0].bend,a.t[0].bow,a.t[0].peak);
    // A comparison across logged angles requires Sensor trial as the second test.
    run(&a,3,0,500,0);run(&b,2,0,500,0);
    b.retries=0;b.setting=1;CHECK(!compare(&a,&b).comparable);
    b.mode=4;CHECK(compare(&a,&b).comparable);
    b.mode=1;CHECK(!compare(&a,&b).comparable&&!analyze(&b).eligible);
    puts("PASS - ideal, mixed, unstable direction/speed, holdout reversal, tiny bias, limits, comparisons, quality and overflow.");
}
