// DriftLab interface. One task per screen, one primary action, Enter for it,
// Esc to go back. Drawn on a 2x canvas and scaled down with HALFTONE, so lines
// and text are smooth at any window size.
// Direction: exact, calm, steady. World: a spirit level on a dark bench.
// Signature: the level vial with its bubble. One accent, the vial's green,
// carries the measured swipe and progress. Everything else stays graphite.
#pragma once

enum {W=1024,H=700,SS=2};
#define BG     RGB(20,20,21)
#define CARD   RGB(25,25,27)
#define RAISED RGB(35,35,37)
#define HOVER  RGB(46,46,49)
#define LINE   RGB(42,42,45)
#define FAINT  RGB(62,62,66)
#define TXT   RGB(237,237,237)
#define TXT2  RGB(161,161,166)
#define MUTED  RGB(151,151,156)
#define ACCENT RGB(197,232,108)
#define NOTICE_COLOR TXT
#define INK    RGB(20,20,21)

enum {F_META,F_BODY,F_LABEL,F_SUB,F_TITLE,F_HUGE,F_MARK,F_COUNT};
static const int fontPx[F_COUNT]={13,15,15,19,32,52,17};
static const int fontWt[F_COUNT]={400,400,600,400,400,400,600};
static HFONT fonts[F_COUNT];

enum {S_START,S_TEST,S_RESULT,S_TIPS,S_HISTORY,S_FIX,S_DETAILS};

// ---------- Motion: one curve, cubic-bezier(0.22, 1, 0.36, 1) ----------
static LARGE_INTEGER animAt;
static double animLen;
static int animOn,reducedMotion;
static double bezier(double t){
    double u=t;
    for(int i=0;i<10;i++){
        double a=1-u,x=3*a*a*u*.22+3*a*u*u*.36+u*u*u-t;
        double dx=3*a*a*.22+6*a*u*(.36-.22)+3*u*u*(1-.36);
        if(dx<1e-7)break;
        u-=x/dx;if(u<0)u=0;if(u>1)u=1;
    }
    double a=1-u;return 3*a*a*u+3*a*u*u+u*u*u;
}
static void animate(int ms){
    if(reducedMotion){animOn=0;return;}
    QueryPerformanceCounter(&animAt);animLen=ms/1000.0;animOn=1;
    SetTimer(win,2,16,NULL);
}
static double progress(void){
    if(!animOn)return 1;
    LARGE_INTEGER t;QueryPerformanceCounter(&t);
    double x=(double)(t.QuadPart-animAt.QuadPart)/freq.QuadPart/animLen;
    return x>=1?1:x<0?0:x;
}
static double eased(void){return bezier(progress());}

// ---------- Drawing ----------
static WCHAR wtext[600];
// Strings are Latin-1, so the degree sign (\xb0) and middle dot (\xb7) draw on any code page.
static int widen(const char *s){int n=0;while(s[n]&&n<599){wtext[n]=(unsigned char)s[n];n++;}wtext[n]=0;return n;}
static int textW(int f,const char *s){
    SIZE z={0,0};SelectObject(dc,fonts[f]);int n=widen(s);
    GetTextExtentPoint32W(dc,wtext,n,&z);return z.cx;
}
static void text(int x,int y,int f,COLORREF c,const char *s){
    SelectObject(dc,fonts[f]);SetTextColor(dc,c);int n=widen(s);TextOutW(dc,x,y,wtext,n);
}
// Shortens s with "..." to fit max pixels.
static const char *fit(int f,const char *s,int max){
    static char out[160];
    if(textW(f,s)<=max)return s;
    int n=0;while(s[n]&&n<150){out[n]=s[n];n++;}
    while(n>0){out[n]=out[n+1]=out[n+2]='.';out[n+3]=0;if(textW(f,out)<=max)return out;n--;}
    return "...";
}
static void fill(int x,int y,int w,int h,COLORREF c){
    RECT b={x,y,x+w,y+h};SetDCBrushColor(dc,c);FillRect(dc,&b,GetStockObject(DC_BRUSH));
}
static void rbox(int x,int y,int w,int h,int r,COLORREF c){
    SelectObject(dc,GetStockObject(NULL_PEN));SelectObject(dc,GetStockObject(DC_BRUSH));
    SetDCBrushColor(dc,c);RoundRect(dc,x,y,x+w+1,y+h+1,2*r,2*r);
}
static void card(int x,int y,int w,int h){rbox(x,y,w,h,16,LINE);rbox(x+1,y+1,w-2,h-2,15,CARD);}
static void dot(int x,int y,int r,COLORREF c){
    SelectObject(dc,GetStockObject(NULL_PEN));SelectObject(dc,GetStockObject(DC_BRUSH));
    SetDCBrushColor(dc,c);Ellipse(dc,x-r,y-r,x+r+1,y+r+1);
}
static HPEN curPen;
static void pen(int w,COLORREF c){
    LOGBRUSH lb={BS_SOLID,c,0};
    HPEN p=ExtCreatePen(PS_GEOMETRIC|PS_SOLID|PS_ENDCAP_ROUND|PS_JOIN_ROUND,(DWORD)w,&lb,0,NULL);
    if(!p)return;
    if(!SelectObject(dc,p)){DeleteObject(p);return;}if(curPen)DeleteObject(curPen);curPen=p;
}
static void line(int x,int y,int u,int v,int w,COLORREF c){pen(w,c);MoveToEx(dc,x,y,NULL);LineTo(dc,u,v);}
// Sub-pixel precision for measured paths: coordinates in 1/8 logical pixel.
static void fine(int on){
    XFORM x={on?SS/8.0f:(float)SS,0,0,on?SS/8.0f:(float)SS,0,0};SetWorldTransform(dc,&x);
}

typedef struct {int x,y,w,h,id;} Button;
static Button buttons[32];
static int nb,hover=-1;
// Primary is off-white with dark text; secondary is a raised surface with a hairline.
static int button(int x,int y,int id,const char *s,const char *key,int primary){
    int tw=textW(F_LABEL,s),kw=key?textW(F_META,key)+12:0,w=tw+40+(key?kw+10:0),hot=hover==id;
    if(nb<32)buttons[nb++]=(Button){x,y,w,44,id};
    if(primary)rbox(x,y,w,44,8,hot?RGB(255,255,255):TXT);
    else{rbox(x,y,w,44,8,LINE);rbox(x+1,y+1,w-2,42,7,hot?HOVER:RAISED);}
    text(x+20,y+12,F_LABEL,primary?INK:TXT,s);
    if(key){
        int kx=x+30+tw;
        rbox(kx,y+12,kw,20,4,primary?RGB(208,208,208):LINE);
        text(kx+6,y+13,F_META,primary?INK:TXT2,key);
    }
    return w;
}
static int link(int x,int y,int id,const char *s){
    int w=textW(F_BODY,s);
    if(nb<32)buttons[nb++]=(Button){x-4,y-6,w+8,32,id};
    text(x,y,F_BODY,hover==id?TXT:TXT2,s);
    fill(x,y+21,w,1,hover==id?TXT2:LINE);
    return w;
}
static void keycap(int x,int y,const char *k){
    int w=textW(F_META,k)+12;rbox(x,y,w,20,4,LINE);rbox(x+1,y+1,w-2,18,3,RAISED);text(x+6,y+1,F_META,TXT,k);
}

// The mark: a level vial with its bubble. The steps read Test, Fix, Check.
static void header(int step){
    fill(0,0,W,H,BG);
    rbox(48,34,24,10,5,LINE);dot(60,39,3,ACCENT);
    text(84,28,F_MARK,TXT,"DriftLab");
    if(!step)return;
    static const char *s[3]={"Test","Fix","Check"};
    int x=W-48;
    for(int i=2;i>=0;i--){
        int w=textW(F_BODY,s[i]);x-=w;
        text(x,29,F_BODY,i+1==step?TXT:i+1<step?TXT2:MUTED,s[i]);
        if(i+1==step)rbox(x,52,w,2,1,ACCENT);
        if(i){x-=24;dot(x+12,39,2,FAINT);x-=0;}
    }
}

// ---------- The level: your average swipe against a level line ----------
// True scale: 1% of the swipe length is 1% of the drawing width.
static double meanTrace(const Session *s,int j){
    double v=0;for(int i=0;i<N;i++)v+=s->t[i].trace[j]/N;return v;
}
static void level(int x0,int y0,int w,int h,const Session *s,double rotate,double reveal,int faint,COLORREF col){
    int cy=y0+h/2,lim=h/2-48;
    // Use a common scale for both traces and reserve the header area.
    double bound=0;
    for(int i=0;i<N;i++)for(int j=0;j<=M;j++)bound=larger(bound,mag(s->t[i].trace[j]));
    double span=bound+mag(result.phi)*DEG*100;
    if(span*w>100*lim){int small=(int)(100*lim/span);x0+=(w-small)/2;w=small;}
    pen(1,FAINT);
    for(int x=x0;x<x0+w;x+=12){MoveToEx(dc,x,cy,NULL);LineTo(dc,x+5,cy);}
    double c,sn;rotd(rotate,&c,&sn);
    fine(1);
    if(faint)pen(8,LINE);
    if(faint)for(int i=0;i<N;i++){
        for(int j=0;j<=M;j++){
            double xv=100.0*s->t[i].x*j/M,y=c*s->t[i].trace[j]+sn*xv;
            double py=y*w/100;if(py>lim)py=lim;if(py<-lim)py=-lim;
            int X=(int)((x0+w*(double)j/M)*8),Y=(int)((cy+py)*8);
            if(j)LineTo(dc,X,Y);else MoveToEx(dc,X,Y,NULL);
        }
    }
    int upto=(int)(reveal*M+.5);
    if(upto>0){
        pen(24,col);
        for(int j=0;j<=upto;j++){
            double xv=0;
            for(int i=0;i<N;i++)xv+=100.0*s->t[i].x*j/(N*M);
            double y=c*meanTrace(s,j)+sn*xv;
            double py=y*w/100;if(py>lim)py=lim;if(py<-lim)py=-lim;
            int X=(int)((x0+w*(double)j/M)*8),Y=(int)((cy+py)*8);
            if(j)LineTo(dc,X,Y);else MoveToEx(dc,X,Y,NULL);
        }
    }
    fine(0);
    dot(x0,cy,5,col);
}

// ---------- Raw Accel plan ----------
typedef struct {int k,canApply,blocked,ratioOK;double cur,base,target,yx;const RaProfile *p;const RaDevice *d;} FixPlan;
static int resultValid,appliedPending,fixManage;
static FixPlan plan(void){
    FixPlan f={0};
    if(!raLinked||!raInfo.ok)return f;
    f.k=raProfileIndex();f.p=&raInfo.profile[f.k];f.d=raDeviceEntry();
    f.cur=f.p->rotation.value;f.yx=f.p->yx.found?f.p->yx.value:1;
    // The correction was measured through the rotation active during the
    // test, so it is added to that value, never to a later one.
    if(!fixBaseSet&&!fixManage&&raTrusted){fixBase=f.cur;fixBaseSet=1;}
    f.base=fixBase;
    if(f.yx>0){
        f.target=raTarget(f.base,&current,f.yx);
        f.ratioOK=driverGainOK(&current,f.yx,driverAngle(&current,N/2,f.yx))&&
            driverGainOK(&current,f.yx,f.target-f.base);
    }
    int ambiguous=0;
    for(int i=0;i<raInfo.devices;i++)if(sameNoCase(raDevId,raInfo.device[i].id)&&!same(raDevId,raInfo.device[i].id))ambiguous=1;
    f.blocked=!f.ratioOK||ambiguous||!raDevId[0]||!raUnchanged()||raBusy||!raRemembered||
        (f.d?f.d->disabled:raInfo.defaults.disabled)||(f.p->lr.found&&f.p->lr.value!=1)||(f.p->ud.found&&f.p->ud.value!=1)||!(f.yx>0);
    f.canApply=raTrusted&&!consumed&&!fromHistory&&resultValid&&result.fixable&&!f.blocked&&mag(f.target)<=45&&mag(f.target-f.cur)>=.005;
    return f;
}
static const char *planWarning(const FixPlan *f){
    if(!f->p)return "";
    if(!raDevId[0])return "Cannot identify this mouse for Raw Accel. Reconnect and test again";
    if(raBusy)return "Writer status unknown. Close it and reopen DriftLab";
    if(!raRemembered)return "Move DriftLab to a writable local folder and link again";
    if(consumed)return "Test again before applying a new turn";
    if(!raUnchanged())return "The settings changed. Check Raw Accel and run a new test";
    if(f->d?f->d->disabled:raInfo.defaults.disabled)return "Raw Accel is turned off for this mouse. Turn it on in Raw Accel first";
    if((f->p->lr.found&&f->p->lr.value!=1)||(f->p->ud.found&&f->p->ud.value!=1))return "Set the L/R and U/D ratios to 1 in Raw Accel first";
    if(f->yx<=0||mag(f->target)>45)return "Check the vertical ratio and rotation range in Raw Accel";
    if(!f->ratioOK)return "The turn at this vertical ratio did not help both ways. Test again";
    if(f->blocked)return "Device ID case does not match. Check Raw Accel and retest";
    if(f->p->snap.found&&f->p->snap.value!=0)return "Raw Accel's angle snapping is on. Apply turns it off";
    if(f->p->combined==0)return "Raw Accel is in by-component mode, so the angle can shift with speed";
    return "";
}

// Success messages in green, problems in high-contrast text.
static int has(const char *s,const char *w){
    for(;*s;s++){int i=0;while(w[i]&&s[i]==w[i])i++;if(!w[i])return 1;}
    return 0;
}
static COLORREF msgColor(const char *m){
    return has(m,"not")||has(m,"refused")||has(m,"No ")||has(m,"but")?NOTICE_COLOR:ACCENT;
}
static const char *startupWords(int st){
    return st==RA_START_UNKNOWN?"has an unverified sign-in entry":st==RA_START_OK?"loads at every sign-in":st==RA_START_OFF?"does not load at sign-in":
        st==RA_START_MOVED?"needs Repair to load at sign-in":"is off in Task Manager's startup apps";
}

// ---------- Plain words for runs ----------
static const char *runName(int m){return m==0?"Test":m==5?"Check":names[m];}
// 20261219-101503-123 -> 19 Dec 2026, 10:15
static const char *when(const char *s){
    static const char *mon[12]={"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
    int m=(s[4]-'0')*10+(s[5]-'0');if(m<1||m>12)return s;
    return fmt("%d %s %d, %2:%2",(s[6]-'0')*10+(s[7]-'0'),mon[m-1],(s[0]-'0')*1000+(s[1]-'0')*100+(s[2]-'0')*10+(s[3]-'0'),(s[9]-'0')*10+(s[10]-'0'),(s[11]-'0')*10+(s[12]-'0'));
}

// ---------- Result copy ----------
typedef struct {const char *title,*sub,*primary;int id;} Copy;
static int largest(const Result *r){int k=1;for(int i=2;i<4;i++)if(r->share[i]>r->share[k])k=i;return k;}
static Copy resultCopy(void){
    Result r=result;Copy c;
    int check=reference&&current.mode==5;
    const char *side=r.phi<0?"down to the right":"up to the right";
    if(fromHistory&&r.fixable)return (Copy){"Your swipe showed a tilt","Saved runs are for comparison. Test again before applying a turn","Test again",1};
    if(r.fixable){
        c.title=fmt("Your swipe tilts %f\xb0 %s",mag(r.phi),side);
        c.sub=check?"A steady tilt remains. Review the turn and check again":
            "A fixed turn may reduce the steady tilt. Check it with another run";
        c.primary="Fix it";c.id=21;return c;
    }
    if(r.settled){
        c.title="Your swipe is level";
        if(!fromHistory&&check&&raTrusted&&exists(raBackup)&&raStartupState()!=RA_START_OK){
            c.sub="It will not load after a restart yet. Repair sets that up";
            c.primary="Repair";c.id=30;return c;
        }
        c.sub=!fromHistory&&check&&raLinked&&exists(raBackup)&&raStartupState()==RA_START_OK?"The fix stays on, also after a restart":
            "Little drift showed up in this run. No turn suggested";
        c.primary="Done";c.id=31;return c;
    }
    c.primary="Test again";c.id=1;
    if(current.mode==1){c.title="Guided run";c.sub="Use a natural test to check for a steady tilt";c.id=31;c.primary="Done";return c;}
    if(!r.quality){c.title="Let's redo that";c.sub="Some swipes had long pauses or many retries. Close other apps and try again";return c;}
    if(!r.speedOK){c.title="Let's redo that";c.sub="Make the fast swipes clearly faster than the slow ones";return c;}
    int k=largest(&r);
    if(r.share[0]>.5){c.title="No reliable turn yet";c.sub="The tilt did not pass all the checks. Try a fresh test";return c;}
    if(k==3){c.title="Your swipe curves";c.sub="A turn cannot straighten a curve. Try moving from the elbow and test again";}
    else if(k==1){c.title="Left and right swipes drift differently";c.sub="One turn may not help both ways. Try starting from the same arm position";}
    else {c.title="Your swipes vary";c.sub="No steady tilt to fix. Try a few practice swipes at each pace";}
    return c;
}

// ---------- Screens ----------
static void startScreen(void){
    header(0);
    int check=reference&&mode==5;
    text(48,96,F_TITLE,TXT,check?"Check the fix":"Find out if your sideways swipe drifts");
    text(48,148,F_SUB,TXT2,check?"Swipe the same way as last time. DriftLab compares the two runs":
        "24 swipes between two marks. Allow about three minutes");
    const EggConfig *c=&mouse.cfg;
    card(48,212,452,184);
    text(72,232,F_META,MUTED,"Your mouse");
    text(72,256,F_SUB,TXT,fit(F_SUB,mouse.raw?mouse.name:"Move your mouse over this window",404));
    const char *facts="";
    if(c->ok)facts=c->angle!=EGG_ANGLE_NONE?fmt("%d Hz  \xb7  %d DPI  \xb7  sensor angle %d\xb0",c->hz,c->cpiX[0],c->angle):fmt("%d Hz  \xb7  %d DPI",c->hz,c->cpiX[0]);
    else if(mouse.raw)facts=snapPolling(measuredHz)?fmt("%d Hz, measured",snapPolling(measuredHz)):"Move it quickly to measure its polling rate";
    text(72,292,F_BODY,TXT2,fit(F_BODY,facts,404));
    if(c->ok)text(72,372,F_META,MUTED,"DPI shows stage 1. The active stage is unknown");
    else if(mouse.vid>=0&&mouse.pid>=0)text(72,372,F_META,MUTED,fmt("USB %s:%s  \xb7  rate estimated from motion",hex4(mouse.vid),hex4(mouse.pid)));
    const char *warn=c->ok&&c->angleSnap?"Turn off mouse angle snapping, then press R":
        c->ok&&c->ripple==1?"Ripple control is on. Check the mouse software":0;
    text(72,324,F_META,warn?NOTICE_COLOR:MUTED,fit(F_META,warn?warn:mouse.status?mouse.status:"",404));
    text(72,348,F_META,MUTED,fit(F_META,raLinked?(exists(raBackup)?fmt("Raw Accel found  \xb7  your fix %s",startupWords(raStartupState())):"Raw Accel found"):"",404));
    card(524,212,452,184);
    text(548,232,F_META,MUTED,"Before you start");
    static const char *steps[3]={"Close games and mouse software","Mark two spots a hand apart on your pad","Keep your other hand on Space"};
    for(int i=0;i<3;i++){dot(556,268+i*40,3,TXT2);text(572,258+i*40,F_BODY,TXT,steps[i]);}
    int x=48;
    x+=button(x,436,1,check?"Start check":"Start","Enter",1)+12;
    x+=button(x,436,2,"History","H",0)+20;
    if(check){int ww=link(x,448,26,"Start over");keycap(x+ww+8,448,"O");}
    int st=raStartupState();
    if(st==RA_START_OFF&&(!raLinked||!exists(raBackup)))st=RA_START_OK;
    if(note[0])text(48,504,F_BODY,NOTICE_COLOR,note);
    else if(raLinkIssue||st==RA_START_UNKNOWN)text(48,504,F_BODY,NOTICE_COLOR,"Cannot verify sign-in. Open Raw Accel settings and choose your local file");
    else if(st==RA_START_OFF)text(48,504,F_BODY,TXT2,"Sign-in is off. Use Raw Accel settings to set it up if needed");
    else if(st==RA_START_MOVED)text(48,504,F_BODY,NOTICE_COLOR,"Raw Accel moved, so your fix will not load at restart. Open Raw Accel settings and press Repair");
    else if(st==RA_START_DISABLED)text(48,504,F_BODY,NOTICE_COLOR,"Your fix is turned off in Task Manager's startup apps. Open Raw Accel settings and press Repair");
    if(mode!=0&&mode!=5)text(48,536,F_META,MUTED,fmt("Test type: %s. Press M to change",names[mode]));
    text(48,612,F_META,MUTED,"Hardware checks are still needed. Press R to read the mouse again or M to change test type");
    text(48,652,F_META,MUTED,folderOK?"Runs save in DriftLab-data next to the app":"Path too long. Move DriftLab to a shorter path to save runs");
    {int w=textW(F_BODY,"Raw Accel settings");link(976-w,648,27,"Raw Accel settings");keycap(940-w,648,"A");}
    if(raLinked)text(48,580,F_META,MUTED,"Sign-in is an estimate from the entry. Windows can delay or block it. Check after restarting");
}

static void testScreen(void){
    header(reference&&mode==5?3:1);
    int right=signFor(done)>0,slow=cell(done)<2;
    rbox(48,92,928,4,2,LINE);
    int pw=928*done/N;if(pw)rbox(48,92,pw<4?4:pw,4,2,ACCENT);
    text(48,108,F_META,MUTED,fmt("Swipe %d of 24",done+1));
    text(48,156,F_HUGE,TXT,right?"Swipe right":"Swipe left");
    text(48,230,F_SUB,TXT2,slow?"Slowly, about one second":"Fast, a quick flick");
    int a=right?144:880,b=right?880:144,y=364,k=right?1:-1;
    COLORREF tc=active?ACCENT:FAINT;
    line(144,y,880,y,2,tc);
    line(a,y-14,a,y+14,2,active?ACCENT:TXT2);
    line(b,y,b-16*k,y-10,2,tc);line(b,y,b-16*k,y+10,2,tc);
    if(!active){
        if(animOn){double p=eased();dot(a+(int)((b-a)*p),y,6,TXT2);}
        dot(a,y,7,ACCENT);
    }
    int x=48;
    if(active)text(x,440,F_SUB,TXT,"Stop, then release the key");
    else{
        text(x,440,F_SUB,TXT,"Hold");x+=textW(F_SUB,"Hold")+8;
        keycap(x,442,"Space");x+=textW(F_META,"Space")+20;
        text(x,440,F_SUB,TXT,"or");x+=textW(F_SUB,"or")+8;
        keycap(x,442,"Enter");x+=textW(F_META,"Enter")+20;
        text(x,440,F_SUB,TXT,"swipe once, let go");
    }
    if(note[0])text(48,488,F_BODY,NOTICE_COLOR,note);
    if(!active){
        int bx=48;
        if(done)bx+=button(bx,604,4,"Undo last","Backspace",0)+12;
        button(bx,604,3,"Cancel","Esc",0);
    }
}

static void resultScreen(void){
    int check=reference&&current.mode==5;
    header(check?3:1);
    Copy c=resultCopy();
    text(48,88,F_TITLE,TXT,c.title);
    text(48,136,F_SUB,TXT2,fit(F_SUB,c.sub,928));
    card(48,188,928,276);
    level(96,188,832,276,&current,0,eased(),1,ACCENT);
    text(72,208,F_META,MUTED,"Average swipe and individual paths");
    if(note[0])text(48,484,F_BODY,NOTICE_COLOR,note);
    else if(result.fixable)text(48,484,F_BODY,TXT2,fmt("On the last 12 swipes, the trial turn cut squared height error by %d%%",pct(result.gain)));
    if(check)text(48,620,F_META,MUTED,raMsg[0]?raMsg:"Sign-in entry status only. Repeat the check after restarting to verify the effect");
    int x=48;
    x+=button(x,540,c.id,c.primary,"Enter",1)+12;
    button(x,540,6,"Details","D",0);
}

static void fixScreen(void){
    FixPlan f=plan();
    header(fixManage?0:2);
    int x=48;
    if(!raTrusted||!raInfo.ok){
        text(48,88,F_TITLE,TXT,raLinked?"Confirm your Raw Accel folder":"Set up Raw Accel once");
        text(48,136,F_SUB,TXT2,"Choose settings.json only from your own trusted Raw Accel installation");
        card(48,188,928,192);
        static const char *rows[3]={"Download Raw Accel from its GitHub page","Run installer.exe, then restart your PC","Open rawaccel.exe once, then close it"};
        for(int i=0;i<3;i++){
            if(i)fill(72,188+i*64,880,1,LINE);
            dot(84,220+i*64,4,TXT2);text(104,210+i*64,F_BODY,TXT,rows[i]);
        }
        int download=952-textW(F_BODY,"Open download page");
        link(download,210,32,"Open download page");keycap(download-36,210,"D");
        text(48,396,F_META,MUTED,"Keep games closed. No app can guarantee an anti-cheat decision");
        x+=button(x,444,22,"Find Raw Accel","Enter",1)+12;
        button(x,444,9,"Back","Esc",0);
        text(48,512,F_BODY,NOTICE_COLOR,raMsg);
        return;
    }
    if(fixManage){
        text(48,88,F_TITLE,TXT,"Raw Accel");
        int st=raStartupState();
        text(48,136,F_SUB,TXT2,fit(F_SUB,fmt("Profile %s  \xb7  turn %f\xb0  \xb7  %s",fit(F_SUB,f.p->name[0]?f.p->name:"default",310),f.cur,startupWords(st)),928));
        SelectObject(dc,fonts[F_META]);SetTextColor(dc,MUTED);
        RECT pathBox={48,176,976,204};
        DrawTextW(dc,raPath,-1,&pathBox,DT_PATH_ELLIPSIS|DT_NOPREFIX|DT_SINGLELINE);
        if(exists(raBackup))x+=button(x,228,24,"Undo DriftLab's change","U",0)+12;
        x+=button(x,228,25,st==RA_START_OK?"Stop loading at sign-in":st==RA_START_OFF?"Load at sign-in":"Repair","S",st!=RA_START_OK)+12;
        button(x,228,9,"Back",st==RA_START_OK?"Enter":"Esc",st==RA_START_OK);
        int after=button(48,364,34,"Load settings now","L",0);
        button(60+after,364,22,"Find Raw Accel","F",0);
        text(48,432,F_META,MUTED,"Sign-in status describes the entry only. If the driver was not ready, load settings now and test again");
        text(48,464,F_META,MUTED,"Undo restores the original file with snapping off in all profiles and removes the sign-in entry");
        text(48,300,F_BODY,msgColor(raMsg),raMsg);
        if(st==RA_START_DISABLED||st==RA_START_MOVED)text(48,508,F_META,MUTED,"Press Enter to repair the sign-in entry");
        if(st==RA_START_UNKNOWN)text(48,508,F_META,MUTED,"Startup status is unknown. Check it in Windows before continuing");
        return;
    }
    double turn=f.target-f.base;
    double p=eased();
    card(48,188,928,276);
    if(appliedPending){
        text(48,88,F_TITLE,TXT,"Applied. Now check it");
        text(48,136,F_SUB,TXT2,"Repeat the 24 swipes to see how much the turn helped");
        level(96,188,832,276,&current,0,1,0,FAINT);
        level(96,188,832,276,&current,result.phi,1,0,ACCENT);
        text(72,208,F_META,MUTED,fit(F_META,fmt("Raw Accel profile %s  \xb7  turn now %f\xb0",fit(F_META,f.p->name[0]?f.p->name:"default",310),f.cur),800));
        x+=button(x,540,33,"Check","Enter",1)+12;
        button(x,540,24,"Undo","U",0);
    }else if(f.canApply){
        text(48,88,F_TITLE,TXT,fmt("Level it with a %f\xb0 turn",mag(turn)));
        text(48,136,F_SUB,TXT2,"Apply changes this shared profile and adds a sign-in entry. Check the result afterward");
        level(96,188,832,276,&current,0,1,0,FAINT);
        level(96,188,832,276,&current,result.phi*p,1,0,ACCENT);
        text(72,208,F_META,MUTED,fit(F_META,fmt("Raw Accel profile %s  \xb7  %f\xb0 now  \xb7  %f\xb0 after",fit(F_META,f.p->name[0]?f.p->name:"default",310),f.cur,f.target),800));
        const char *w=planWarning(&f);
        if(w[0])text(48,484,F_BODY,NOTICE_COLOR,w);
        if(!raHad)text(48,510,F_META,TXT2,"First link assumes this profile was active during the test. If unsure, go back and test again");
        x+=button(x,540,23,"Apply","Enter",1)+12;
        button(x,540,9,"Back","Esc",0);
    }else{
        const char *why=!resultValid?"Run a test first":
            !result.fixable?"This result has no steady tilt to turn away":
            mag(f.target-f.cur)<.005?"Already applied. Check it with a new run":planWarning(&f);
        text(48,88,F_TITLE,TXT,"Nothing to apply");
        text(48,136,F_SUB,TXT2,why);
        level(96,188,832,276,&current,0,1,1,resultValid?ACCENT:FAINT);
        if(resultValid&&mag(f.target-f.cur)<.005&&result.fixable)x+=button(x,540,33,"Check","Enter",1)+12;
        button(x,540,9,"Back",x==48?"Enter":"Esc",x==48);
    }
    if(raMsg[0])text(48,612,F_BODY,msgColor(raMsg),raMsg);
    else if(f.canApply&&f.p->combined==0)text(48,612,F_BODY,TXT2,"Separate axis acceleration can change the angle with speed. Treat this as an estimate");
    text(48,650,F_META,MUTED,"Check after restarting. File settings can differ from the driver, and Windows can delay sign-in programs");
}

// ---------- Details, tips and history (off the main path) ----------
static void statBlock(int x,int y,const char *label,const char *value,const char *caption){
    text(x,y,F_META,MUTED,label);text(x,y+20,F_TITLE,TXT,value);text(x,y+64,F_META,MUTED,caption);
}
static void details(void){
    Result r=result;
    header(0);
    text(48,88,F_TITLE,TXT,"Details");
    text(48,136,F_BODY,TXT2,fit(F_BODY,fmt("%s  \xb7  24 swipes  \xb7  %s",runName(current.mode),saved&&current.stamp[0]?fmt("saved %s",when(current.stamp)):"not saved"),928));
    statBlock(48,180,"Correction",fmt("%+\xb0",r.phi),fmt("95%% range %+ to %+",r.phiCI.lo,r.phiCI.hi));
    statBlock(288,180,"Path error",fmt("%f%%",r.path),"Average height off the line");
    statBlock(528,180,"Curve",fmt("%f%%",r.bend),"Off its own straight line");
    statBlock(768,180,"Fresh swipes",r.gain< -9.99?"Worse":fmt("%d%%",pct(r.gain)),"Squared error reduction");
    card(48,284,928,196);
    level(96,284,832,196,&current,0,1,1,ACCENT);
    text(48,500,F_BODY,TXT,fmt("Swipe pattern   tilt %d%%  \xb7  left vs right %d%%  \xb7  swipe to swipe %d%%  \xb7  curve %d%%",pct(r.share[0]),pct(r.share[1]),pct(r.share[2]),pct(r.share[3])));
    text(48,528,F_BODY,TXT2,fmt("Tilt by swipe   right %+\xb0  \xb7  left %+\xb0  \xb7  slow %+\xb0  \xb7  fast %+\xb0",r.right,r.left,r.slow,r.fast));
    if(reference)text(48,556,F_BODY,TXT2,!diff.comparable?"Runs differ in setup, pace or quality. Compare cautiously":fmt("Against the earlier run   path %f%% to %f%%  \xb7  change %+ points",old.path,r.path,-diff.gain.avg));
    int x=48;
    x+=button(x,604,9,"Back","Enter",1)+12;
    x+=button(x,604,5,"Tips","T",0)+12;
    button(x,604,2,"History","H",0);
}
static void tipsScreen(void){
    Result r=result;
    header(0);
    text(48,88,F_TITLE,TXT,"Tips");
    int y=148;
    const char *a=r.share[3]>.3?"Your swipe curves. Slide the forearm from the elbow and keep the wrist quiet":
        r.share[1]>.3?"Left and right swipes differ. Swipe both ways from the same arm position":
        r.share[2]>.3?"Swipes vary a lot. Short daily tracking drills at head height help":
        "Keep your current grip and setup. Check again on another day";
    text(48,y,F_SUB,TXT,fit(F_SUB,a,928));y+=48;
    text(48,y,F_BODY,TXT2,"A turn can reduce steady tilt. It cannot correct curves or explain why your swipes vary");y+=40;
    if(mouse.cfg.ok&&mouse.cfg.angle!=EGG_ANGLE_NONE){
        text(48,y,F_BODY,TXT2,fit(F_BODY,fmt("Your mouse also has Sensor Angle Tuning, now %d\xb0. It turns in whole degrees and its direction must be tested",mouse.cfg.angle),928));y+=28;
        text(48,y,F_BODY,TXT2,"Raw Accel turns in hundredths of a degree, so DriftLab uses it for the fix");y+=40;
    }
    text(48,y,F_BODY,TXT2,"Advanced test types: press M on the start screen. Straight guide, forearm glide, grip angle and sensor trial");
    button(48,604,9,"Back","Enter",1);
}
static void historyScreen(void){
    header(0);
    text(48,88,F_TITLE,TXT,"History");
    text(48,136,F_BODY,TXT2,"Newest first. Up and Down to select, Enter to open");
    static Session z;
    text(64,184,F_META,MUTED,"When");text(300,184,F_META,MUTED,"Type");text(500,184,F_META,MUTED,"Correction");text(680,184,F_META,MUTED,"Path error");text(840,184,F_META,MUTED,"Curve");
    for(int j=0;j<7;j++){
        int i=selected/7*7+j;if(i>=history)break;
        int y=208+52*j;
        rbox(48,y,928,44,8,i==selected?RAISED:BG);
        if(nb<32)buttons[nb++]=(Button){48,y,928,44,100+i};
        text(64,y+12,F_BODY,TXT,when(stamps[i]));
        if(readSession(i,&z)){
            Result r=analyze(&z);
            text(300,y+12,F_BODY,TXT2,runName(z.mode));
            text(500,y+12,F_BODY,TXT,fmt("%+\xb0",r.phi));
            text(680,y+12,F_BODY,TXT2,fmt("%f%%",r.path));
            text(840,y+12,F_BODY,TXT2,fmt("%f%%",r.bend));
        }else text(300,y+12,F_BODY,NOTICE_COLOR,"Unreadable run");
    }
    if(!history)text(48,220,F_SUB,TXT2,"No runs yet");
    if(note[0])text(48,580,F_BODY,NOTICE_COLOR,note);
    int x=48;
    if(history){
        x+=button(x,604,15,"Open","Enter",1)+12;
        x+=button(x,604,16,"Check against it","C",0)+12;
    }
    button(x,604,3,"Back",history?"Esc":"Enter",!history);
}

// Keep the drawing and hit tests in the same undistorted viewport.
static RECT viewport(RECT r){
    int w=r.right,h=r.bottom;
    if(w*H>h*W)w=h*W/H;else h=w*H/W;
    int x=(r.right-w)/2,y=(r.bottom-h)/2;
    return (RECT){x,y,x+w,y+h};
}
static void paint(HWND w){
    PAINTSTRUCT ps;HDC dest=BeginPaint(w,&ps);
    RECT rc;GetClientRect(w,&rc);nb=0;
    XFORM x={(float)SS,0,0,(float)SS,0,0};SetWorldTransform(dc,&x);
    switch(screen){
    case S_START:startScreen();break;
    case S_TEST:testScreen();break;
    case S_RESULT:resultScreen();break;
    case S_TIPS:tipsScreen();break;
    case S_HISTORY:historyScreen();break;
    case S_FIX:fixScreen();break;
    default:details();
    }
    SelectObject(dc,GetStockObject(NULL_PEN));
    if(curPen){DeleteObject(curPen);curPen=NULL;}
    ModifyWorldTransform(dc,NULL,MWT_IDENTITY);
    RECT v=viewport(rc);
    if(v.right!=rc.right||v.bottom!=rc.bottom){
        SetDCBrushColor(dest,BG);FillRect(dest,&rc,GetStockObject(DC_BRUSH));
    }
    SetStretchBltMode(dest,HALFTONE);SetBrushOrgEx(dest,0,0,NULL);
    StretchBlt(dest,v.left,v.top,v.right-v.left,v.bottom-v.top,dc,0,0,W*SS,H*SS,SRCCOPY);
    EndPaint(w,&ps);
}
