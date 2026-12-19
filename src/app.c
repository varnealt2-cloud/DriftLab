// Native Windows x64 GUI. No driver, hooks, background listener or runtime install.
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0a00
#define WINVER 0x0a00
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdarg.h>
#include <shellapi.h>
#include "checks.h"

unsigned _tls_index;
void *memcpy(void *d,const void *s,size_t n){
    volatile unsigned char *a=d;const unsigned char *b=s;
    while(n--)*a++=*b++;return d;
}
void *memset(void *d,int c,size_t n){
    volatile unsigned char *a=d;while(n--)*a++=(unsigned char)c;return d;
}
#include "detect.h"
#include "rawaccel.h"
static char *num(char *p,int v,int digits){
    if(v<0)*p++='-';
    unsigned x=v<0?0u-(unsigned)v:(unsigned)v;
    char b[16];int i=0;do{b[i++]='0'+x%10;x/=10;}while(x||i<digits);
    while(i)*p++=b[--i];return p;
}
// Only fixed, internal format strings. All outputs <= 512 bytes.
static char *fmt(const char *f,...){
    static char ring[16][512];static unsigned index;
    char *s=ring[(index++)&15],*p=s;
    va_list ap;va_start(ap,f);
    while(*f && p<s+480){
        if(*f!='%'){*p++=*f++;continue;}
        f++;
        if(*f=='s'){
            const char *q=va_arg(ap,const char *);
            while(*q&&p<s+500)*p++=*q++;
        }else if(*f=='f'||*f=='+'){
            int v=nearest(va_arg(ap,double)*100);
            if(v<0){*p++='-';v=-v;}else if(*f=='+')*p++='+';
            p=num(p,v/100,1);*p++='.';p=num(p,v%100,2);
        }else if(*f=='%')*p++='%';
        else p=num(p,va_arg(ap,int),*f=='2'?2:*f=='3'?3:1);
        f++;
    }
    va_end(ap);*p=0;return s;
}
#define UNKNOWN 999
static const char *names[]={"Natural","Straight guide","Forearm glide","Grip angle","Sensor trial","Recheck"};
static HWND win;
static int captureKey,screen,active,done,reference,saved,history,selected;
static int mode,setting=UNKNOWN,cpi,hz;
static const char *note="";
static HANDLE device;
static Session current,base;
static Result result,old;
static Comparison diff;
static Sweep runs[N];
static LARGE_INTEGER freq,started;
static WCHAR folder[MAX_PATH],path[MAX_PATH],tmp[MAX_PATH];
static int folderOK;
static char stamps[512][24];
static HDC dc;
static HBITMAP bitmap;
static int mouseX,mouseY,pressed=-1;
// Auto-detection. Manual flags stop the device from overwriting typed values.
static Detected mouse,tested;
static HANDLE liveDevice;
static int liveCount,detectPending,cpiManual,hzManual,angleManual,measuredHz,rateAt;
static int rates[20];
static LARGE_INTEGER tick;
static void autofill(void);static void rescan(void);
static int fromHistory,consumed;
static double raAtTest,fixBase;static int raHad,fixBaseSet;static char raProfAtTest[RA_NAME];
static const char *angleText(int a){return a==UNKNOWN?"unknown":fmt("%d deg",a);}
static int pct(double v){return nearest(100*v);}
static const char *hex4(int v){
    static char ring[4][5];static unsigned k;char *s=ring[(k++)&3];
    for(int i=3;i>=0;i--){s[i]="0123456789ABCDEF"[v&15];v>>=4;}s[4]=0;return s;
}
static void refresh(void){InvalidateRect(win,NULL,FALSE);}
static LARGE_INTEGER shownAt;
static void show(int page);

// Immutable pairs: create the CSV before publishing the history file.
static int filepath(const char *id,const char *suffix){
    if(!folderOK)return 0;
    lstrcpyW(path,folder);
    int n=lstrlenW(path);
    while(*id)path[n++]=(unsigned char)*id++;
    while(*suffix)path[n++]=(unsigned char)*suffix++;
    path[n]=0;return 1;
}
static void initFolder(void){
    DWORD k=GetModuleFileNameW(NULL,folder,MAX_PATH);
    if(!k||k>=MAX_PATH)return;
    while(k && folder[k-1]!=L'\\')k--;
    if(!k||k>MAX_PATH-65)return;
    folder[k]=0;lstrcatW(folder,L"DriftLab-data\\");folderOK=1;
}
static HANDLE createNew(const char *id,const char *ext){
    filepath(id,ext);
    return CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
}
static char buf[65536];
static int used,failed;
static HANDLE fileOut;
static void put(const void *b,DWORD n){
    DWORD w=0;if(!WriteFile(fileOut,b,n,&w,NULL)||w!=n)failed=1;
}
static void flush(void){if(used)put(buf,used);used=0;}
static void lineOut(const char *s){
    if(used>64000)flush();
    while(*s)buf[used++]=*s++;
    buf[used++]='\r';buf[used++]='\n';
}
static int finish(void){
    flush();if(!FlushFileBuffers(fileOut))failed=1;
    if(!CloseHandle(fileOut))failed=1;
    if(failed)DeleteFileW(path);
    return !failed;
}
static unsigned checksum(const Session *s){
    unsigned v=2166136261u;
    for(size_t i=0;i<sizeof *s;i++)v=(v^((const unsigned char *)s)[i])*16777619u;
    return v;
}
static int save(void){
    if(!folderOK)return 0;
    lstrcpyW(tmp,folder);tmp[lstrlenW(tmp)-1]=0;
    if(!CreateDirectoryW(tmp,NULL)&&GetLastError()!=ERROR_ALREADY_EXISTS)return 0;
    SYSTEMTIME st;GetLocalTime(&st);
    const char *key=fmt("%d%2%2-%2%2%2-%3",st.wYear,st.wMonth,st.wDay,st.wHour,st.wMinute,st.wSecond,st.wMilliseconds);
    lstrcpynA(current.stamp,key,24);
    failed=used=0;
    fileOut=createNew(current.stamp,".csv");
    if(fileOut==INVALID_HANDLE_VALUE)return 0;
    lineOut("trial,direction,pace,delivery_us,dx,dy");
    for(int i=0;i<N;i++){
        Sweep *r=&runs[i];
        for(int j=0;j<r->n;j++){
            Sample a=r->p[j];
            lineOut(fmt("%d,%s,%s,%d,%d,%d",i+1,signFor(i)>0?"right":"left",cell(i)<2?"slow":"fast",a.us,a.dx,a.dy));
        }
    }
    if(!finish())return 0;
    fileOut=createNew(current.stamp,".txt");
    if(fileOut==INVALID_HANDLE_VALUE)return 0;
    lineOut(fmt("DriftLab  /  %s  /  %s  /  24 measured strokes",current.stamp,names[current.mode]));
    lineOut(fmt("Labels (stage 1 if read, 0 means unknown)  %d CPI   %d Hz   sensor %s",current.cpi,current.hz,angleText(current.setting)));
    lineOut(fmt("Mouse  %s   USB %s:%s   firmware %s   %s",tested.name[0]?tested.name:"unknown",tested.vid>=0?hex4(tested.vid):"----",tested.pid>=0?hex4(tested.pid):"----",tested.firmware[0]?tested.firmware:"unknown",tested.cfg.ok?"settings read from device":"settings not read"));
    if(tested.cfg.ok)lineOut(fmt("Device  CPI %d/%d stage 1 of %d   %d Hz   LOD %s   snap %d   ripple %d   sync %d   angle %s",tested.cfg.cpiX[0],tested.cfg.cpiY[0],tested.cfg.stages,tested.cfg.hz,tested.cfg.lod,tested.cfg.angleSnap,tested.cfg.ripple,tested.cfg.motionSync,tested.cfg.angle==EGG_ANGLE_NONE?"n/a":fmt("%d",tested.cfg.angle)));
    lineOut(raHad?fmt("Raw Accel  profile '%s'   rotation %+ deg at test",raProfAtTest,raAtTest):"Raw Accel  not linked at test");
    lineOut("Raw Accel values above are from disk. The active driver state is unknown.");
    lineOut(fmt("Rotation model  correction %+ deg   95%% [%+, %+]   held-out gain %d%%   R %d%%  L %d%%   fixable %d   settled %d",result.phi,result.phiCI.lo,result.phiCI.hi,pct(result.gain),pct(result.gainRight),pct(result.gainLeft),result.fixable,result.settled));
    lineOut(fmt("Shape index  tilt %d%%   left-right %d%%   stroke-to-stroke %d%%   curve %d%%",pct(result.share[0]),pct(result.share[1]),pct(result.share[2]),pct(result.share[3])));
    lineOut(fmt("Measured polling peak %d Hz   test device %s",measuredHz,tested.raw&&device&&tested.raw!=device?"DIFFERENT from detected mouse":"matches detected mouse"));
    lineOut(fmt("Path RMS %f%%   End drift %f%%   Peak %f%%   Bend %f%%  (means, %% of chord)",result.path,result.drift,result.peak,result.bend));
    lineOut(fmt("Tilt %+ deg   nominal 95%% interval [%+, %+]   same sign %d/24",result.angle.avg,result.angle.lo,result.angle.hi,result.agree));
    lineOut(fmt("Direction-normalized angles   Right %+  Left %+  Slow %+  Fast %+",result.right,result.left,result.slow,result.fast));
    lineOut(fmt("Average signed bow (down positive)   Right %+%%  Left %+%%",result.arc[0],result.arc[1]));
    lineOut(fmt("Rejected/redone %d   Largest move gap %f ms   Pace separated %d",current.retries,result.gap,result.speedOK));
    lineOut(fmt("SIMULATION ONLY   trial rotation %d deg clockwise   held-out path %f%% to %f%%   passed gates %d",result.delta,result.held0,result.held,result.eligible));
    if(reference){
        lineOut(fmt("Reference %s   %s   %f%% path   sensor %s",base.stamp,names[base.mode],old.path,angleText(base.setting)));
        lineOut(fmt("Measured decrease %+ pp   nominal 95%% interval [%+, %+]   comparable %d",diff.gain.avg,diff.gain.lo,diff.gain.hi,diff.comparable));
    }
    lineOut("See BUILD.md for assumptions and quality gates. Raw CSV times are batch delivery times.");
    lineOut("trial,span_counts,ms,reports,angle_deg,path_pct,peak_pct,bend_pct,bow_pct,max_gap_us");
    for(int i=0;i<N;i++){
        Trial *t=current.t+i;
        lineOut(fmt("%d,%d,%d,%d,%f,%f,%f,%f,%f,%d",i+1,t->span,t->ms,t->n,t->tilt,score(t,0),t->peak,t->bend,t->bow,t->gap));
    }
    if(!finish())return 0;
    fileOut=createNew(current.stamp,".dl1");
    if(fileOut==INVALID_HANDLE_VALUE)return 0;
    unsigned check=checksum(&current);put(&current,sizeof current);put(&check,sizeof check);
    return finish();
}
static int stampOK(const WCHAR *f){
    if(lstrlenW(f)!=23)return 0;
    for(int j=0;j<19;j++){
        if(j==8||j==15){if(f[j]!='-')return 0;}
        else if(f[j]<'0'||f[j]>'9')return 0;
    }
    return 1;
}
static void listHistory(void){
    history=selected=0;
    if(!filepath("*",".dl1"))return;
    WIN32_FIND_DATAW d;
    HANDLE h=FindFirstFileW(path,&d);if(h==INVALID_HANDLE_VALUE)return;
    do{
        if(!stampOK(d.cFileName))continue;
        char s[24]={0};for(int j=0;j<19;j++)s[j]=(char)d.cFileName[j];
        int k=history;
        if(k==512){if(lstrcmpA(stamps[511],s)>=0)continue;k--;}else history++;
        while(k>0&&lstrcmpA(stamps[k-1],s)<0){lstrcpyA(stamps[k],stamps[k-1]);k--;}
        lstrcpyA(stamps[k],s);
    }while(FindNextFileW(h,&d));FindClose(h);
}
static int readSession(int index,Session *s){
    if(index<0||index>=history||!filepath(stamps[index],".dl1"))return 0;
    HANDLE h=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if(h==INVALID_HANDLE_VALUE)return 0;
    static Session z;
    DWORD n=0;unsigned check=0;
    int ok=ReadFile(h,&z,sizeof z,&n,NULL)&&n==sizeof z&&ReadFile(h,&check,4,&n,NULL)&&n==4;
    char extra;
    if(ok)ok=ReadFile(h,&extra,1,&n,NULL)&&!n;
    CloseHandle(h);
    if(!ok||z.retries<0||check!=checksum(&z)||z.stamp[19]||lstrcmpA(z.stamp,stamps[index])||
        z.mode<0||z.mode>5||z.cpi<0||z.cpi>40000||z.hz<0||z.hz>8000||
        (z.setting!=UNKNOWN && (z.setting< -127||z.setting>127)))return 0;
    for(int i=0;i<N;i++){
        Trial *t=z.t+i;
        if(t->n<12||t->n>CAP||t->ms<40||t->ms>4000||t->span<400||t->span>500000||
           t->gap<0||t->gap>180000||!(t->x>.90&&t->x<=1&&mag(t->y)<=.47*t->x+1e-9&&
           mag(t->x*t->x+t->y*t->y-1)<1e-8&&mag(t->tilt-degrees(t->y/t->x))<1e-6&&
           t->xx>0&&t->yy>=0&&t->xy*t->xy<=t->xx*t->yy+1e-10&&
           t->bend>=0&&t->peak>=0&&t->peak<=60.00001&&mag(t->xx)<2&&mag(t->xy)<2&&
           mag(t->yy)<2&&mag(t->bend)<200&&mag(t->bow)<200&&mag(t->peak)<200))return 0;
        for(int j=0;j<=M;j++)if(!(mag(t->trace[j])<=100))return 0;
    }
    *s=z;return 1;
}
// Drawing uses a fixed logical canvas and a scaled, double-buffered GDI blit.
#include "ui.h"
static void show(int page){pressed=-1;nb=0;hover=-1;screen=page;note="";QueryPerformanceCounter(&shownAt);refresh();}
_Static_assert(sizeof(void*)==8 && sizeof(RAWINPUTHEADER)==24 && sizeof(RAWMOUSE)==24 &&
               _Alignof(RAWINPUT)>=8,"Native Windows x64 Raw Input required");
static union { RAWINPUT ri; unsigned char bytes[262144]; } batch;
static void acceptPacket(RAWINPUT *p,int us){
    Sweep *r=runs+done;
    if(p->header.dwType!=RIM_TYPEMOUSE||p->header.dwSize<sizeof(RAWINPUTHEADER)+sizeof(RAWMOUSE)){r->err=1;return;}
    RAWMOUSE m=p->data.mouse;
    if(!m.lLastX&&!m.lLastY&&!m.usButtonFlags&&!(m.usFlags&MOUSE_MOVE_ABSOLUTE))return;
    if(!p->header.hDevice || p->header.hDevice!=tested.raw || (m.usFlags&MOUSE_MOVE_ABSOLUTE) || (device && device!=p->header.hDevice)){r->err=2;return;}
    if(m.usButtonFlags){r->err=3;return;}
    device=p->header.hDevice;
    push(r,m.lLastX,m.lLastY,us);
}
static int elapsed(void){
    LARGE_INTEGER t;QueryPerformanceCounter(&t);
    if(t.QuadPart-started.QuadPart>freq.QuadPart*6)return 6000001;
    return (int)((t.QuadPart-started.QuadPart)*1000000/freq.QuadPart);
}
static void countPacket(RAWINPUT *p){
    if(p->header.dwType!=RIM_TYPEMOUSE||p->header.dwSize<sizeof(RAWINPUTHEADER)+sizeof(RAWMOUSE)||!p->header.hDevice)return;
    RAWMOUSE m=p->data.mouse;
    if((!m.lLastX&&!m.lLastY)||(m.usFlags&MOUSE_MOVE_ABSOLUTE))return;
    if(p->header.hDevice!=liveDevice){
        liveDevice=p->header.hDevice;liveCount=measuredHz=0;
        memset(rates,0,sizeof rates);detectPending=1;
    }
    if(liveCount<1000000)liveCount++;
}
static void incoming(LPARAM l){
    if(!active || screen!=1){
        if(screen!=0||active)return;
        UINT n=sizeof batch;
        UINT got=GetRawInputData((HRAWINPUT)l,RID_INPUT,&batch,&n,sizeof(RAWINPUTHEADER));
        if(got==(UINT)-1||got<sizeof(RAWINPUTHEADER)||batch.ri.header.dwSize>got)return;
        countPacket(&batch.ri);
        for(int j=0;j<16;j++){
            n=sizeof batch;
            UINT count=GetRawInputBuffer(&batch.ri,&n,sizeof(RAWINPUTHEADER));
            if(count==(UINT)-1||!count)break;
            size_t pos=0;
            while(count--){
                if(pos>sizeof batch-sizeof(RAWINPUTHEADER))return;
                RAWINPUT *p=(RAWINPUT *)(batch.bytes+pos);
                if(p->header.dwSize<sizeof(RAWINPUTHEADER)||p->header.dwSize>sizeof batch-pos)return;
                countPacket(p);
                pos+=((size_t)p->header.dwSize+7)&~(size_t)7;
            }
        }
        return;
    }
    UINT n=sizeof batch;
    UINT got=GetRawInputData((HRAWINPUT)l,RID_INPUT,&batch,&n,sizeof(RAWINPUTHEADER));
    if(got==(UINT)-1||got<sizeof(RAWINPUTHEADER)||batch.ri.header.dwSize>got){runs[done].err=1;return;}
    acceptPacket(&batch.ri,elapsed());
    for(int j=0;j<16;j++){
        n=sizeof batch;
        UINT count=GetRawInputBuffer(&batch.ri,&n,sizeof(RAWINPUTHEADER));
        if(count==(UINT)-1){runs[done].err=1;return;}
        if(!count)break;
        int us=elapsed();size_t pos=0;
        while(count--){
            if(pos>sizeof batch-sizeof(RAWINPUTHEADER)){runs[done].err=1;return;}
            RAWINPUT *p=(RAWINPUT *)(batch.bytes+pos);
            if(p->header.dwSize<sizeof(RAWINPUTHEADER)||p->header.dwSize>sizeof batch-pos){runs[done].err=1;return;}
            acceptPacket(p,us);
            pos+=((size_t)p->header.dwSize+7)&~(size_t)7;
        }
    }
}
static int registration(int on){
    RAWINPUTDEVICE m={1,2,on?RIDEV_DEVNOTIFY:RIDEV_REMOVE,on?win:NULL};
    return RegisterRawInputDevices(&m,1,sizeof m);
}
static void demo(void){animate(cell(done)<2?1000:360);}
static void beginTest(void){
    if(!registration(1)){note="Raw Input registration failed. Check your Windows input components.";refresh();return;}
    if(!liveDevice){note="Move the mouse you want to test first";refresh();return;}
    if(detectPending||mouse.egg||mouse.raw!=liveDevice){
        detectMouse(liveDevice,&mouse);detectPending=0;autofill();
    }
    if(mouse.cfg.ok && mouse.cfg.angleSnap){note="Turn off snapping in your mouse software and press R";refresh();return;}
    resultValid=0;raMsg="";
    tested=mouse;raHad=fixBaseSet=fromHistory=consumed=0;raBeforeLen=0;
    if(raLinked){raDeviceId(mouse.raw);if(raReadFile()&&raDevId[0]){raSnapshot();int k=raProfileIndex();raAtTest=fixBase=raInfo.profile[k].rotation.value;lstrcpynA(raProfAtTest,raInfo.profile[k].name,RA_NAME);raHad=fixBaseSet=1;}}
    device=NULL;active=done=saved=0;
    memset(&current,0,sizeof current);
    current.cpi=cpi;current.hz=hz;current.mode=mode;current.setting=setting;
    show(S_TEST);demo();
}
// Device values fill the run's labels. Hz falls back to the measured rate
// when the mouse cannot be read.
static void autofill(void){
    const EggConfig *c=&mouse.cfg;
    if(!cpiManual)cpi=c->ok?c->cpiX[0]:0;
    if(!hzManual){int s=snapPolling(measuredHz);hz=c->ok?c->hz:s;}
    if(!angleManual)setting=c->ok?c->angle:UNKNOWN;
}
static void rescan(void){
    if(active||screen!=S_START)return;
    detectMouse(liveDevice,&mouse);detectPending=0;autofill();refresh();
}
// 100 ms ticks. Peak packets per second over any half-second window of
// motion. Half-second windows keep a delayed batch from inflating the rate.
static double spans[20];
static void onTimer(void){
    if(screen!=S_START)return;
    LARGE_INTEGER t;QueryPerformanceCounter(&t);
    double dt=(double)(t.QuadPart-tick.QuadPart)/freq.QuadPart;tick=t;
    if(dt<=0||dt>1)dt=.1,liveCount=0;
    if(rateAt>=40)rateAt=20;
    int at=rateAt++%20;rates[at]=liveCount;spans[at]=dt;liveCount=0;
    double sum=0,span=0;
    for(int k=0;k<5;k++){int i=(at-k+20)%20;sum+=rates[i];span+=spans[i];}
    int rate=span>=.4?(int)(sum/span+.5):0,changed=0;
    if(rateAt>=5&&rate>measuredHz){measuredHz=rate;changed=1;}
    if(detectPending&&screen==S_START&&!active)rescan();
    else if(changed&&screen==S_START){autofill();refresh();}
}
static int confirm(const WCHAR *msg){
    return MessageBoxW(win,msg,L"DriftLab",MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)==IDYES;
}
// The Fix screen shows the exact change before Apply, so no dialog: the
// button is the consent. Applying the same result twice is refused in plan().
static void applyFix(void){
    FixPlan f=plan();
    if(!raLinked||!f.canApply)return;
    char prev[RA_ID];lstrcpyA(prev,raDevId);raDeviceId(device);
    if(!same(prev,raDevId)){consumed=1;raMsg="The mouse changed. Reconnect and test again.";return;}
    int snap=f.p->snap.found&&f.p->snap.value!=0;
    if(raApply(f.target,snap)){nb=0;consumed=appliedPending=1;animate(700);}
}
static void updateStats(void){
    result=analyze(&current);
    if(reference)diff=compare(&base,&current);
}
static void stopSweep(void){
    if(!active)return;active=0;
    if(elapsed()>6000000)runs[done].err=1;
    Sweep *r=runs+done;
    const char *error=r->err==3?"A click or wheel was detected. Swipe again without clicking.":measure(r,done,current.t+done);
    if(error){if(!done)device=NULL;current.retries++;note=error;demo();refresh();return;}
    done++;note="";
    if(done==N){
        updateStats();resultValid=1;appliedPending=0;
        saved=save();
        show(S_RESULT);animate(700);
        if(!saved)note="This run could not be saved. Move DriftLab to a folder you can write to";
    }else demo();
    refresh();
}
static int leaveOK(void){
    if(screen==S_TEST && (done||active))return confirm(L"Stop this test? The swipes so far will be lost.");
    return 1;
}
static void pin(const Session *s){
    base=*s;reference=1;old=analyze(&base);
    cpi=s->cpi;hz=s->hz;setting=s->setting;mode=5;
    cpiManual=hzManual=angleManual=0;autofill();
}
static void goBack(void){
    if(screen==S_TIPS)show(resultValid?S_DETAILS:S_START);
    else if(screen==S_DETAILS)show(S_RESULT);
    else if(screen==S_FIX)show(resultValid&&!fixManage?S_RESULT:S_START);
    else show(S_START);
}
static void action(int id){
    if(active&&id!=3)return;
    if(id>=100){selected=id-100;refresh();return;}
    switch(id){
    case 1:beginTest();break;
    case 2:if(leaveOK()){listHistory();show(S_HISTORY);}break;
    case 3:if(leaveOK()){active=0;show(S_START);}break;
    case 4:if(done){done--;current.retries++;note="Last swipe removed. Do it again";demo();}break;
    case 5:show(S_TIPS);break;
    case 6:if(resultValid)show(S_DETAILS);break;
    case 9:goBack();break;
    case 10:mode=(mode+1)%5;break;
    case 15:case 16:
        if(readSession(selected,&current)){
            fromHistory=1;saved=1;fixBaseSet=0;resultValid=1;appliedPending=0;
            if(id==16){pin(&current);show(S_START);}
            else{updateStats();show(S_RESULT);animate(700);}
        }else note="This run could not be opened";
        break;
    case 17:if(selected>0)selected--;break;
    case 18:if(selected+1<history)selected++;break;
    case 20:rescan();break;
    case 21:fixManage=0;raDeviceId(device?device:mouse.raw);raMsg="";if(raLinked)raReadFile();show(S_FIX);animate(900);break;
    case 22:if(raPick(win,folder)){
        raDeviceId(fixManage?mouse.raw:device);
        if(!fixManage&&!raHad&&!raBeforeLen)raSnapshot();
        pressed=-1;nb=0;QueryPerformanceCounter(&shownAt);animate(900);
    }break;
    case 23:{
        LARGE_INTEGER now;QueryPerformanceCounter(&now);
        if((double)(now.QuadPart-shownAt.QuadPart)/freq.QuadPart>=.4)applyFix();
        break;
    }
    case 24:if(raUndo()){consumed=1;appliedPending=0;nb=0;}break;
    case 25:raStartup(raStartupState()!=RA_START_OK);break;
    case 26:reference=0;mode=0;break;
    case 27:fixManage=1;raMsg="";raDeviceId(mouse.raw);if(raLinked)raReadFile();show(S_FIX);break;
    case 30:raStartup(1);break;
    case 31:reference=0;mode=0;show(S_START);break;
    case 32:ShellExecuteW(win,L"open",L"https://github.com/RawAccelOfficial/rawaccel/releases/latest",NULL,NULL,SW_SHOWNORMAL);break;
    case 33:pin(&current);beginTest();break;
    case 34:if(fixManage&&raTrusted){
        if(!raReadFile()||!noSnap(&raInfo)||raBusy||!regularFile(raWriter))raMsg="Check settings and turn off snapping in every profile first.";
        else if(raRunWriter())raMsg="Writer finished. Run a check to measure the result.";
    }break;
    }
    refresh();
}
// Enter always runs the screen's primary button.
static int primary(void){
    if(screen==S_START)return 1;
    if(screen==S_RESULT)return resultCopy().id;
    if(screen==S_HISTORY)return history?15:3;
    if(screen==S_DETAILS||screen==S_TIPS)return 9;
    if(screen==S_FIX&&fixManage)return !raTrusted||!raInfo.ok?22:raStartupState()==RA_START_OK?9:25;
    if(screen==S_FIX&&!fixManage){
        LARGE_INTEGER t;QueryPerformanceCounter(&t);
        if((double)(t.QuadPart-shownAt.QuadPart)/freq.QuadPart<.4)return 0;   // no double-press apply
        FixPlan f=plan();
        if(!raTrusted||!raInfo.ok)return 22;
        if(appliedPending)return 33;
        if(f.canApply)return 23;
        if(resultValid&&result.fixable&&mag(f.target-f.cur)<.005)return 33;
        return 9;
    }
    return 0;
}
static void key(int k){
    if(k==VK_ESCAPE){if(screen==S_TEST)action(3);else if(screen!=S_START)action(9);return;}
    if(k==VK_RETURN&&screen!=S_TEST){int id=primary();if(id)action(id);return;}
    if(screen==S_START){
        if(k=='A')action(27);else if(k=='O'&&reference)action(26);else if(k=='H')action(2);else if(k=='R')action(20);else if(k=='M')action(10);
    }else if(screen==S_TEST){
        if((k==VK_SPACE||k==VK_RETURN)&&!active){
            captureKey=k;
            if(animOn){animOn=0;KillTimer(win,2);}
            runs[done].n=runs[done].err=0;active=1;note="";
            QueryPerformanceCounter(&started);refresh();
        }else if(k==VK_BACK&&!active)action(4);
    }else if(screen==S_RESULT){
        if(k=='D')action(6);
    }else if(screen==S_DETAILS){
        if(k=='T')action(5);if(k=='H')action(2);
    }else if(screen==S_HISTORY && history){
        if(k==VK_UP)action(17);if(k==VK_DOWN)action(18);if(k=='C')action(16);
    }else if(screen==S_FIX){
        if(k=='U'&&raTrusted&&(fixManage||appliedPending))action(24);
        if(k=='S'&&fixManage&&raTrusted)action(25);
        if(k=='F'&&fixManage)action(22);
        if(k=='D'&&(!raTrusted||!raInfo.ok))action(32);
        if(k=='L')action(34);
    }
}
static int hit(LPARAM lp){
    RECT r;GetClientRect(win,&r);if(!r.right||!r.bottom)return -1;
    r=viewport(r);if(r.right<=r.left||r.bottom<=r.top)return -1;
    mouseX=((short)LOWORD(lp)-r.left)*W/(r.right-r.left);
    mouseY=((short)HIWORD(lp)-r.top)*H/(r.bottom-r.top);
    for(int i=0;i<nb;i++){
        Button b=buttons[i];
        if(mouseX>=b.x&&mouseX<b.x+b.w&&mouseY>=b.y&&mouseY<b.y+b.h)return b.id;
    }
    return -1;
}
static LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM wp,LPARAM lp){
    switch(msg){
    case WM_DPICHANGED:{
        const RECT *b=(const RECT *)lp;
        SetWindowPos(w,NULL,b->left,b->top,b->right-b->left,b->bottom-b->top,SWP_NOZORDER|SWP_NOACTIVATE);
        refresh();return 0;
    }
    case WM_SETTINGCHANGE:{
        BOOL enabled=TRUE;
        if(SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&enabled,0)){
            reducedMotion=!enabled;
            if(reducedMotion){KillTimer(w,2);animOn=0;refresh();}
        }
        break;
    }
    case WM_INPUT_DEVICE_CHANGE:
        if(wp!=GIDC_REMOVAL || ((HANDLE)lp!=liveDevice && (HANDLE)lp!=tested.raw))break;
        goto resetDevice;
    case WM_POWERBROADCAST:
        if(wp!=PBT_APMSUSPEND && wp!=PBT_APMRESUMEAUTOMATIC && wp!=PBT_APMRESUMESUSPEND)break;
    resetDevice:
        active=done=resultValid=appliedPending=reference=mode=detectPending=0;
        liveDevice=device=NULL;liveCount=measuredHz=rateAt=0;
        memset(rates,0,sizeof rates);memset(spans,0,sizeof spans);
        detectMouse(NULL,&mouse);tested=mouse;autofill();show(S_START);
        note="Mouse disconnected or PC slept. Move the mouse and start again";return TRUE;
    case WM_INPUT:incoming(lp);break;
    case WM_TIMER:
        if(wp==2){if(!animOn)return 0;if(progress()>=1){animOn=0;KillTimer(w,2);}refresh();return 0;}
        onTimer();return 0;
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:paint(w);return 0;
    case WM_KEYDOWN:if(!(lp&(1L<<30)))key((int)wp);return 0;
    case WM_KEYUP:if((int)wp==captureKey&&screen==S_TEST)stopSweep();return 0;
    case WM_KILLFOCUS:pressed=-1;if(active){active=0;if(!done)device=NULL;current.retries++;note="The window lost focus. Do this swipe again";refresh();}break;
    case WM_MOUSEMOVE:{
        if(active)return 0;
        int h=hit(lp);
        if(h!=hover){
            hover=h;refresh();
            TRACKMOUSEEVENT t={sizeof t,TME_LEAVE,w,0};TrackMouseEvent(&t);
        }
        return 0;}
    case WM_MOUSELEAVE:if(hover!=-1){hover=-1;refresh();}return 0;
    case WM_SETCURSOR:
        if(LOWORD(lp)==HTCLIENT&&hover>=0){SetCursor(LoadCursorW(NULL,MAKEINTRESOURCEW(32649)));return TRUE;}
        break;
    case WM_LBUTTONDOWN:pressed=active?-1:hit(lp);return 0;
    case WM_LBUTTONUP:{
        int down=pressed;pressed=-1;
        if(active)return 0;
        int h=hit(lp);if(h>=0&&h==down)action(h);
        return 0;}
    case WM_CLOSE:if(leaveOK())DestroyWindow(w);return 0;
    case WM_DESTROY:
        KillTimer(w,1);KillTimer(w,2);registration(0);
        DeleteDC(dc);DeleteObject(bitmap);
        for(int i=0;i<F_COUNT;i++)DeleteObject(fonts[i]);
        PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(w,msg,wp,lp);
}
static void fatal(void){
    MessageBoxW(NULL,L"Startup check failed. DriftLab cannot run in this environment.",L"DriftLab",MB_ICONERROR);
    ExitProcess(1);
}
void entry(void){
    if(!selfcheck(runs)||!QueryPerformanceFrequency(&freq)||!freq.QuadPart)fatal();
    HANDLE one=CreateMutexW(NULL,FALSE,L"Local\\DriftLab.SingleInstance");
    if(!one||GetLastError()==ERROR_ALREADY_EXISTS){
        MessageBoxW(NULL,L"Cannot open a second copy. Close any other DriftLab window first.",L"DriftLab",MB_OK);ExitProcess(0);
    }
    initFolder();if(!SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2))SetProcessDPIAware();
    if(folderOK)raFind(folder);
    BOOL motion=TRUE;SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&motion,0);reducedMotion=!motion;
    HINSTANCE inst=GetModuleHandleW(NULL);
    WNDCLASSW wc={0};wc.lpfnWndProc=proc;wc.hInstance=inst;
    wc.hCursor=LoadCursorW(NULL,MAKEINTRESOURCEW(32512));wc.lpszClassName=L"DriftLab";
    if(!RegisterClassW(&wc))fatal();
    HDC display=GetDC(NULL);dc=CreateCompatibleDC(display);bitmap=CreateCompatibleBitmap(display,W*SS,H*SS);
    ReleaseDC(NULL,display);if(!bitmap||!dc)fatal();
    if(!SelectObject(dc,bitmap)||!SetBkMode(dc,TRANSPARENT)||!SetGraphicsMode(dc,GM_ADVANCED))fatal();
    for(int i=0;i<F_COUNT;i++){
        fonts[i]=CreateFontW(-fontPx[i],0,0,0,fontWt[i],0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
        if(!fonts[i])fatal();
    }
    RECT area={0,0,1024,768};SystemParametersInfoW(SPI_GETWORKAREA,0,&area,0);
    int aw=area.right-area.left,ah=area.bottom-area.top;
    UINT dpi=GetDpiForSystem();if(dpi<96)dpi=96;if(dpi>192)dpi=192;
    int width=aw-40;if(width>W*(int)dpi/96)width=W*(int)dpi/96;
    if(width>(ah-90)*W/H)width=(ah-90)*W/H;
    if(width<1)fatal();
    RECT b={0,0,width,width*H/W};DWORD style=WS_OVERLAPPEDWINDOW;
    AdjustWindowRectExForDpi(&b,style,FALSE,0,dpi);int cx=b.right-b.left,cy=b.bottom-b.top;
    win=CreateWindowExW(0,wc.lpszClassName,L"DriftLab",style,area.left+(aw-cx)/2,area.top+(ah-cy)/2,cx,cy,NULL,NULL,inst,NULL);
    if(!win)fatal();
    ShowWindow(win,SW_SHOW);UpdateWindow(win);
    QueryPerformanceCounter(&tick);QueryPerformanceCounter(&shownAt);
    detectMouse(NULL,&mouse);
    if(!registration(1))note="Raw Input registration failed. Check your Windows input components.";
    refresh();
    SetTimer(win,1,100,NULL);
    MSG m;while(GetMessageW(&m,NULL,0,0)>0){TranslateMessage(&m);DispatchMessageW(&m);}
    ExitProcess(0);
}
