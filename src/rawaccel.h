// Raw Accel link: find settings.json, change only "Degrees of rotation"
// (and, with consent, "Degrees of angle snapping" to 0) in the profile the
// driver uses for this mouse, then apply it with Raw Accel's own writer.exe.
// The first change keeps a byte-exact backup of the original file.
#pragma once
#include <commdlg.h>
#include <cfgmgr32.h>
#include "rajson.h"

static WCHAR raPath[MAX_PATH], raWriter[MAX_PATH], raDir[MAX_PATH], raBackup[MAX_PATH], raTmp[MAX_PATH], raLinkFile[MAX_PATH];
static char raText[1 << 20], raOut[1 << 20], raOut2[1 << 20];
static int raLen, raLinked;
static RaInfo raInfo;
static char raDevId[RA_ID];
static const char *raMsg = "";

static int wlen(const WCHAR *s){ int n = 0; while(s[n]) n++; return n; }
static int wcat(WCHAR *d, const WCHAR *s, int cap){
    int n = wlen(d), k = wlen(s);
    if(n + k >= cap) return 0;
    for(int i = 0; i <= k; i++) d[n + i] = s[i];
    return 1;
}
static int exists(const WCHAR *p){ return GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES; }

static int raTrusted,raRemembered,raLinkIssue;
static char raBefore[1<<20],raCheck[1<<20];
static int raBeforeLen;
static int sameBytes(const char *a,const char *b,int n){
    for(int i=0;i<n;i++)if(a[i]!=b[i])return 0;
    return 1;
}
static int regularFile(const WCHAR *p){
    DWORD a=GetFileAttributesW(p);
    return a!=INVALID_FILE_ATTRIBUTES && !(a&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT));
}
static int raLocal(const WCHAR *s){
    int n=wlen(s);
    if(n<16||n>=MAX_PATH-24||(s[0]|32)<'a'||(s[0]|32)>'z'||s[1]!=':'||s[2]!='\\')return 0;
    int start=3;
    for(int i=3;i<n;i++){
        WCHAR c=s[i];
        if(c<32||c=='"'||c=='/'||c==':'||c=='?'||c=='*'||c=='<'||c=='>'||c=='|')return 0;
        if(c=='\\'){
            if(start==i||s[i-1]=='.'||s[i-1]==' ')return 0;
            start=i+1;
        }
    }
    WCHAR root[]={s[0],':','\\',0};
    return !lstrcmpiW(s+start,L"settings.json")&&GetDriveTypeW(root)==DRIVE_FIXED;
}
static int raLoad(const WCHAR *file,char *out,int cap){
    if(!regularFile(file))return -1;
    HANDLE h=CreateFileW(file,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    if(h==INVALID_HANDLE_VALUE)return -1;
    DWORD total=0,n=0;int ok=1;
    while(total<(DWORD)cap){
        if(!ReadFile(h,out+total,(DWORD)cap-total,&n,NULL)){ok=0;break;}
        if(!n)break;
        total+=n;
    }
    CloseHandle(h);
    return ok&&total<(DWORD)cap?(int)total:-1;
}
static int raSchema(const RaInfo *r){
    if(!r->ok||!r->defaults.hasDisable)return 0;
    for(int k=0;k<r->profiles;k++){
        const RaProfile *p=r->profile+k;
        if(!p->snap.found||!p->yx.found||!p->lr.found||!p->ud.found||!p->identity[0])return 0;
    }
    for(int k=0;k<r->devices;k++)
        if(!r->device[k].id[0]||!r->device[k].hasDisable)return 0;
    return 1;
}
static int raReadFile(void){
    raInfo.ok=0;
    raLen=raLoad(raPath,raText,sizeof raText);
    if(raLen<0){raMsg="Cannot read settings.json. Use a local file under 1 MiB.";return 0;}
    raParse(raText,raLen,&raInfo);
    if(!raInfo.ok){raMsg=raInfo.error;return 0;}
    if(!raSchema(&raInfo)){raInfo.ok=0;raMsg="Unsupported driver settings. Choose a classic Raw Accel file.";return 0;}
    return 1;
}
static void raSnapshot(void){
    raBeforeLen=raLen;memcpy(raBefore,raText,raLen);
}
static int raUnchanged(void){
    return raInfo.ok&&raBeforeLen==raLen&&sameBytes(raBefore,raText,raLen);
}
static int raSetPath(const WCHAR *settings){
    raLinked=raTrusted=0;
    if(!raLocal(settings)){raMsg="Pick a short, local settings.json path on a fixed drive.";return 0;}
    lstrcpyW(raPath,settings);lstrcpyW(raDir,settings);
    raDir[wlen(raDir)-13]=0;
    lstrcpyW(raWriter,raDir);wcat(raWriter,L"writer.exe",MAX_PATH);
    lstrcpyW(raBackup,raPath);wcat(raBackup,L".driftlab-original",MAX_PATH);
    lstrcpyW(raTmp,raPath);wcat(raTmp,L".driftlab-new",MAX_PATH);
    if(!regularFile(raWriter)){raMsg="Choose settings.json beside Raw Accel's local writer.exe.";return 0;}
    if(!raReadFile())return 0;
    raLinked=1;raMsg="";return 1;
}
static int writeNew(const WCHAR *name,const void *data,DWORD count){
    HANDLE h=CreateFileW(name,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
    if(h==INVALID_HANDLE_VALUE)return 0;
    DWORD n=0;
    int ok=WriteFile(h,data,count,&n,NULL)&&n==count&&FlushFileBuffers(h);
    if(!CloseHandle(h))ok=0;
    if(!ok)DeleteFileW(name);
    return ok;
}
static int raRemember(const WCHAR *dataDir){
    if(!*raLinkFile||!*dataDir)return 0;
    WCHAR dir[MAX_PATH];lstrcpyW(dir,dataDir);dir[wlen(dir)-1]=0;
    if(!CreateDirectoryW(dir,NULL)&&GetLastError()!=ERROR_ALREADY_EXISTS)return 0;
    if(exists(raLinkFile)){
        WCHAR prior[MAX_PATH];int n=raLoad(raLinkFile,(char*)prior,sizeof prior);
        if(n==wlen(raPath)*2&&sameBytes((char*)prior,(char*)raPath,n))return 1;
        WCHAR saved[MAX_PATH];lstrcpyW(saved,raLinkFile);
        if(!regularFile(raLinkFile)||!wcat(saved,L".previous",MAX_PATH))return 0;
        if(!exists(saved)&&!CopyFileW(raLinkFile,saved,TRUE))return 0;
    }
    lstrcpyW(dir,raLinkFile);
    if(!wcat(dir,L".tmp",MAX_PATH)||!writeNew(dir,raPath,2*wlen(raPath)))return 0;
    if(!MoveFileExW(dir,raLinkFile,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){
        DeleteFileW(dir);return 0;
    }
    return 1;
}
// A link is a hint for status only. It never authorizes launching a program.
static void raFind(const WCHAR *dataDir){
    lstrcpyW(raLinkFile,dataDir);
    if(!wcat(raLinkFile,L"rawaccel-link.txt",MAX_PATH)){raLinkFile[0]=0;return;}
    if(!exists(raLinkFile))return;
    WCHAR p[MAX_PATH]={0};
    int n=raLoad(raLinkFile,(char*)p,sizeof p);
    if(n<=0||n%2||2*wlen(p)!=n||!raSetPath(p)){raLinkIssue=1;return;}
    raRemembered=1;
}
static int raPick(HWND owner, const WCHAR *dataDir){
    WCHAR file[MAX_PATH] = L"settings.json";
    OPENFILENAMEW o; memset(&o, 0, sizeof o);
    o.lStructSize = sizeof o; o.hwndOwner = owner;
    o.lpstrFilter = L"Raw Accel settings (settings.json)\0settings.json\0All files\0*.*\0";
    o.lpstrFile = file; o.nMaxFile = MAX_PATH;
    o.lpstrTitle = L"Pick settings.json in your Raw Accel folder";
    o.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY;
    if(!GetOpenFileNameW(&o)) return 0;
    if(!raSetPath(file)){raLinkIssue=1;return 0;}
    raTrusted=1;raLinkIssue=0;raRemembered=raRemember(dataDir);
    if(!raRemembered)raMsg="Link not saved. Move DriftLab to a writable local folder.";
    return 1;
}

// Raw Accel's device id: the instance id without its last segment (wrapper/input.h).
static void raDeviceId(HANDLE raw){
    static WCHAR name[1024], inst[512];
    raDevId[0] = 0;
    UINT size = 1023;
    if(!raw || GetRawInputDeviceInfoW(raw, RIDI_DEVICENAME, name, &size) == (UINT)-1) return;
    name[1023] = 0;
    if(!instanceId(name,inst,sizeof inst))return;
    int k = wlen(inst);
    while(k && inst[k - 1] != L'\\') k--;
    if(k<2 || k>RA_ID || !inst[k])return;
    inst[k - 1] = 0;
    for(int i=0;inst[i];i++)if(inst[i]>=128)return;
    int n = 0;
    for(int i = 0; inst[i] && n < RA_ID - 1; i++) raDevId[n++] = inst[i] < 128 ? (char)inst[i] : '?';
    raDevId[n] = 0;
}

static int raProfileIndex(void){
    for(int i=0;i<raInfo.devices;i++)
        if(same(raDevId,raInfo.device[i].id))return raProfileFor(&raInfo,raDevId);
    return 0;
}
static const RaDevice *raDeviceEntry(void){
    for(int i = 0; raDevId[0] && i < raInfo.devices; i++) if(same(raInfo.device[i].id, raDevId)) return &raInfo.device[i];
    return 0;
}

static int raBusy;
static int raRunWriter(void){
    static WCHAR cmd[3 * MAX_PATH];
    cmd[0] = 0;
    wcat(cmd, L"\"", 3 * MAX_PATH); wcat(cmd, raWriter, 3 * MAX_PATH); wcat(cmd, L"\" \"", 3 * MAX_PATH);
    wcat(cmd, raPath, 3 * MAX_PATH); wcat(cmd, L"\"", 3 * MAX_PATH);
    STARTUPINFOW si; PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof si); si.cb = sizeof si; memset(&pi, 0, sizeof pi);
    if(!CreateProcessW(raWriter, cmd, NULL, NULL, FALSE, 0, NULL, raDir, &si, &pi)){ raMsg = "Could not start writer.exe."; return 0; }
    DWORD wait = WaitForSingleObject(pi.hProcess, 30000), code = 1;
    BOOL status=wait==WAIT_OBJECT_0&&GetExitCodeProcess(pi.hProcess,&code);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    if(!status){raBusy=1;raMsg="Writer status unknown. Close writer.exe and reopen DriftLab to check or undo.";return 0;}
    if(code){ raMsg = "writer.exe refused the settings or stopped. Check Raw Accel."; return 0; }
    return 1;
}

// Keeping the fix after a restart. The Raw Accel driver keeps no settings
// across restarts (its FAQ), so writer.exe must run at every sign-in. DriftLab
// adds one value to the current user's Run key, the standard per-user startup
// entry that Task Manager's Startup tab lists. No admin rights, no console
// window, full Unicode paths. Windows marks startup entries the user turned off
// in StartupApproved\Run; that state is read, and cleared only when the user
// presses Load at sign-in or Repair.
#define RA_RUN_KEY L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"
#define RA_APPROVED_KEY L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run"
#define RA_RUN_NAME L"DriftLab Raw Accel"
enum { RA_START_OFF, RA_START_OK, RA_START_MOVED, RA_START_DISABLED, RA_START_UNKNOWN };

static WCHAR raRunCmd[3 * MAX_PATH];
static const WCHAR *raCommand(void){
    raRunCmd[0] = 0;
    wcat(raRunCmd, L"\"", 3 * MAX_PATH); wcat(raRunCmd, raWriter, 3 * MAX_PATH); wcat(raRunCmd, L"\" \"", 3 * MAX_PATH);
    wcat(raRunCmd, raPath, 3 * MAX_PATH); wcat(raRunCmd, L"\"", 3 * MAX_PATH);
    return raRunCmd;
}
// Path of the old Startup-folder script used by earlier builds.
static WCHAR raOldScript[MAX_PATH];
static int raOldScriptPath(void){
    WCHAR app[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"APPDATA", app, MAX_PATH);
    if(!n || n >= MAX_PATH) return 0;
    lstrcpyW(raOldScript, app);
    return wcat(raOldScript, L"\\Microsoft\\Windows\\Start Menu\\Programs\\Startup\\DriftLab Raw Accel.cmd", MAX_PATH);
}
static int raStartupState(void){
    static WCHAR have[3 * MAX_PATH];
    DWORD size = sizeof have - sizeof(WCHAR);
    LSTATUS status=RegGetValueW(HKEY_CURRENT_USER,RA_RUN_KEY,RA_RUN_NAME,RRF_RT_REG_SZ,NULL,have,&size);
    if(status==ERROR_FILE_NOT_FOUND)return RA_START_OFF;
    if(status||size<4||size>sizeof have||size%2||have[size/2-1]||size!=2u*(wlen(have)+1))return RA_START_UNKNOWN;
    if(!raLinked||lstrcmpiW(have,raCommand())||!regularFile(raWriter)||!regularFile(raPath)){
        // Only a quoted writer/settings pair may be offered for explicit Repair.
        WCHAR old[MAX_PATH];int i=1;
        if(have[0]!='"')return RA_START_UNKNOWN;
        while(have[i]&&have[i]!='"'&&i<MAX_PATH)i++;
        if(i>=MAX_PATH||have[i]!='"'||have[i+1]!=' '||have[i+2]!='"')return RA_START_UNKNOWN;
        int count=wlen(have+i+3);
        if(count<2||count>=MAX_PATH||have[i+2+count]!='"')return RA_START_UNKNOWN;
        memcpy(old,have+i+3,(count-1)*2);old[count-1]=0;
        if(!raLocal(old))return RA_START_UNKNOWN;
        old[count-14]=0;wcat(old,L"writer.exe",MAX_PATH);
        have[i]=0;
        return lstrcmpiW(old,have+1)?RA_START_UNKNOWN:RA_START_MOVED;
    }
    BYTE flag[12];DWORD fs=sizeof flag;
    status=RegGetValueW(HKEY_CURRENT_USER,RA_APPROVED_KEY,RA_RUN_NAME,RRF_RT_REG_BINARY,NULL,flag,&fs);
    if(status==ERROR_FILE_NOT_FOUND)return RA_START_OK;
    // Explorer's binary format is not a public contract. Unknown -> unverified.
    if(status||fs!=12||flag[1]||flag[2]||flag[3])return RA_START_UNKNOWN;
    return flag[0]==3?RA_START_DISABLED:flag[0]==2?RA_START_OK:RA_START_UNKNOWN;
}
// Keep earlier states in uniquely named files outside the Startup folder.
static int archivePath(WCHAR *out,const WCHAR *suffix){
    if(!*raLinkFile)return 0;
    for(int i=0;i<1000;i++){
        WCHAR digits[]={'0'+i/100,'0'+i/10%10,'0'+i%10,0};
        lstrcpyW(out,raLinkFile);
        if(!wcat(out,suffix,MAX_PATH)||!wcat(out,digits,MAX_PATH))return 0;
        if(!exists(out))return 1;
    }
    return 0;
}
static int archiveValue(const WCHAR *key,DWORD kind,const WCHAR *suffix){
    BYTE bytes[2048];DWORD size=sizeof bytes;
    LSTATUS status=RegGetValueW(HKEY_CURRENT_USER,key,RA_RUN_NAME,kind,NULL,bytes,&size);
    if(status==ERROR_FILE_NOT_FOUND)return 1;
    WCHAR path[MAX_PATH];
    return !status&&archivePath(path,suffix)&&writeNew(path,bytes,size);
}
static int noSnap(const RaInfo *r){
    if(!raSchema(r))return 0;
    for(int i=0;i<r->profiles;i++)if(r->profile[i].snap.value!=0)return 0;
    return 1;
}
static int raStartup(int on){
    if(!raTrusted||!raLinked||raBusy){raMsg="Choose the Raw Accel file yourself first.";return 0;}
    int state=raStartupState();
    if(state==RA_START_UNKNOWN||(!on&&state==RA_START_MOVED)){
        raMsg="Unexpected sign-in entry. Check Startup apps before changing it.";return 0;
    }
    if(on){
        if(!regularFile(raWriter)||!raReadFile()||!noSnap(&raInfo)){
            raMsg="Check writer.exe and turn off snapping in every profile first.";return 0;
        }
        if(!raRemembered||wlen(raCommand())>260){
            raMsg="Cannot save sign-in. Use shorter, writable local paths.";return 0;
        }
        if(state==RA_START_OK)return 1;
    }
    if(!archiveValue(RA_RUN_KEY,RRF_RT_REG_SZ,L".run-")||
       !archiveValue(RA_APPROVED_KEY,RRF_RT_REG_BINARY,L".approval-")){
        raMsg="Could not back up the sign-in entry. Check folder access.";return 0;
    }
    if(raOldScriptPath()&&exists(raOldScript)){
        WCHAR backup[MAX_PATH];
        if(!regularFile(raOldScript)||!archivePath(backup,L".old-script-")||
            !CopyFileW(raOldScript,backup,TRUE)||!DeleteFileW(raOldScript)){
            raMsg="Could not retire the earlier startup script. Check the Startup folder.";return 0;
        }
    }
    LSTATUS r;
    if(on){
        const WCHAR *cmd=raCommand();
        r=RegSetKeyValueW(HKEY_CURRENT_USER,RA_RUN_KEY,RA_RUN_NAME,REG_SZ,cmd,(DWORD)((wlen(cmd)+1)*2));
    }else r=RegDeleteKeyValueW(HKEY_CURRENT_USER,RA_RUN_KEY,RA_RUN_NAME);
    if(r!=ERROR_SUCCESS&&(on||r!=ERROR_FILE_NOT_FOUND)){
        raMsg="Could not update the sign-in entry. Check Startup apps.";return 0;
    }
    r=RegDeleteKeyValueW(HKEY_CURRENT_USER,RA_APPROVED_KEY,RA_RUN_NAME);
    if((r!=ERROR_SUCCESS&&r!=ERROR_FILE_NOT_FOUND)||raStartupState()!=(on?RA_START_OK:RA_START_OFF)){
        raMsg="Could not verify the change. Check Startup apps.";return 0;
    }
    raMsg=on?"Your fix now loads every time you sign in.":"Raw Accel no longer loads the fix at sign-in.";
    return 1;
}
static int stillCurrent(const char *expected,int n){
    return n>=0&&raLoad(raPath,raCheck,sizeof raCheck)==n&&sameBytes(expected,raCheck,n);
}
static int raWriteFile(const char *b,int n,const char *expected,int old){
    if(!writeNew(raTmp,b,n))return 0;
    int ok=stillCurrent(expected,old)&&MoveFileExW(raTmp,raPath,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
    if(!ok)DeleteFileW(raTmp);
    return ok;
}
static int raCommit(const char *final,int n){
    static RaInfo check;
    if(n<=0||n>=(int)sizeof raText){raMsg="Cannot prepare the new settings.";return 0;}
    raParse(final,n,&check);
    if(!noSnap(&check)){raMsg="Check the settings and turn off snapping in other profiles first.";return 0;}
    if(!raTrusted||!regularFile(raWriter)||!stillCurrent(raText,raLen)||raBusy){
        raMsg="Check the folder and writer.exe. Reopen DriftLab before trying again.";return 0;
    }
    if(!exists(raBackup)&&!writeNew(raBackup,raText,raLen)){
        raMsg="Could not back up settings.json. Nothing changed.";return 0;
    }
    int old=raLoad(raBackup,raCheck,sizeof raCheck);
    if(old<=0){raMsg="Cannot verify the original backup.";return 0;}
    raParse(raCheck,old,&check);
    if(!raSchema(&check)){raMsg="Invalid original backup. Nothing changed.";return 0;}
    if(old!=raLen||!sameBytes(raCheck,raText,old)){
        WCHAR extra[MAX_PATH];
        if(!archivePath(extra,L".settings-")||!writeNew(extra,raText,raLen)){
            raMsg="Could not keep a copy of the current settings.";return 0;
        }
    }
    if(!raWriteFile(final,n,raText,raLen)){
        raMsg="Cannot save. Check for changes, read-only files or a leftover .driftlab-new file.";return 0;
    }
    if(!stillCurrent(final,n)){raMsg="File changed. Check settings.json before continuing.";return 0;}
    if(!raRunWriter()){
        if(!raBusy&&!raWriteFile(raText,raLen,final,n))
            raMsg="Writer failed and rollback failed. Check the backup before continuing.";
        return 0;
    }
    if(!stillCurrent(final,n)||!raReadFile()){
        raMsg="Writer finished but the file changed. Check Raw Accel and test again.";return 0;
    }
    return 1;
}
static int raApply(double target,int clearSnap){
    if(!raLinked||!raTrusted||!raReadFile())return 0;
    if(raStartupState()==RA_START_UNKNOWN){
        raMsg="Cannot verify the existing sign-in entry. Check Startup apps first.";return 0;
    }
    if(wlen(raCommand())>260){raMsg="Use a shorter Raw Accel path for sign-in.";return 0;}
    if(!raUnchanged()){raMsg="Settings changed since the preview. Test again.";return 0;}
    int k=raProfileIndex();
    int n=raPatch(raText,raLen,&raInfo.profile[k].rotation,target,raOut,sizeof raOut);
    const char *final=raOut;
    if(n>0&&clearSnap){
        static RaInfo tmp;raParse(raOut,n,&tmp);
        n=tmp.ok?raPatch(raOut,n,&tmp.profile[k].snap,0,raOut2,sizeof raOut2):-1;
        final=raOut2;
    }
    if(!raCommit(final,n))return 0;
    raMsg=raStartup(1)?"Applied. It also loads every time you sign in.":
        "Applied, but sign-in was not verified. Use Raw Accel settings to check it.";
    return 1;
}
static int raUndo(void){
    if(!raTrusted||!raLinked||!raReadFile())return 0;
    int n=raLoad(raBackup,raOut,sizeof raOut);
    static RaInfo original;
    if(n<=0){raMsg="No readable DriftLab backup.";return 0;}
    raParse(raOut,n,&original);
    if(!raSchema(&original)){raMsg="The backup is invalid. Nothing changed.";return 0;}
    // Replace from the end so offsets in earlier profiles stay valid.
    char *in=raOut,*out=raOut2;
    for(int i=original.profiles-1;i>=0;i--){
        const RaNum *snap=&original.profile[i].snap;
        if(!snap->value)continue;
        n=raPatch(in,n,snap,0,out,sizeof raOut);
        if(n<=0){raMsg="Cannot prepare a safe restore.";return 0;}
        char *swap=in;in=out;out=swap;
    }
    if(!raCommit(in,n))return 0;
    if(!raStartup(0)){raMsg="Restored with snapping off. Check the sign-in entry, removal failed.";return 1;}
    raMsg="Your original Raw Accel settings are back. Snapping stays off.";
    return 1;
}

// The rotation to set: current + measured correction, mapped through the
// profile's Y/X ratio (rotation runs before that scaling in the driver).
static double raTarget(double current,const Session *s,double yx){
    double t=current+driverAngle(s,N,yx);
    long long q = (long long)(t * 100 + (t >= 0 ? .5 : -.5));
    return q / 100.0;
}
