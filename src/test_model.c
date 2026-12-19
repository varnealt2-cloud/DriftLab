// Rotation model tests. Native build: zig cc -std=c11 -O2 src/test_model.c -lm
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL at line %d: %s\n",__LINE__,#x); exit(1); } } while(0)
#include "checks.h"

static Sweep r, out;
static Session a;
static unsigned long long seed = 88172645463325252ull;
static double uniform(void){ seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; return (seed >> 11) * (1.0 / 9007199254740992.0); }
static double gauss(void){ double u = uniform() + 1e-300, v = uniform(); return sqrt(-2 * log(u)) * cos(6.283185307179586 * v); }

// One stroke: slope, bow (fraction of chord), per-report vertical jitter in counts.
static void stroke(Sweep *w, int i, double slope, double bow, int hz, double jitter){
    w->n = w->err = 0;
    int n = cell(i) < 2 ? hz : hz / 2, x = 0, y = 0;
    for(int k = 1; k <= n; k++){
        double u = (double)k / n;
        int px = (int)lround(signFor(i) * 12000 * u);
        int py = (int)lround(slope * px + 12000 * 4 * bow * u * (1 - u) + jitter * gauss());
        push(w, px - x, py - y, (int)((long long)k * 1000000 / hz)); x = px; y = py;
    }
}
// Port of the Raw Accel driver loop (driver.cpp): rotate, add carry,
// truncate toward zero, keep the fractional carry. Rotation only.
static void rawAccel(const Sweep *in, Sweep *o, double deg, double carry[2]){
    double c = cos(deg * DEG), s = sin(deg * DEG);
    o->n = o->err = 0;
    for(int k = 0; k < in->n; k++){
        double x = in->p[k].dx, y = in->p[k].dy;
        if(!x && !y){ push(o, 0, 0, in->p[k].us); continue; }
        double rx = x * c - y * s + carry[0], ry = x * s + y * c + carry[1];
        long ox = (long)rx, oy = (long)ry;
        carry[0] = rx - ox; carry[1] = ry - oy;
        push(o, (int)ox, (int)oy, in->p[k].us);
    }
}
typedef struct { double angle, bowRight, bowLeft, angleLeft, spread, jitter; } Hand;
static Result session(Hand h, int hz, double raDeg){
    double carry[2] = {0, 0};
    for(int i = 0; i < N; i++){
        double ang = signFor(i) > 0 ? h.angle : h.angleLeft;
        ang += h.spread * gauss();
        stroke(&r, i, tan(ang * DEG), signFor(i) > 0 ? h.bowRight : h.bowLeft, hz, h.jitter);
        const Sweep *use = &r;
        if(raDeg != 0){ rawAccel(&r, &out, raDeg, carry); use = &out; }
        CHECK(!measure((Sweep *)use, i, a.t + i));
    }
    a.mode = 0;
    return analyze(&a);
}
int main(void){
    CHECK(selfcheck(&r));
    // 1. Math primitives against libm.
    double worst = 0;
    for(double x = -50; x <= 50; x += 0.0137) worst = fmax(worst, fabs(arctan(x) - atan(x)));
    for(double y = -3; y <= 3; y += .25) for(double x = -3; x <= 3; x += .25) worst = fmax(worst, fabs(arctan2(y, x) - atan2(y, x)));
    CHECK(worst < 1e-13);
    double wr = 0;
    for(double d = -45; d <= 45; d += .01){ double c, s; rotd(d, &c, &s); wr = fmax(wr, fmax(fabs(c - cos(d * DEG)), fabs(s - sin(d * DEG)))); }
    CHECK(wr < 1e-11);
    printf("arctan, arctan2, rotd vs libm: max error %.2e / %.2e\n", worst, wr);

    // 2. Fractional angles recovered exactly at every polling rate.
    int rates[] = {125, 250, 500, 1000, 2000, 4000, 8000};
    double err = 0;
    for(int j = 0; j < 7; j++) for(double ang = -9.95; ang <= 10; ang += 0.73){
        Hand h = {ang, 0, 0, ang, 0, 0};
        Result y = session(h, rates[j], 0);
        err = fmax(err, fabs(y.phi + ang));
        CHECK(y.share[0] > .999 || fabs(ang) < .05);
    }
    CHECK(err < .01);
    printf("Fractional tilt -9.95..+9.90 deg, 7 rates: max phi error %.4f deg\n", err);

    // 3. End-to-end: apply phi through an emulated Raw Accel driver, measure again.
    double res = 0;
    for(int j = 0; j < 7; j++) for(double ang = -7.3; ang <= 7.5; ang += 1.37){
        Hand h = {ang, 0, 0, ang, 0, 0};
        Result before = session(h, rates[j], 0);
        Result after = session(h, rates[j], before.phi);
        res = fmax(res, fabs(after.phi));
        CHECK(after.settled && !after.fixable && after.path < .15);
    }
    CHECK(res < .02);
    printf("Raw Accel emulation (rotate + carry + truncate): residual after one fix %.4f deg\n", res);

    // 4. Realistic hand: tilt 2.6, stroke spread 1.2 deg, bow, 3-count jitter.
    Hand real = {2.6, .006, .004, 2.6, 1.2, 3};
    Result y = session(real, 1000, 0);
    printf("Realistic hand: phi %+.2f [%+.2f, %+.2f], held-out gain %.0f%%, shares rot %.0f%% lr %.0f%% stroke %.0f%% curve %.0f%%, fixable %d\n",
           y.phi, y.phiCI.lo, y.phiCI.hi, 100 * y.gain, 100 * y.share[0], 100 * y.share[1], 100 * y.share[2], 100 * y.share[3], y.fixable);
    CHECK(y.fixable && fabs(y.phi + 2.6) < 1.2);
    CHECK(compare(&a,&a).comparable);
    double sum = y.share[0] + y.share[1] + y.share[2] + y.share[3];
    CHECK(fabs(sum - 1) < 1e-9 && y.share[0] >= 0 && y.share[1] >= 0 && y.share[2] >= 0 && y.share[3] >= 0);
    Result z = session(real, 1000, y.phi);
    printf("  after applying %+.2f: phi %+.2f [%+.2f, %+.2f], path %.2f%% -> %.2f%%, settled %d\n", y.phi, z.phi, z.phiCI.lo, z.phiCI.hi, y.path, z.path, z.settled);
    CHECK(z.path < y.path);

    // 5. Coverage: the 95% interval must contain the true correction ~95% of the time.
    int hit = 0, runs = 400;
    double bias = 0;
    for(int k = 0; k < runs; k++){
        Hand h = {1.8, 0, 0, 1.8, 1.0, 2};
        Result q = session(h, 500, 0);
        hit += q.phiCI.lo <= -1.8 && -1.8 <= q.phiCI.hi;
        bias += (q.phi + 1.8) / runs;
    }
    printf("Interval coverage over %d simulated sessions: %.1f%% (target 95%%), mean bias %+.3f deg\n", runs, 100.0 * hit / runs, bias);
    CHECK(hit > runs * .91 && hit < runs * .99 && fabs(bias) < .05);

    // 6. What rotation cannot fix is named, and not "fixed".
    Hand arc = {0, .04, .04, 0, 0, 0};
    y = session(arc, 1000, 0);
    printf("Pure arc: curve share %.0f%%, rotation %.1f%%, fixable %d\n", 100 * y.share[3], 100 * y.share[0], y.fixable);
    CHECK(!y.fixable && y.share[3] > .9 && y.share[0] < .01);
    Hand split = {3, 0, 0, -1, 0, 0};
    y = session(split, 1000, 0);
    printf("Right +3, left -1: phi %+.2f, mismatch share %.0f%%, gain right %+.0f%% left %+.0f%%, fixable %d\n",
           y.phi, 100 * y.share[1], 100 * y.gainRight, 100 * y.gainLeft, y.fixable);
    CHECK(!y.fixable && y.share[1] > .5 && y.gainLeft < 0);
    Hand none = {0, 0, 0, 0, .8, 2};
    y = session(none, 1000, 0);
    printf("No real tilt (spread only): phi %+.2f [%+.2f, %+.2f], fixable %d, settled %d\n", y.phi, y.phiCI.lo, y.phiCI.hi, y.fixable, y.settled);
    CHECK(!y.fixable);

    for(int k=-90;k<=90;k++){
        double c,s;rotd(k,&c,&s);
        CHECK(fabs(c-cos(k*DEG))<1e-13&&fabs(s-sin(k*DEG))<1e-13);
    }
    CHECK(!session(arc,125,0).settled);
    y=session((Hand){0,.04,-.04,0,0,0},125,0);
    CHECK(!y.fixable&&!y.settled&&fabs(y.phi)>1);
    y=session((Hand){24.9,0,0,24.9,0,0},125,0);
    CHECK(y.fixable && fabs(y.phi+24.9)<.01 && fabs(y.ms0-10000*meanMS(&a,0,N,0,0))<.2);
    CHECK(!session((Hand){.05,0,0,.05,0,0},125,0).fixable);
    CHECK(!session((Hand){5,0,0,2,0,0},125,0).fixable);
    CHECK(!session((Hand){0,0,0,0,4,0},125,0).settled);
    double blocks[]={1,2,3,4,5,6};Interval ci=interval(blocks);
    CHECK(fabs(ci.avg-3.5)<1e-12&&fabs(ci.hi-3.5-2.570582*sqrt(3.5/6))<1e-10);
    CHECK(nearest(-1e100)==-2147483646&&nearest(1e100)==2147483646);
    r.n=r.err=0;
    for(int k=0;k<11;k++)push(&r,50,2,k*8000);
    CHECK(measure(&r,0,a.t));
    push(&r,50,2,88000);CHECK(!measure(&r,0,a.t));
    for(int k=0;k<12;k++)r.p[k].us=(k/4)*20000;
    CHECK(!measure(&r,0,a.t)&&a.t[0].ms==40);
    r.p[11].us=39000;r.p[10].us=r.p[9].us=r.p[8].us=39000;
    CHECK(measure(&r,0,a.t));
    session((Hand){4,0,0,4,0,0},125,0);
    for(double q=.25;q<=4;q*=2){
        double angle=driverAngle(&a,N,q);
        CHECK(fabs(angle+atan(tan(4*DEG)/q)/DEG)<.01);
        CHECK(driverGainOK(&a,q,angle)&&!driverGainOK(&a,q,-angle));
    }
    session((Hand){4,.01,.02,4,0,0},125,0);
    double mapped=driverAngle(&a,N,1.25)*DEG;
    double optimum=0;
    for(int i=0;i<N;i++){
        Trial *t=a.t+i;double x=1.25*sin(mapped),y=cos(mapped);
        optimum+=t->xx*x*x+2*t->xy*x*y+t->yy*y*y;
    }
    for(int k=-4500;k<=4500;k++){
        double x=1.25*sin(k*.01*DEG),y=cos(k*.01*DEG),e=0;
        for(int i=0;i<N;i++){Trial *t=a.t+i;e+=t->xx*x*x+2*t->xy*x*y+t->yy*y*y;}
        CHECK(optimum<=e+1e-12);
    }
    puts("PASS - Y/X ratios 0.25 to 4 and independent 9001-angle comparison");
    puts("PASS - wide angles, flat-ended bow, tiny tilt, 125 Hz, grouped times, short strokes, block interval");
    puts("PASS - rotation model, Raw Accel emulation, decomposition, coverage");
    return 0;
}
