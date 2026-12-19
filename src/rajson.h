// Raw Accel settings.json reader and single-value patcher. No OS calls.
// Key names follow Raw Accel's wrapper (RawAccelOfficial/rawaccel,
// wrapper/wrapper.cpp, MIT). Only numbers are replaced, in place; every other
// byte of the file is kept exactly as it was.
#pragma once

#define RA_PROFILES 16
#define RA_DEVICES 32
#define RA_NAME 256
#define RA_ID 200

typedef struct { int start, end; double value; int found; } RaNum;

typedef struct {
    char name[RA_NAME];
    unsigned short identity[RA_NAME];
    RaNum rotation, snap, yx, lr, ud;
    int combined;                 // 1 whole, 0 by component, -1 unknown
} RaProfile;

typedef struct {
    char id[RA_ID], profile[RA_NAME];
    unsigned short identity[RA_NAME];
    int disabled,hasDisable;
} RaDevice;

typedef struct {
    int ok;
    const char *error;
    char version[32];
    int profiles, devices;
    RaDevice defaults;
    RaProfile profile[RA_PROFILES];
    RaDevice device[RA_DEVICES];
} RaInfo;

typedef struct { const char *s; int n, p, depth; const char *error; } Json;

static void jWs(Json *j){ while(j->p < j->n && (j->s[j->p] == ' ' || j->s[j->p] == '\t' || j->s[j->p] == '\r' || j->s[j->p] == '\n')) j->p++; }
static int jFail(Json *j, const char *e){ if(!j->error) j->error = e; return 0; }
static int jPeek(Json *j){ jWs(j); return j->p < j->n ? (unsigned char)j->s[j->p] : -1; }
static int jEat(Json *j, int c){ if(jPeek(j) != c) return jFail(j, "Unexpected character in settings.json."); j->p++; return 1; }

static int jHex(int c){ return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }

// Decodes a string into out (ASCII; other code points become '?').
static int jDecode(Json *j, char *out, int cap,unsigned short *wide){
    int n = 0,pair=0;
    if(!jEat(j, '"')) return 0;
    while(j->p < j->n){
        int c = (unsigned char)j->s[j->p++];
        if(c == '"'){ if(pair)return jFail(j,"Incomplete Unicode pair.");
            if(wide)wide[n]=0;
            if(out)out[n]=0;
            return 1; }
        if(c < 32) return jFail(j, "Control character in a settings.json string.");
        if(c == '\\'){
            if(j->p >= j->n) break;
            c = (unsigned char)j->s[j->p++];
            if(c == 'u'){
                int v = 0;
                for(int k = 0; k < 4; k++){
                    int h = j->p < j->n ? jHex((unsigned char)j->s[j->p++]) : -1;
                    if(h < 0) return jFail(j, "Bad \\u escape in settings.json.");
                    v = v * 16 + h;
                }
                c = v;
            }else if(c == 'n') c = '\n'; else if(c == 't') c = '\t'; else if(c == 'r') c = '\r';
            else if(c == 'b') c = '\b'; else if(c == 'f') c = '\f';
            else if(c != '"' && c != '\\' && c != '/') return jFail(j, "Bad escape in settings.json.");
        }else if(c >= 128){
            int rest=c<194||c>244?0:c<224?1:c<240?2:3;
            if(!rest)return jFail(j,"Invalid UTF-8.");
            int min=rest==1?128:rest==2?2048:65536;
            c&=127>>(rest+1);
            while(rest--){
                if(j->p>=j->n || (j->s[j->p]&192)!=128)return jFail(j,"Short UTF-8 sequence.");
                c=c*64+(j->s[j->p++]&63);
            }
            if(c<min||c>0x10ffff||(c>=0xd800&&c<=0xdfff))return jFail(j,"Invalid UTF-8.");
        }
        if(!c || pair!=(c>=0xdc00&&c<=0xdfff))return jFail(j,"Invalid Unicode in settings.");
        pair=c>=0xd800&&c<=0xdbff;
        if(out){
            if(n+1+(c>65535)>=cap||c<32)return jFail(j,"Invalid or long settings name.");
            if(c>65535){
                if(wide)wide[n]=(unsigned short)(0xd800+((c-65536)>>10));
                out[n++]='?';c=0xdc00+(c&1023);
            }
            if(wide)wide[n]=(unsigned short)c;
            out[n++]=c<128?(char)c:'?';
        }
    }
    return jFail(j, "Unterminated string in settings.json.");
}

static int jString(Json *j,char *out,int cap){return jDecode(j,out,cap,0);}
static int sameIdentity(const unsigned short *a,const unsigned short *b){
    while(*a&&*a==*b){a++;b++;}
    return *a==*b;
}
static int jNumber(Json *j, RaNum *out){
    jWs(j);
    int start = j->p, neg = 0, digits = 0;
    double v = 0, scale = 1;
    if(j->p < j->n && j->s[j->p] == '-'){ neg = 1; j->p++; }
    while(j->p < j->n && j->s[j->p] >= '0' && j->s[j->p] <= '9'){ v = v * 10 + (j->s[j->p++] - '0'); digits++; }
    if(!digits || (digits>1 && j->s[start+neg]=='0'))return jFail(j,"Invalid integer part.");
    if(j->p < j->n && j->s[j->p] == '.'){
        j->p++;digits=0;
        while(j->p < j->n && j->s[j->p] >= '0' && j->s[j->p] <= '9'){ scale /= 10; v += (j->s[j->p++] - '0') * scale; digits++; }
    }
    if(!digits) return jFail(j, "Bad number in settings.json.");
    if(j->p < j->n && (j->s[j->p] == 'e' || j->s[j->p] == 'E')){
        j->p++;
        int eneg = 0, e = 0, ed = 0;
        if(j->p < j->n && (j->s[j->p] == '+' || j->s[j->p] == '-')) eneg = j->s[j->p++] == '-';
        while(j->p < j->n && j->s[j->p] >= '0' && j->s[j->p] <= '9'){ if(e < 400) e = e * 10 + (j->s[j->p] - '0'); j->p++; ed++; }
        if(!ed) return jFail(j, "Bad exponent in settings.json.");
        if(e>300)return jFail(j,"Exponent outside supported range.");
        while(e--) v = eneg ? v / 10 : v * 10;
    }
    if(!(v<=1e100) || j->p-start>96 || (v>0&&v<1e-100))return jFail(j,"Number outside supported range.");
    if(out){ out->start = start; out->end = j->p; out->value = neg ? -v : v; out->found = 1; }
    return 1;
}

static int jLiteral(Json *j, const char *w){
    jWs(j);
    for(int k = 0; w[k]; k++) if(j->p + k >= j->n || j->s[j->p + k] != w[k]) return jFail(j, "Bad literal in settings.json.");
    while(*w){ j->p++; w++; }
    return 1;
}

static int jSkip(Json *j);
static int jSkipContainer(Json *j, int open, int close){
    if(++j->depth > 64) return jFail(j, "settings.json is nested too deeply.");
    j->p++;
    if(jPeek(j) == close){ j->p++; j->depth--; return 1; }
    for(;;){
        if(open == '{'){ if(!jString(j, 0, 0) || !jEat(j, ':')) return 0; }
        if(!jSkip(j)) return 0;
        int c = jPeek(j);
        if(c == ','){ j->p++; continue; }
        if(c == close){ j->p++; j->depth--; return 1; }
        return jFail(j, "Missing comma or bracket in settings.json.");
    }
}
static int jSkip(Json *j){
    int c = jPeek(j);
    if(c == '{') return jSkipContainer(j, '{', '}');
    if(c == '[') return jSkipContainer(j, '[', ']');
    if(c == '"') return jString(j, 0, 0);
    if(c == 't') return jLiteral(j, "true");
    if(c == 'f') return jLiteral(j, "false");
    if(c == 'n') return jLiteral(j, "null");
    return jNumber(j, 0);
}
static int jBool(Json *j, int *out){
    int c = jPeek(j);
    if(c == 't'){ *out = 1; return jLiteral(j, "true"); }
    if(c == 'f'){ *out = 0; return jLiteral(j, "false"); }
    return jFail(j,"Expected true or false.");
}
static int same(const char *a, const char *b){ while(*a && *a == *b){ a++; b++; } return *a == *b; }
static int sameNoCase(const char *a, const char *b){
    for(;; a++, b++){
        int x = *a >= 'a' && *a <= 'z' ? *a - 32 : *a, y = *b >= 'a' && *b <= 'z' ? *b - 32 : *b;
        if(x != y) return 0;
        if(!x) return 1;
    }
}

// Newtonsoft also binds case variants. Reject aliases and duplicate
// fields affecting profile selection, safety checks or patch locations.
static int uniqueKey(Json *j,const char *key,unsigned *seen){
    static const char *fields[]={"profiles","devices","version","defaultDeviceConfig","disable",
        "id","profile","config","name","Degrees of rotation","Degrees of angle snapping",
        "Y/X output DPI ratio (vertical sens multiplier)","L/R output DPI ratio (left sens multiplier)",
        "U/D output DPI ratio (up sens multiplier)","Input speed calculation parameters",
        "Whole/combined accel (set false for 'by component' mode)"};
    for(unsigned i=0;i<sizeof fields/sizeof *fields;i++)if(sameNoCase(key,fields[i])){
        if(!same(key,fields[i])||(*seen&(1u<<i)))return jFail(j,"Duplicate or ambiguous settings key.");
        *seen|=1u<<i;
    }
    return 1;
}
// Iterates "key": value pairs of the object at the cursor.
#define JSON_OBJECT(j, key, body) do { \
    unsigned seen_=0; \
    if(!jEat(j, '{')) return 0; \
    if(jPeek(j) == '}'){ (j)->p++; break; } \
    for(;;){ \
        char key[160]; \
        if(!jString(j, key, sizeof key) || !uniqueKey(j,key,&seen_) || !jEat(j, ':')) return 0; \
        body \
        int c_ = jPeek(j); \
        if(c_ == ','){ (j)->p++; continue; } \
        if(c_ == '}'){ (j)->p++; break; } \
        return jFail(j, "Missing comma or brace in settings.json."); \
    } } while(0)

static int raSpeedArgs(Json *j, RaProfile *p){
    JSON_OBJECT(j, key, {
        if(same(key, "Whole/combined accel (set false for 'by component' mode)")){ if(!jBool(j, &p->combined)) return 0; }
        else if(!jSkip(j)) return 0;
    });
    return 1;
}
static int raProfile(Json *j, RaProfile *p){
    p->combined = -1;
    JSON_OBJECT(j, key, {
        int ok;
        if(same(key, "name")) ok = jDecode(j,p->name,RA_NAME,p->identity);
        else if(same(key, "Degrees of rotation")) ok = jNumber(j, &p->rotation);
        else if(same(key, "Degrees of angle snapping")) ok = jNumber(j, &p->snap);
        else if(same(key, "Y/X output DPI ratio (vertical sens multiplier)")) ok = jNumber(j, &p->yx);
        else if(same(key, "L/R output DPI ratio (left sens multiplier)")) ok = jNumber(j, &p->lr);
        else if(same(key, "U/D output DPI ratio (up sens multiplier)")) ok = jNumber(j, &p->ud);
        else if(same(key, "Input speed calculation parameters")) ok = raSpeedArgs(j, p);
        else ok = jSkip(j);
        if(!ok) return 0;
    });
    return 1;
}
static int raConfig(Json *j, RaDevice *d){
    JSON_OBJECT(j, key, {
        if(same(key, "disable")){ if(!jBool(j, &d->disabled)) return 0; d->hasDisable=1; }
        else if(!jSkip(j)) return 0;
    });
    return 1;
}
static int raDevice(Json *j, RaDevice *d){
    JSON_OBJECT(j, key, {
        int ok;
        if(same(key, "id")) ok = jDecode(j,d->id,RA_ID,0);
        else if(same(key, "profile")) ok = jDecode(j,d->profile,RA_NAME,d->identity);
        else if(same(key, "config")) ok = raConfig(j, d);
        else ok = jSkip(j);
        if(!ok) return 0;
    });
    return 1;
}
static int raArray(Json *j, RaInfo *r, int profiles){
    if(!jEat(j, '[')) return 0;
    if(jPeek(j) == ']'){ j->p++; return 1; }
    for(;;){
        if(jPeek(j) != '{') return jFail(j, "Expected an object in settings.json.");
        if(profiles){
            if(r->profiles >= RA_PROFILES) return jFail(j, "Too many Raw Accel profiles.");
            if(!raProfile(j, &r->profile[r->profiles++])) return 0;
        }else{
            if(r->devices >= RA_DEVICES) return jFail(j, "Too many Raw Accel devices.");
            if(!raDevice(j, &r->device[r->devices++])) return 0;
        }
        int c = jPeek(j);
        if(c == ','){ j->p++; continue; }
        if(c == ']'){ j->p++; return 1; }
        return jFail(j, "Missing comma or bracket in settings.json.");
    }
}
static int raTop(Json *j, RaInfo *r){
    JSON_OBJECT(j, key, {
        int ok;
        if(same(key, "profiles")) ok = raArray(j, r, 1);
        else if(same(key,"defaultDeviceConfig")) ok=raConfig(j,&r->defaults);
        else if(same(key, "devices")) ok = raArray(j, r, 0);
        else if(same(key, "version")) ok = jString(j, r->version, sizeof r->version);
        else ok = jSkip(j);
        if(!ok) return 0;
    });
    return 1;
}

static void raParse(const char *s, int n, RaInfo *r){
    static const RaInfo zero;
    *r = zero;
    Json j = {s, n, 0, 0, 0};
    if(n >= 3 && (unsigned char)s[0] == 0xEF && (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF) j.p = 3;
    int ok = raTop(&j, r);
    if(ok && jPeek(&j) != -1) ok = jFail(&j, "Extra text after the settings object.");
    if(ok && !r->profiles) ok = jFail(&j, "No driver profiles. Choose classic Raw Accel settings, not GUI preferences.");
    for(int i = 0; ok && i < r->profiles; i++)
        if(!r->profile[i].rotation.found) ok = jFail(&j, "A profile has no \"Degrees of rotation\". Update Raw Accel.");
    for(int i=0;ok&&i<r->profiles;i++){
        RaProfile *p=&r->profile[i];
        if(!(p->rotation.value>=-360&&p->rotation.value<=360&&p->snap.value>=0&&p->snap.value<=45))
            ok=jFail(&j,"Invalid Raw Accel angle.");
        for(int k=0;k<i;k++)if(sameIdentity(p->identity,r->profile[k].identity))
            ok=jFail(&j,"Duplicate profile name.");
    }
    for(int i=0;ok&&i<r->devices;i++){
        for(int k=0;k<i;k++)if(sameNoCase(r->device[i].id,r->device[k].id))
            ok=jFail(&j,"Ambiguous device ID.");
    }
    r->ok = ok;
    r->error = ok ? 0 : j.error ? j.error : "settings.json could not be read.";
}

// The profile the driver uses for a device: its device entry's profile when
// that names an existing profile, otherwise the first profile (driver.cpp).
static int raProfileFor(const RaInfo *r, const char *deviceId){
    for(int i = 0; deviceId && deviceId[0] && i < r->devices; i++){
        if(!sameNoCase(r->device[i].id, deviceId)) continue;
        for(int k = 0; r->device[i].profile[0] && k < r->profiles; k++)
            if(sameIdentity(r->profile[k].identity,r->device[i].identity)) return k;
        break;
    }
    return 0;
}

// Writes a JSON number with up to 4 decimals, no trailing zeros: -2.8301 -> "-2.8301", 3 -> "3.0".
static int raFormat(double v, char *out){
    if(!(v>=-360&&v<=360))return -1;
    long long q = (long long)(v * 10000 + (v >= 0 ? .5 : -.5));
    char *p = out;
    if(q < 0){ *p++ = '-'; q = -q; }
    long long whole = q / 10000; int frac = (int)(q % 10000);
    char b[24]; int n = 0;
    do{ b[n++] = (char)('0' + whole % 10); whole /= 10; }while(whole);
    while(n) *p++ = b[--n];
    *p++ = '.';
    int digits = 4;
    while(digits > 1 && frac % 10 == 0){ frac /= 10; digits--; }
    for(int k = digits - 1; k >= 0; k--){ int d = frac; for(int m = 0; m < k; m++) d /= 10; *p++ = (char)('0' + d % 10); }
    *p = 0;
    return (int)(p - out);
}

// Copies src into dst with one number span replaced. Returns new length or -1.
static int raPatch(const char *src, int n, const RaNum *at, double value, char *dst, int cap){
    char num[32];
    int k=raFormat(value,num);
    if(k<0||!at->found||at->start<0||at->end>n||at->start>=at->end||cap<k||
       n-(at->end-at->start)>cap-k)return -1;
    int o = 0;
    for(int i = 0; i < at->start; i++) dst[o++] = src[i];
    for(int i = 0; i < k; i++) dst[o++] = num[i];
    for(int i = at->end; i < n; i++) dst[o++] = src[i];
    return o;
}
