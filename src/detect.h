// Mouse auto-detection. Read-only: names, USB IDs, Windows pointer options,
// and, on Endgame Gear 8K mice, the stored settings. Nothing is ever written
// to the mouse: the only commands sent are the vendor's "load config" and
// "read firmware" requests, the same ones its own tool sends to read.
#pragma once
#include <setupapi.h>
#include <hidsdi.h>
#include "egg.h"
#include <cfgmgr32.h>
// Exported by cfgmgr32.dll since Windows 8; missing from mingw-w64's header.
DECLSPEC_IMPORT CONFIGRET WINAPI CM_Get_Device_Interface_PropertyW(LPCWSTR, const DEVPROPKEY *, DEVPROPTYPE *, PBYTE, PULONG, ULONG);
static const DEVPROPKEY raInstanceId = {{0x78c34fc8, 0x104a, 0x4aca, {0x9e, 0xa4, 0x52, 0x4d, 0x52, 0x99, 0x6e, 0x57}}, 256};


static int instanceId(const WCHAR *name,WCHAR *inst,ULONG cap){
    DEVPROPTYPE type=0;ULONG bytes=cap;
    if(CM_Get_Device_Interface_PropertyW(name,&raInstanceId,&type,(PBYTE)inst,&bytes,0)!=CR_SUCCESS)return 0;
    return type==DEVPROP_TYPE_STRING && bytes>=4 && bytes<=cap && !(bytes&1) &&
        !inst[bytes/2-1] && (ULONG)(lstrlenW(inst)+1)*2==bytes;
}
static int containerId(DEVINST node,GUID *g){
    static const DEVPROPKEY key={{0x8c7ed206,0x3f8a,0x4827,{0xb3,0xab,0xae,0x9e,0x1f,0xae,0xfc,0x6c}},2};
    DEVPROPTYPE type=0;ULONG size=sizeof *g;
    if(CM_Get_DevNode_PropertyW(node,&key,&type,(PBYTE)g,&size,0)!=CR_SUCCESS ||
        type!=DEVPROP_TYPE_GUID || size!=sizeof *g)return 0;
    for(int i=0;i<16;i++)if(((BYTE*)g)[i])return 1;
    return 0;
}
static int supportsCommand(PHIDP_PREPARSED_DATA pp,const HIDP_CAPS *c){
    static HIDP_VALUE_CAPS v[128]; static HIDP_BUTTON_CAPS b[128];
    USHORT n=c->NumberFeatureValueCaps;
    if(n && n<=128 && HidP_GetValueCaps(HidP_Feature,v,&n,pp)==HIDP_STATUS_SUCCESS)
        for(int i=0;i<n;i++)if(v[i].ReportID==EGG_REPORT_COMMAND)return 1;
    n=c->NumberFeatureButtonCaps;
    if(n && n<=128 && HidP_GetButtonCaps(HidP_Feature,b,&n,pp)==HIDP_STATUS_SUCCESS)
        for(int i=0;i<n;i++)if(b[i].ReportID==EGG_REPORT_COMMAND)return 1;
    return 0;
}
static WCHAR rawPath[1024];


typedef struct {
    HANDLE raw;               // Raw Input handle of the mouse that moved
    int vid, pid;             // -1 when the device has no USB IDs
    char name[72];
    const EggModel *egg;      // Known Endgame Gear 8K model, else 0
    EggConfig cfg;            // cfg.ok when the stored settings were read
    char firmware[8];
    const char *status;
    int speed, precision;     // Windows pointer speed 1-20, Enhance pointer precision
} Detected;

static void toAscii(const WCHAR *w, char *out, int cap){
    int n = 0;
    while(*w == L' ') w++;
    for(; *w && n < cap - 1; w++) out[n++] = *w >= 32 && *w < 127 ? (char)*w : '?';
    while(n && out[n - 1] == ' ') n--;
    out[n] = 0;
}

static int hexAt(const WCHAR *p){
    int v = 0;
    for(int i = 0; i < 4; i++){
        WCHAR c = p[i];
        int d = c >= L'0' && c <= L'9' ? c - L'0' : c >= L'a' && c <= L'f' ? c - L'a' + 10 : c >= L'A' && c <= L'F' ? c - L'A' + 10 : -1;
        if(d < 0) return -1;
        v = v * 16 + d;
    }
    return v;
}

// Finds "VID_xxxx" and "PID_xxxx" in a device path, any case.
static void usbIds(const WCHAR *path, int *vid, int *pid){
    *vid = *pid = -1;
    for(const WCHAR *p = path; p[0] && p[1] && p[2] && p[3]; p++){
        WCHAR a = p[0] | 32, b = p[1] | 32, c = p[2] | 32;
        if(p[3] != L'_') continue;
        if(a == L'v' && b == L'i' && c == L'd' && *vid < 0) *vid = hexAt(p + 4);
        if(a == L'p' && b == L'i' && c == L'd' && *pid < 0) *pid = hexAt(p + 4);
    }
}

static unsigned char feature[4096];

static int eggSend(HANDLE h, int len, int op){
    if((op!=EGG_OP_LOAD && op!=EGG_OP_FIRMWARE) || len<EGG_MIN_CONFIG || len>(int)sizeof feature)return 0;
    memset(feature, 0, (size_t)len);
    feature[0] = EGG_REPORT_COMMAND; feature[1] = (unsigned char)op;
    return HidD_SetFeature(h, feature, (ULONG)len);
}

static int eggGet(HANDLE h, int len, int id){
    memset(feature, 0, (size_t)len);
    feature[0] = (unsigned char)id;
    return HidD_GetFeature(h, feature, (ULONG)len);
}

// OpenMouse's read flow: send LOAD, then poll both report IDs with back-off.
static int eggReadOn(HANDLE h, int len, const EggModel *m, Detected *d){
    for(int round = 0; round < 2; round++){
        if(!eggSend(h, len, EGG_OP_LOAD)) return 0;
        Sleep(80);
        int backoff = 60;
        for(int attempt = 0; attempt < 4; attempt++){
            for(int k = 0; k < 2; k++){
                if(!eggGet(h, len, k ? EGG_REPORT_CONFIG : EGG_REPORT_COMMAND)) continue;
                EggConfig c = eggDecode(m, feature, len);
                if(!c.ok) continue;
                d->cfg = c;
                if(eggSend(h, len, EGG_OP_FIRMWARE)){
                    Sleep(50);
                    for(int f = 0; f < 5; f++){
                        if(eggGet(h, len, EGG_REPORT_COMMAND) && eggFirmware(feature, len, d->firmware)) break;
                        Sleep(50 * (f + 1));
                    }
                }
                return 1;
            }
            Sleep((DWORD)backoff);
            backoff = backoff * 2 > 400 ? 400 : backoff * 2;
        }
    }
    return 0;
}

static union { SP_DEVICE_INTERFACE_DETAIL_DATA_W d; unsigned char bytes[2048]; } detail;

// Tries every vendor-defined HID collection of the matching mouse.
static int eggRead(const EggModel *m, Detected *d){
    WCHAR id[512];DEVINST node;GUID source,other;
    if(!instanceId(rawPath,id,sizeof id)||CM_Locate_DevNodeW(&node,id,0)!=CR_SUCCESS||
       !containerId(node,&source))return 0;
    GUID g; HidD_GetHidGuid(&g);
    HDEVINFO set = SetupDiGetClassDevsW(&g, NULL, NULL, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if(set == INVALID_HANDLE_VALUE) return 0;
    int found = 0, read = 0;
    SP_DEVICE_INTERFACE_DATA item; item.cbSize = sizeof item;
    for(DWORD i = 0; !read && SetupDiEnumDeviceInterfaces(set, NULL, &g, i, &item); i++){
        SP_DEVINFO_DATA info={0};info.cbSize=sizeof info;
        detail.d.cbSize = sizeof detail.d;
        if(!SetupDiGetDeviceInterfaceDetailW(set, &item, &detail.d, sizeof detail, NULL, &info)) continue;
        if(!containerId(info.DevInst,&other))continue;
        int sameUnit=1;
        for(int j=0;j<16;j++)if(((BYTE*)&other)[j]!=((BYTE*)&source)[j])sameUnit=0;
        if(!sameUnit)continue;
        int vid, pid; usbIds(detail.d.DevicePath, &vid, &pid);
        if(vid != EGG_VID || pid != m->pid) continue;
        HANDLE h = CreateFileW(detail.d.DevicePath, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
        if(h == INVALID_HANDLE_VALUE) continue;
        PHIDP_PREPARSED_DATA pp; HIDP_CAPS caps={0};
        if(HidD_GetPreparsedData(h, &pp)){
            int ok = HidP_GetCaps(pp, &caps) == HIDP_STATUS_SUCCESS && supportsCommand(pp,&caps);
            HidD_FreePreparsedData(pp);
            if(ok && caps.UsagePage >= 0xFF00 && caps.FeatureReportByteLength >= EGG_MIN_CONFIG && caps.FeatureReportByteLength <= sizeof feature){
                found = 1;
                read = eggReadOn(h, caps.FeatureReportByteLength, m, d);
            }
        }
        CloseHandle(h);
    }
    SetupDiDestroyDeviceInfoList(set);
    return read ? 1 : found ? -1 : 0;
}

static void detectMouse(HANDLE raw, Detected *d){
    memset(d, 0, sizeof *d);
    d->raw = raw; d->vid = d->pid = -1;
    d->cfg.angle = EGG_ANGLE_NONE;
    int mp[3] = {0, 0, 0};
    if(!SystemParametersInfoW(SPI_GETMOUSESPEED, 0, &d->speed, 0)) d->speed = 0;
    if(SystemParametersInfoW(SPI_GETMOUSE, 0, mp, 0)) d->precision = mp[2] != 0;
    if(!raw){ d->status = "Move this mouse to detect it."; return; }
    UINT size = sizeof rawPath / sizeof rawPath[0] - 1;
    if(GetRawInputDeviceInfoW(raw, RIDI_DEVICENAME, rawPath, &size) == (UINT)-1){
        lstrcpyA(d->name,"Unknown mouse"); d->status = "Windows did not name this device."; return;
    }
    rawPath[sizeof rawPath / sizeof rawPath[0] - 1] = 0;
    usbIds(rawPath, &d->vid, &d->pid);
    HANDLE h = CreateFileW(rawPath, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if(h != INVALID_HANDLE_VALUE){
        WCHAR maker[64] = {0}, product[64] = {0};
        HidD_GetManufacturerString(h, maker, sizeof maker - sizeof(WCHAR));
        HidD_GetProductString(h, product, sizeof product - sizeof(WCHAR));
        CloseHandle(h);
        char a[40], b[72];
        toAscii(maker, a, sizeof a); toAscii(product, b, sizeof b);
        // Prefix the maker unless the product name already contains it.
        int has = 0;
        if(a[0]) for(int i = 0; b[i] && !has; i++){
            int j = 0;
            while(a[j] && b[i + j] && (a[j] | 32) == (b[i + j] | 32)) j++;
            has = !a[j];
        }
        int n = 0;
        if(a[0] && !has){ for(int i = 0; a[i] && n < 40; i++) d->name[n++] = a[i]; d->name[n++] = ' '; }
        for(int i = 0; b[i] && n < (int)sizeof d->name - 1; i++) d->name[n++] = b[i];
        d->name[n] = 0;
    }
    if(d->vid == EGG_VID) d->egg = eggModel(d->pid);
    if(d->egg){
        lstrcpynA(d->name, d->egg->name, sizeof d->name);
        int r = eggRead(d->egg, d);
        d->status = r > 0 ? "Read from the mouse. Nothing was changed." :
            r < 0 ? "Settings busy. Close Endgame Gear's tool, then press R." :
                    "Settings interface not found. Replug the mouse, then press R.";
    }else if(d->vid == EGG_VID){
        if(!d->name[0])lstrcpyA(d->name,"Endgame Gear mouse");
        d->status = "This Endgame Gear model is detected by name only.";
    }else{
        if(!d->name[0]) lstrcpyA(d->name, d->vid < 0 ? "Mouse without USB IDs" : "USB mouse");
        d->status = "DPI not readable for this brand. The test does not need it.";
    }
}
