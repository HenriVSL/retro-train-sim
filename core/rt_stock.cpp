/* rt_stock.cpp - vehicle / consist text parsers and the exact number parser (see rt_stock.h). (T2) */
#include "rt_stock.h"
#include "rt_path.h"
#include "rt_controls.h"
#include <string.h>
#include <stddef.h>

static const float k_pow10[11] = {
    1.0f, 10.0f, 100.0f, 1000.0f, 10000.0f, 100000.0f, 1000000.0f, 10000000.0f,
    100000000.0f, 1000000000.0f, 10000000000.0f
};

int rt_parse_float(const char *s, float *out)
{
    const char *p = s;
    int neg = 0, sig = 0, frac = 0, any = 0, scale_up = 0;
    s32 mant = 0;
    float v;
    while (*p == ' ' || *p == '\t') p++;
    if (*p == '-') { neg = 1; p++; } else if (*p == '+') p++;
    while (*p >= '0' && *p <= '9') {
        any = 1;
        if (sig < 7) { mant = mant * 10 + (*p - '0'); if (mant) sig++; }
        else scale_up++;                       /* digits beyond 7 significant in the integer part */
        p++;
    }
    if (*p == '.') {
        p++;
        while (*p >= '0' && *p <= '9') {
            any = 1;
            if (sig < 7 && scale_up == 0) { mant = mant * 10 + (*p - '0'); frac++; if (mant) sig++; }
            p++;
        }
    }
    if (!any) return 0;
    if (scale_up > 10) scale_up = 10;
    if (frac > 10) frac = 10;
    v = (float)mant;                             /* exact: mant < 10^7 < 2^24 */
    if (scale_up) v = v * k_pow10[scale_up];
    else if (frac) v = v / k_pow10[frac];
    *out = neg ? -v : v;
    return (int)(p - s);
}

int rt_stricmp(const char *a, const char *b)
{
    for (;; a++, b++) {
        int ca = (unsigned char)*a, cb = (unsigned char)*b;
        if (ca >= 'A' && ca <= 'Z') ca += 32;
        if (cb >= 'A' && cb <= 'Z') cb += 32;
        if (ca != cb) return ca - cb;
        if (!ca) return 0;
    }
}

static void copy_trim(char *dst, int size, const char *b, const char *e)
{
    int n;
    while (b < e && (*b == ' ' || *b == '\t')) b++;
    while (e > b && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r')) e--;
    n = (int)(e - b);
    if (n > size - 1) n = size - 1;
    if (n < 0) n = 0;
    memcpy(dst, b, (u32)n);
    dst[n] = 0;
}

int rt_kv_next(const char *text, u32 len, u32 *pos, char *key, int key_size, char *val, int val_size)
{
    while (*pos < len) {
        const char *line = text + *pos, *end = line, *eq = 0, *hash = 0;
        while (end < text + len && *end != '\n') {
            if (!hash && *end == '#') hash = end;
            if (!hash && !eq && *end == '=') eq = end;
            end++;
        }
        *pos = (u32)(end - text) + (end < text + len ? 1u : 0u);
        if (!eq) continue;
        copy_trim(key, key_size, line, eq);
        copy_trim(val, val_size, eq + 1, hash ? hash : end);
        if (key[0]) return 1;
    }
    return 0;
}

void rt_vehicle_defaults(RtVehicleDef *v)
{
    memset(v, 0, sizeof(*v));
    v->type = RT_VEH_COACH;
    v->brake_type = RT_BRAKE_R;
    v->axles = 4;
    v->vmax_kmh = 160.0f;
    v->te_ramp_kn_s = 80.0f;
    v->eb_full_kmh = 8.0f;
    v->eb_zero_kmh = 3.0f;
    v->adh_scale = 1.0f;
    v->adh_util = 0.9f;
    v->adh_util_brake = 0.8f;
    v->davis_a_n_t = 15.0f;
    v->davis_b_n_t_ms = 0.3f;
    v->cda_head_m2 = 3.0f;
    v->cda_tail_m2 = 0.5f;
    v->k_rot = 0.05f;
    v->bc_max_bar = 3.8f;
    v->bc_service_bar = 2.6f;
    v->bc_contact_bar = 0.3f;
    v->ar_l = 150.0f;
    v->ctrl_mode = 0;          /* T16: RT_CTRL_LOCO */
    v->adh_mass_frac = 1.0f;
}

/* table of float keys -> offsets into RtVehicleDef */
typedef struct KeyF { const char *key; u32 off; } KeyF;
#define VOFF(f) ((u32)offsetof(RtVehicleDef, f))

int rt_vehicle_parse(const char *text, u32 len, RtVehicleDef *out)
{
    static const KeyF keys[] = {
        { "mass_t", VOFF(mass_t) }, { "payload_t", VOFF(payload_t) }, { "length_m", VOFF(length_m) },
        { "vmax_kmh", VOFF(vmax_kmh) }, { "te_start_kn", VOFF(te_start_kn) }, { "power_kw", VOFF(power_kw) },
        { "te_ramp_kn_s", VOFF(te_ramp_kn_s) }, { "eb_max_kn", VOFF(eb_max_kn) },
        { "eb_power_kw", VOFF(eb_power_kw) }, { "eb_full_kmh", VOFF(eb_full_kmh) },
        { "eb_zero_kmh", VOFF(eb_zero_kmh) }, { "adh_scale", VOFF(adh_scale) }, { "adh_util", VOFF(adh_util) },
        { "adh_util_brake", VOFF(adh_util_brake) }, { "davis_a_n_t", VOFF(davis_a_n_t) },
        { "davis_b_n_t_ms", VOFF(davis_b_n_t_ms) }, { "cda_head_m2", VOFF(cda_head_m2) },
        { "cda_tail_m2", VOFF(cda_tail_m2) }, { "k_rot", VOFF(k_rot) }, { "brake_kn", VOFF(brake_kn) },
        { "bc_max_bar", VOFF(bc_max_bar) }, { "bc_service_bar", VOFF(bc_service_bar) },
        { "bc_contact_bar", VOFF(bc_contact_bar) }, { "brake_weight_t", VOFF(brake_weight_t) },
        { "ar_l", VOFF(ar_l) }, { "mr_l", VOFF(mr_l) }, { "compressor_barl_s", VOFF(compressor_barl_s) },
        { "adh_mass_frac", VOFF(adh_mass_frac) }, { "jkv_decel_ms2", VOFF(jkv_decel_ms2) },     /* T16 */
        { "hold_brake", VOFF(hold_brake) }
    };
    char key[48], val[64];
    u32 pos = 0;
    rt_vehicle_defaults(out);
    while (rt_kv_next(text, len, &pos, key, sizeof(key), val, sizeof(val))) {
        u32 k, found = 0;
        float f = 0.0f;
        for (k = 0; k < sizeof(keys) / sizeof(keys[0]); k++) {
            if (rt_stricmp(key, keys[k].key) == 0) {
                if (rt_parse_float(val, &f)) *(float *)((char *)out + keys[k].off) = f;
                found = 1;
                break;
            }
        }
        if (found) continue;
        if (rt_stricmp(key, "name") == 0) copy_trim(out->name, RT_NAME_LEN, val, val + strlen(val));
        else if (rt_stricmp(key, "type") == 0)
            out->type = (u8)(rt_stricmp(val, "loco") == 0 ? RT_VEH_LOCO : rt_stricmp(val, "emu") == 0 ? RT_VEH_EMU : RT_VEH_COACH);
        else if (rt_stricmp(key, "brake_type") == 0)
            out->brake_type = (u8)(val[0] == 'G' || val[0] == 'g' ? RT_BRAKE_G : val[0] == 'P' || val[0] == 'p' ? RT_BRAKE_P : RT_BRAKE_R);
        else if (rt_stricmp(key, "axles") == 0) { if (rt_parse_float(val, &f)) out->axles = (s32)f; }
        else if (rt_stricmp(key, "seats") == 0) { if (rt_parse_float(val, &f)) out->seats = (s32)f; }
        else if (rt_stricmp(key, "double_deck") == 0) { if (rt_parse_float(val, &f)) out->double_deck = (u8)(f != 0.0f); }
        else if (rt_stricmp(key, "control") == 0)                                   /* T16, T22 dual */
            out->ctrl_mode = (u8)(rt_stricmp(val, "combined") == 0 ? RT_CTRL_COMBINED :
                                  rt_stricmp(val, "dual") == 0 ? RT_CTRL_DUAL : RT_CTRL_LOCO);
        else if (rt_stricmp(key, "tilting") == 0) { if (rt_parse_float(val, &f)) out->tilting = (u8)(f != 0.0f); }  /* T22 */
        else if (rt_stricmp(key, "ep_brake") == 0) { if (rt_parse_float(val, &f)) out->ep_brake = (u8)(f != 0.0f); }
        else if (rt_stricmp(key, "fixed_unit") == 0) { if (rt_parse_float(val, &f)) out->fixed_unit = (u8)(f != 0.0f); }
        else out->unknown_keys++;
    }
    if (out->bc_service_bar > out->bc_max_bar) out->bc_service_bar = out->bc_max_bar;
    if (out->adh_mass_frac <= 0.0f || out->adh_mass_frac > 1.0f) out->adh_mass_frac = 1.0f;
    return out->mass_t > 0.0f && out->length_m > 0.0f;
}

int rt_consist_parse(const char *text, u32 len, RtConsistDef *out)
{
    char key[48], val[64];
    u32 pos = 0;
    memset(out, 0, sizeof(*out));
    out->speed_class = RT_SPD_LOCO;
    while (rt_kv_next(text, len, &pos, key, sizeof(key), val, sizeof(val))) {
        if (rt_stricmp(key, "name") == 0) copy_trim(out->name, RT_NAME_LEN, val, val + strlen(val));
        else if (rt_stricmp(key, "class") == 0) out->speed_class = rt_stricmp(val, "emu") == 0 ? RT_SPD_EMU : RT_SPD_LOCO;
        else if (rt_stricmp(key, "load") == 0) rt_parse_float(val, &out->load);
        else if (rt_stricmp(key, "vehicle") == 0) {
            char *sp = val;
            int count = 1, c;
            float f;
            while (*sp && *sp != ' ' && *sp != '\t') sp++;
            if (*sp) { *sp++ = 0; if (rt_parse_float(sp, &f) && f >= 1.0f) count = (int)f; }
            for (c = 0; c < count && out->n < RT_MAX_VEH; c++) {
                copy_trim(out->file[out->n], RT_NAME_LEN, val, val + strlen(val));
                out->n++;
            }
        }
    }
    return out->n > 0;
}

float rt_consist_mass_t(const RtConsistDef *c)
{
    float m = 0.0f;
    int i;
    float f;
    for (i = 0; i < c->n; i++) {                   /* one float op per statement (rt_math.h) */
        f = c->veh[i].payload_t * c->load;
        f = f + c->veh[i].mass_t;
        m = m + f;
    }
    return m;
}

float rt_consist_length_m(const RtConsistDef *c)
{
    float l = 0.0f;
    int i;
    for (i = 0; i < c->n; i++) l = l + c->veh[i].length_m;
    return l;
}

float rt_consist_vmax_kmh(const RtConsistDef *c)
{
    float v = 0.0f;
    int i;
    for (i = 0; i < c->n; i++) if (i == 0 || c->veh[i].vmax_kmh < v) v = c->veh[i].vmax_kmh;
    return v;
}

float rt_consist_brake_pct(const RtConsistDef *c)
{
    float bw = 0.0f, m = rt_consist_mass_t(c);
    int i;
    for (i = 0; i < c->n; i++) bw = bw + c->veh[i].brake_weight_t;
    if (m <= 0.0f) return 0.0f;
    bw = bw * 100.0f;
    bw = bw / m;
    return bw;
}

void rt_consist_set_class(RtConsistDef *c)
{
    if (c->n > 0) c->speed_class = c->veh[0].type == RT_VEH_EMU ? RT_SPD_EMU : RT_SPD_LOCO;
}

int rt_consist_tilting(const RtConsistDef *c)
{
    int i;
    if (c->n <= 0) return 0;
    for (i = 0; i < c->n; i++) if (!c->veh[i].tilting) return 0;
    return 1;
}

int rt_consist_units(const RtConsistDef *c)
{
    int i, n = 0;
    for (i = 0; i < c->n; i++) if (c->veh[i].fixed_unit) n++;
    return n;
}
