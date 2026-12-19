// settings.json reader and patcher tests. Native build.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL at line %d: %s\n",__LINE__,#x); exit(1); } } while(0)
#include "rajson.h"

static char src[1 << 20], dst[1 << 20], again[1 << 20];
static RaInfo info, back;

static int load(const char *path){
    FILE *f = fopen(path, "rb"); CHECK(f);
    int n = (int)fread(src, 1, sizeof src, f); fclose(f); return n;
}
int main(int argc, char **argv){
    int n = load(argc > 1 ? argv[1] : "src/fixtures/settings.json");
    raParse(src, n, &info);
    CHECK(info.ok && !strcmp(info.version, "1.7.0") && info.profiles == 2 && info.devices == 2);
    RaProfile *d = &info.profile[0], *o = &info.profile[1];
    CHECK(!strcmp(d->name, "default") && d->rotation.value == 0 && d->snap.value == 0 && d->yx.value == 1 && d->combined == 1);
    CHECK(!strcmp(o->name, "op1 \"8k\" ?") && o->rotation.value == -1.5 && o->snap.value == 2 && o->yx.value == 1.25 && o->combined == 0);
    CHECK(!strcmp(info.device[0].id, "HID\\VID_3367&PID_1978&MI_00") && !info.device[0].disabled && info.device[1].disabled);
    puts("Parse          version, 2 profiles, 2 devices, escapes, unicode, exponents     ok");

    // Device to profile, as the driver resolves it.
    CHECK(raProfileFor(&info, "HID\\VID_3367&PID_1978&MI_00") == 1);
    CHECK(raProfileFor(&info, "hid\\vid_3367&pid_1978&mi_00") == 1);
    CHECK(raProfileFor(&info, "HID\\VID_046D&PID_C547&MI_01&Col01") == 0);   // names a missing profile
    CHECK(raProfileFor(&info, "HID\\VID_1234&PID_0001") == 0 && raProfileFor(&info, "") == 0);
    puts("Device lookup  own profile, case-insensitive, missing profile, default     ok");

    // Patch rotation; only that number changes; file still parses; value round-trips.
    double values[] = {-2.83, 0, 12.3456, -0.0049, 7, -27.5};
    for(int k = 0; k < 6; k++){
        int m = raPatch(src, n, &o->rotation, values[k], dst, sizeof dst);
        CHECK(m > 0);
        CHECK(!memcmp(dst, src, o->rotation.start));
        int tail = n - o->rotation.end;
        CHECK(!memcmp(dst + m - tail, src + o->rotation.end, tail));
        raParse(dst, m, &back);
        CHECK(back.ok && fabs(back.profile[1].rotation.value - values[k]) < 5e-5 && back.profile[0].rotation.value == 0);
        CHECK(back.profile[1].snap.value == 2 && back.profile[1].yx.value == 1.25);
    }
    // Two patches in sequence: rotation, then snap to zero.
    int m = raPatch(src, n, &o->rotation, -2.83, dst, sizeof dst);
    raParse(dst, m, &back);
    int k2 = raPatch(dst, m, &back.profile[1].snap, 0, again, sizeof again);
    raParse(again, k2, &back);
    CHECK(back.ok && back.profile[1].snap.value == 0 && fabs(back.profile[1].rotation.value + 2.83) < 1e-9);
    puts("Patch          6 values round-trip, bytes outside the number untouched     ok");

    char num[32];
    raFormat(-2.83, num); CHECK(!strcmp(num, "-2.83"));
    raFormat(3, num); CHECK(!strcmp(num, "3.0"));
    raFormat(0.00004, num); CHECK(!strcmp(num, "0.0"));
    raFormat(-0.12345, num); CHECK(!strcmp(num, "-0.1235") || !strcmp(num, "-0.1234"));
    puts("Format         -2.83, 3.0, 0.0, 4 decimals                                ok");

    // Rejections.
    const char *bad[] = {"", "{", "[]", "{\"profiles\": []}", "{\"profiles\": [{\"name\": \"x\"}]}",
                         "{\"profiles\": [{\"Degrees of rotation\": }]}", "{\"a\": tru}", "{\"a\": \"\\q\"}",
                         "{\"profiles\": [{\"Degrees of rotation\": 1}]} x", "{\"a\": 1,}", "{\"a\" 1}"};
    for(unsigned k = 0; k < sizeof bad / sizeof *bad; k++){ raParse(bad[k], (int)strlen(bad[k]), &back); CHECK(!back.ok && back.error); }
    const char *good = "\xEF\xBB\xBF{\"profiles\":[{\"name\":\"a\",\"Degrees of rotation\":-0.5e1}],\"devices\":[]}";
    raParse(good, (int)strlen(good), &back);
    CHECK(back.ok && back.profile[0].rotation.value == -5 && back.profile[0].combined == -1);
    puts("Rejections     11 malformed files refused, BOM and exponent accepted      ok");
    const char *extra[]={"01","-.5","1.","1e999","-361","0,\"Degrees of rotation\":2",
       "0,\"degrees of Angle snapping\":1","0,\"name\":\"x\\u0000z\"","1,\"name\":\"\\udfff\"",
       "1,\"name\":\"\xc0\x80\""};
    for(unsigned i=0;i<sizeof extra/sizeof *extra;i++){
        int len=snprintf(dst,sizeof dst,"{\"profiles\":[{\"Degrees of rotation\":%s}]}",extra[i]);
        raParse(dst,len,&back);CHECK(!back.ok);
    }
    const char *uni="{\"defaultDeviceConfig\":{\"disable\":true},\"profiles\":[{\"name\":\"é\",\"Degrees of rotation\":1},{\"name\":\"è\",\"Degrees of rotation\":2}],\"devices\":[{\"id\":\"HID\",\"profile\":\"\\u00e8\"}]}";
    raParse(uni,(int)strlen(uni),&back);
    CHECK(back.ok && back.defaults.disabled && raProfileFor(&back,"HID")==1);
    CHECK(raFormat(1e300,num)<0);
    CHECK(raPatch(src,n,&o->rotation,3,dst,4)<0);
    puts("PASS - distinct Unicode identities, defaults, duplicate fields and numeric bounds");
    puts("PASS - Raw Accel settings.json");
    return 0;
}
