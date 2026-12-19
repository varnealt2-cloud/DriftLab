// Endgame Gear K26/W26 wired configuration decoder. Read-only. No OS calls.
// Ported from OpenMouse mouse-protocol (AGPL-3.0):
//   src/endgame-gear/op1.ts and src/drivers/endgame/egg-op1-hid.ts
//   https://github.com/OpenMouse-Project/mouse-protocol
// Buffers use the Windows HidD_GetFeature layout: [0] report ID, [1] status,
// settings blob from [16]. Offsets match OpenMouse's EGG_OFFSET table.
#pragma once

#define EGG_VID 0x3367
#define EGG_REPORT_CONFIG 0xA0
#define EGG_REPORT_COMMAND 0xA1
#define EGG_OP_FIRMWARE 0x02
#define EGG_OP_LOAD 0x12
#define EGG_ANGLE_NONE 999

enum {
    EGG_POLLING = 21, EGG_FILTERS = 22, EGG_LED_LIFT = 24, EGG_LOD = 25,
    EGG_SNAP = 26, EGG_RIPPLE = 27, EGG_SYNC = 28, EGG_LEVELS = 30,
    EGG_FIRST_CPI = 51, EGG_GLASS = 127, EGG_ANGLE = 128, EGG_MAX_FPS = 129,
    EGG_MIN_CONFIG = 131
};

typedef struct {
    unsigned short pid;
    const char *name;
    char v2, glass, el1;
    int cpiMin, cpiMax;
} EggModel;

// Wired 8K mice only. The 4K wireless family keeps several fields elsewhere.
static const EggModel eggModels[] = {
    {0x1964, "Endgame Gear OP1 8K", 0, 0, 0, 50, 26000},
    {0x1976, "Endgame Gear OP1 8K Purple Frost", 0, 1, 0, 50, 26000},
    {0x1978, "Endgame Gear OP1 8K v2", 1, 1, 0, 10, 30000},
    {0x1966, "Endgame Gear XM2 8K", 0, 0, 0, 50, 26000},
    {0x1980, "Endgame Gear XM2 8K v2", 1, 1, 0, 10, 30000},
    {0x1988, "Endgame Gear EL1", 1, 0, 1, 1, 40000},
};

static const EggModel *eggModel(int pid){
    for(unsigned i = 0; i < sizeof eggModels / sizeof eggModels[0]; i++)
        if(eggModels[i].pid == pid) return &eggModels[i];
    return 0;
}

typedef struct {
    int ok;
    int hz, stages, cpiX[4], cpiY[4];
    const char *lod;          // "?" when the byte is not a known option
    int glass, angleSnap, motionSync, slamclick;
    int ripple;               // -1 = not a plain switch on this model (EL1)
    int forceMaxFps;          // -1 = v1 model
    int angle;                // EGG_ANGLE_NONE = v1 model
} EggConfig;

static int eggU16(const unsigned char *b, int at){ return b[at] | (b[at + 1] << 8); }

static int eggCpiOK(const EggModel *m, int cpi){ return cpi >= m->cpiMin && cpi <= m->cpiMax; }

static const char *eggLod(const EggModel *m, int raw, int glass){
    static const char *v1[] = {"0.7 mm", "1 mm", "2 mm"};
    static const char *v2[] = {"0.7 mm", "0.8 mm", "0.9 mm", "1.0 mm", "1.1 mm", "1.2 mm",
                               "1.3 mm", "1.4 mm", "1.5 mm", "1.6 mm", "1.7 mm"};
    static const char *el1[] = {"0.7 mm", "1.0 mm", "1.2 mm", "1.5 mm", "1.7 mm"};
    static const unsigned char el1Wire[] = {0xC2, 0xC7, 0xCE, 0xD2, 0xD9};
    static const char *glassLod[] = {"1.0 mm (glass)", "2.0 mm (glass)"};
    if(glass) return raw < 2 ? glassLod[raw] : "?";
    if(m->el1){
        for(int i = 0; i < 5; i++) if(el1Wire[i] == raw) return el1[i];
        return raw < 5 ? el1[raw] : "?";
    }
    if(m->v2) return raw < 11 ? v2[raw] : "?";
    return raw < 3 ? v1[raw] : "?";
}

// Status bytes seen on the wire: 01 OK, 03 busy, 07 rejected, 08 unreachable.
static int eggStatus(int b){ return b == 1 || b == 3 || b == 7 || b == 8; }

// Some descriptors make Windows return the wire header twice. Drop the copy.
static const unsigned char *eggFrame(const unsigned char *b, int *len){
    if(*len > 2 && !eggStatus(b[1]) && (b[1] == 0 || b[1] == EGG_REPORT_CONFIG || b[1] == EGG_REPORT_COMMAND) && eggStatus(b[2])){
        (*len)--; return b + 1;
    }
    return b;
}

static EggConfig eggDecode(const EggModel *m, const unsigned char *raw, int len){
    EggConfig c = {0};
    const unsigned char *b = eggFrame(raw, &len);
    if(!m || len < EGG_MIN_CONFIG || (b[0]!=EGG_REPORT_COMMAND && b[0]!=EGG_REPORT_CONFIG) || b[1] != 1 || (m->v2 && b[EGG_ANGLE]==128)) return c;
    int levels = b[EGG_LEVELS], divider = b[EGG_POLLING];
    if(levels < 1 || levels > 4 || divider < 1) return c;
    for(int k = 0; k < 4; k++){
        c.cpiX[k] = eggU16(b, EGG_FIRST_CPI + k * 5 + 1);
        c.cpiY[k] = eggU16(b, EGG_FIRST_CPI + k * 5 + 3);
    }
    if(!eggCpiOK(m, c.cpiX[0]) || !eggCpiOK(m, c.cpiY[0])) return c;
    c.stages = levels;
    c.hz = 8000 / divider;
    c.glass = m->glass && b[EGG_GLASS] != 0;
    c.lod = eggLod(m, b[EGG_LOD], c.glass);
    c.angleSnap = b[EGG_SNAP] != 0;
    c.motionSync = b[EGG_SYNC] != 0;
    c.slamclick = (b[EGG_FILTERS] & 1) != 0;
    c.ripple = m->el1 ? -1 : b[EGG_RIPPLE] != 0;
    c.forceMaxFps = m->v2 ? b[EGG_MAX_FPS] != 0 : -1;
    c.angle = m->v2 ? (b[EGG_ANGLE] > 127 ? b[EGG_ANGLE] - 256 : b[EGG_ANGLE]) : EGG_ANGLE_NONE;
    c.ok = 1;
    return c;
}

// Firmware stores BCD patch then major, e.g. 37 01 = V1.37. Writes "V1.37".
static int eggFirmware(const unsigned char *raw, int len, char out[8]){
    static const int at[] = {17, 16, 18, 2, 4, 6};
    const unsigned char *b = eggFrame(raw, &len);
    if(len<2 || b[1]!=1){out[0]=0;return 0;}
    for(int i = 0; i < 6; i++){
        int p = at[i];
        if(p + 1 >= len) continue;
        int ph = b[p] >> 4, pl = b[p] & 15, mh = b[p + 1] >> 4, ml = b[p + 1] & 15;
        if(ph > 9 || pl > 9 || mh > 9 || ml > 9) continue;
        int major = mh * 10 + ml;
        if(!major) continue;
        char *s = out;
        *s++ = 'V';
        if(major >= 10) *s++ = (char)('0' + major / 10);
        *s++ = (char)('0' + major % 10);
        *s++ = '.'; *s++ = (char)('0' + ph); *s++ = (char)('0' + pl); *s = 0;
        return 1;
    }
    out[0] = 0;
    return 0;
}

// Nearest standard USB polling rate, in log distance.
static int snapPolling(double hz){
    static const int rates[] = {125, 250, 500, 1000, 2000, 4000, 8000};
    if(hz < 90) return 0;
    int best = 125; double gap = 1e9;
    for(int i = 0; i < 7; i++){
        double r = hz / rates[i]; if(r < 1) r = 1 / r;
        if(r < gap){ gap = r; best = rates[i]; }
    }
    return gap < 1.25 ? best : 0;
}
