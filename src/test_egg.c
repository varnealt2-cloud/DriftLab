// Decoder tests. Fixtures and expected values follow OpenMouse's own tests
// (mouse-protocol src/drivers/endgame/*.test.ts). Native build, no Windows.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL at line %d: %s\n",__LINE__,#x); exit(1); } } while(0)
#include "egg.h"

static unsigned char buf[1041];

// Windows HidD_GetFeature layout: [0] report ID, [1] status, blob from [16].
static void reset(void){
    memset(buf, 0, sizeof buf);
    buf[0] = EGG_REPORT_CONFIG; buf[1] = 0x01;
    buf[EGG_POLLING] = 1; buf[EGG_LEVELS] = 2;
    buf[EGG_FIRST_CPI + 1] = 800 & 255; buf[EGG_FIRST_CPI + 2] = 800 >> 8;
    buf[EGG_FIRST_CPI + 3] = 800 & 255; buf[EGG_FIRST_CPI + 4] = 800 >> 8;
    buf[EGG_FIRST_CPI + 6] = 1600 & 255; buf[EGG_FIRST_CPI + 7] = 1600 >> 8;
}

int main(void){
    const EggModel *v2 = eggModel(0x1978), *v1 = eggModel(0x1964), *el1 = eggModel(0x1988), *frost = eggModel(0x1976);
    CHECK(v2 && v1 && el1 && frost && !eggModel(0x1970) && !eggModel(0x1234));
    CHECK(!strcmp(v2->name, "Endgame Gear OP1 8K v2"));

    // OP1 8K v2, typical settings.
    reset();
    buf[EGG_LOD] = 3; buf[EGG_SYNC] = 1; buf[EGG_ANGLE] = 0xFD; buf[EGG_MAX_FPS] = 1;
    EggConfig c = eggDecode(v2, buf, sizeof buf);
    CHECK(c.ok && c.hz == 8000 && c.stages == 2 && c.cpiX[0] == 800 && c.cpiY[0] == 800 && c.cpiX[1] == 1600);
    CHECK(!strcmp(c.lod, "1.0 mm") && !c.glass && !c.angleSnap && c.ripple == 0 && c.motionSync == 1);
    CHECK(c.angle == -3 && c.forceMaxFps == 1);
    puts("OP1 8K v2      8000 Hz, 800 CPI, 1.0 mm, sync on, angle -3     ok");

    // Polling divider: 8000 / divider (OpenMouse decodePollingRate, wired).
    int dividers[] = {1, 2, 4, 8, 16, 32, 64}, hz[] = {8000, 4000, 2000, 1000, 500, 250, 125};
    for(int i = 0; i < 7; i++){ buf[EGG_POLLING] = (unsigned char)dividers[i]; CHECK(eggDecode(v2, buf, sizeof buf).hz == hz[i]); }
    puts("Polling        all seven dividers                              ok");

    // Angle tuning is a signed byte across the full -127..+127 range.
    reset();
    for(int a = -127; a <= 127; a++){ buf[EGG_ANGLE] = (unsigned char)(a & 255); CHECK(eggDecode(v2, buf, sizeof buf).angle == a); }
    puts("Angle tuning   -127..+127                                      ok");

    // v2 LOD has 11 options; glass mode switches to 1.0 / 2.0 mm.
    reset();
    buf[EGG_LOD] = 10; CHECK(!strcmp(eggDecode(v2, buf, sizeof buf).lod, "1.7 mm"));
    buf[EGG_LOD] = 11; CHECK(!strcmp(eggDecode(v2, buf, sizeof buf).lod, "?"));
    buf[EGG_GLASS] = 1; buf[EGG_LOD] = 1;
    c = eggDecode(v2, buf, sizeof buf);
    CHECK(c.glass && !strcmp(c.lod, "2.0 mm (glass)"));
    c = eggDecode(frost, buf, sizeof buf);
    CHECK(c.glass && c.angle == EGG_ANGLE_NONE);
    puts("Lift-off       v2 table, glass mode                            ok");

    // Original OP1 8K: three LOD steps, no v2 sensor controls, ignores glass byte.
    reset();
    buf[EGG_LOD] = 2; buf[EGG_GLASS] = 1; buf[EGG_SNAP] = 1; buf[EGG_RIPPLE] = 1; buf[EGG_FILTERS] = 1;
    c = eggDecode(v1, buf, sizeof buf);
    CHECK(c.ok && !c.glass && !strcmp(c.lod, "2 mm") && c.angleSnap && c.ripple == 1 && c.slamclick);
    CHECK(c.angle == EGG_ANGLE_NONE && c.forceMaxFps == -1);
    puts("OP1 8K (v1)    2 mm, snap on, ripple on, no angle tuning       ok");

    // EL1, from OpenMouse's EL1 test: blob[0x05]=0x01 -> 8000 Hz,
    // blob[0x09]=0xC7 -> 1.0 mm, ripple byte is a tuning enum, not a switch.
    reset();
    buf[16 + 0x05] = 0x01; buf[16 + 0x09] = 0xC7; buf[16 + 0x0B] = 0x00;
    c = eggDecode(el1, buf, sizeof buf);
    CHECK(c.ok && c.hz == 8000 && !strcmp(c.lod, "1.0 mm") && c.ripple == -1 && !c.glass);
    buf[16 + 0x09] = 0xD9; CHECK(!strcmp(eggDecode(el1, buf, sizeof buf).lod, "1.7 mm"));
    puts("EL1            8000 Hz, register LOD bytes                     ok");

    // Rejections mirror OpenMouse isValidConfig.
    reset(); buf[1] = 0x03; CHECK(!eggDecode(v2, buf, sizeof buf).ok);
    reset(); buf[EGG_LEVELS] = 0; CHECK(!eggDecode(v2, buf, sizeof buf).ok);
    reset(); buf[EGG_LEVELS] = 5; CHECK(!eggDecode(v2, buf, sizeof buf).ok);
    reset(); buf[EGG_POLLING] = 0; CHECK(!eggDecode(v2, buf, sizeof buf).ok);
    reset(); buf[EGG_FIRST_CPI + 1] = 5; buf[EGG_FIRST_CPI + 2] = 0; CHECK(!eggDecode(v2, buf, sizeof buf).ok);
    reset(); CHECK(!eggDecode(v1, buf, 130).ok && eggDecode(v1, buf, 131).ok);
    reset(); CHECK(!eggDecode(NULL, buf, sizeof buf).ok);
    reset(); buf[EGG_FIRST_CPI + 1] = 0x30; buf[EGG_FIRST_CPI + 2] = 0x75; // 30000
    CHECK(eggDecode(v2, buf, sizeof buf).ok && !eggDecode(v1, buf, sizeof buf).ok);
    puts("Rejections     busy, stages, divider, CPI range, short, model  ok");

    // A doubled wire header is dropped before decoding.
    reset();
    static unsigned char twice[1042];
    twice[0] = EGG_REPORT_CONFIG; memcpy(twice + 1, buf, sizeof buf);
    c = eggDecode(v2, twice, sizeof twice);
    CHECK(c.ok && c.hz == 8000 && c.cpiX[0] == 800);
    puts("Framing        doubled header                                  ok");

    // Firmware BCD, from OpenMouse's firmware tests.
    char fw[8];
    unsigned char r[1040] = {0};
    r[1] = 0x01; CHECK(!eggFirmware(r, 20, fw) && !fw[0]);
    r[17] = 0x07; r[18] = 0x01; CHECK(eggFirmware(r, 20, fw) && !strcmp(fw, "V1.07"));
    r[17] = 0x37; CHECK(eggFirmware(r, 20, fw) && !strcmp(fw, "V1.37"));
    memset(r, 0, sizeof r); r[0] = 0xA1; r[1] = 0x01; r[17] = 0x24; r[18] = 0x01;
    CHECK(eggFirmware(r, 1040, fw) && !strcmp(fw, "V1.24"));
    r[17] = 0x02; r[18] = 0x12; CHECK(eggFirmware(r, 1040, fw) && !strcmp(fw, "V12.02"));
    puts("Firmware       V1.07, V1.37, V1.24, V12.02, none               ok");

    // Polling rate snapping for the live measurement.
    CHECK(snapPolling(0) == 0 && snapPolling(60) == 0);
    CHECK(snapPolling(7930) == 8000 && snapPolling(990) == 1000 && snapPolling(1960) == 2000);
    CHECK(snapPolling(124) == 125 && snapPolling(510) == 500 && snapPolling(3600) == 4000 && snapPolling(3100) == 0);
    CHECK(snapPolling(1400) == 0 && snapPolling(5600) == 0);
    puts("Live polling   snap to 125..8000, refuse in-between values     ok");

    unsigned char doubled[24]={0xa1,0xa1,1};doubled[18]=0x37;doubled[19]=1;
    CHECK(eggFirmware(doubled,24,fw)&&!strcmp(fw,"V1.37"));
    doubled[1]=0;CHECK(eggFirmware(doubled,24,fw));
    doubled[2]=3;CHECK(!eggFirmware(doubled,24,fw));
    reset();buf[EGG_ANGLE]=128;CHECK(!eggDecode(v2,buf,sizeof buf).ok);
    puts("PASS - decoder");
    return 0;
}
