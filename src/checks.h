#pragma once
#include "analysis.h"
// Deterministic quantized paths. Positive bow is down in physical screen coordinates.
static void synthetic(Sweep *r,int i,double slope,double bow,int hz){
    r->n=r->err=0;
    int n=cell(i)<2?hz:hz/2, x=0,y=0;
    for(int k=1;k<=n;k++){
        double u=(double)k/n;
        int a=nearest(signFor(i)*12000*u);
        int b=nearest(slope*a+12000*4*bow*u*(1-u));
        push(r,a-x,b-y,(int)((int64_t)k*1000000/hz));x=a;y=b;
    }
}
static int selfcheck(Sweep *r){
    static Session z;
    for(int i=0;i<N;i++){
        synthetic(r,i,.05240777928,0,8000);
        if(measure(r,i,z.t+i)||mag(z.t[i].tilt-3)>.01)return 0;
    }
    Result a=analyze(&z);
    if(a.delta!=-3||!a.eligible||a.held>.01)return 0;
    for(int i=0;i<N;i++){
        synthetic(r,i,0,.04,125);
        if(measure(r,i,z.t+i)||mag(z.t[i].bend-2.921)>.02)return 0;
    }
    a=analyze(&z);
    r->n=r->err=0;
    return !a.eligible && mag(a.angle.avg)<.001;
}
