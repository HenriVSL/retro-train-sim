/* test_pathload.cpp - Mac test for the T1 loaders: loads baked .rrp/.svc files and prints a summary.
   Build (from the project root):
     clang++ -std=c++98 -Wall -Wextra -pedantic -Icore -o /tmp/test_pathload \
         core/tests/test_pathload.cpp core/rt_pathload.cpp core/rt_svc.cpp core/rt_arena.cpp
   Run:  test_pathload data/services/<id>.rrp [data/services/<id>.svc] ...
   (any number of files; the type is taken from the extension). Exit code 0 = all loaded and checks passed.
   Add -DRT_TEST_OWN_ALLOC to use a private rt_alloc instead of core/rt_arena.cpp. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../rt_pathload.h"
#include "../rt_svc.h"

#ifdef RT_TEST_OWN_ALLOC
void *rt_alloc(RtArena *a, u32 bytes)
{
    u32 start = (a->used + 7u) & ~7u;
    if (start + bytes > a->size) return 0;
    a->used = start + bytes;
    memset(a->base + start, 0, bytes);
    return a->base + start;
}
#endif

static const char *g_type_names[RT_OBJ_TYPE_COUNT] = {
    "none", "sig_main", "sig_distant", "sig_combined", "sig_block", "sig_shunt", "balise_group",
    "speed_sign", "speed_adv", "jkv_speed_sign", "station_start", "station_end", "platform_adv",
    "platform", "stop_mark", "switch", "level_crossing", "tunnel", "bridge", "km_post",
    "neutral_section", "wire_end", "jkv_start", "jkv_end", "warning_sign", "buffer_stop",
    "stop_board", "route_end", "group_isolator"
};
static const char *g_cls_names[RT_SPD_NCLASS] = { "EMU", "LOCO", "VEN", "F160", "F200", "F225", "F250", "TS9" };

static u8 *read_file(const char *path, u32 *size)
{
    FILE *f = fopen(path, "rb");
    long n;
    u8 *b;
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    b = (u8 *)malloc((size_t)n + 1);
    if (b && fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); b = 0; }
    fclose(f);
    if (b) b[n] = 0;
    *size = (u32)n;
    return b;
}

static u32 rd_version(const u8 *b) { return (u32)b[4] | ((u32)b[5] << 8) | ((u32)b[6] << 16) | ((u32)b[7] << 24); }

static const char *sname(const RtPath *p, int i) { return (i >= 0 && (u32)i < p->n_str) ? p->str[i] : "-"; }

/* GEOP point at s by linear interpolation; heading h = direction (cos h, sin h) in x/y, so the left normal is
   (-sin h, cos h). Test helper (the test does not link rt_path.cpp). */
static void rt_test_geo(const RtPath *p, s32 s, float *x, float *y, float *z, float *h)
{
    u32 lo = 0, hi = p->n_geo - 1, m;
    float t;
    while (hi - lo > 1) { m = (lo + hi) / 2; if (p->geo[m].s <= s) lo = m; else hi = m; }
    t = p->geo[hi].s > p->geo[lo].s ? (float)(s - p->geo[lo].s) / (float)(p->geo[hi].s - p->geo[lo].s) : 0.0f;
    *x = p->geo[lo].x + t * (p->geo[hi].x - p->geo[lo].x);
    *y = p->geo[lo].y + t * (p->geo[hi].y - p->geo[lo].y);
    *z = p->geo[lo].z + t * (p->geo[hi].z - p->geo[lo].z);
    *h = (float)atan2(p->geo[hi].y - p->geo[lo].y, p->geo[hi].x - p->geo[lo].x);
}

static int test_rrp(const char *path, RtArena *a)
{
    u32 size = 0, i, counts[RT_OBJ_TYPE_COUNT], ngen = 0, nback = 0, nosm = 0, nother = 0;
    int maxk[RT_SPD_NCLASS], mink[RT_SPD_NCLASS], k, r, fails = 0;
    u8 *buf = read_file(path, &size);
    RtPath p;
    u32 used0 = a->used;
    u32 metalen = 0;
    const char *meta;
    if (!buf) { printf("%s: cannot read\n", path); return 1; }
    r = rt_path_load(buf, size, a, &p);
    meta = rt_path_meta(buf, size, &metalen);
    if (r != RT_LOAD_OK) { printf("%s: rt_path_load failed: %d (%s)\n", path, r, rt_load_errstr(r)); free(buf); return 1; }
    printf("== %s (%u bytes, arena %u bytes)\n", path, size, a->used - used0);
    if (meta) {
        /* print the first META lines (name, source) */
        u32 j, line = 0;
        printf("   meta: ");
        for (j = 0; j < metalen && line < 3; j++) {
            if (meta[j] == '\n') { line++; if (line < 3) printf("\n         "); }
            else putchar(meta[j]);
        }
        printf("\n");
    }
    printf("   length %.3f km, origin E %d N %d\n", p.length_mm / 1e6, p.origin_e, p.origin_n);
    printf("   speed segs %u, grade segs %u, curve segs %u, objects %u, stations %u, geo pts %u, strings %u\n",
           p.n_speed, p.n_grade, p.n_curve, p.n_obj, p.n_station, p.n_geo, p.n_str);

    for (k = 0; k < RT_SPD_NCLASS; k++) { maxk[k] = 0; mink[k] = 999; }
    for (i = 0; i < p.n_speed; i++)
        for (k = 0; k < RT_SPD_NCLASS; k++) {
            int v = p.speed[i].kmh[k];
            if (v > maxk[k]) maxk[k] = v;
            if (v > 0 && v < mink[k]) mink[k] = v;
        }
    printf("   limits km/h (min..max):");
    for (k = 0; k < RT_SPD_NCLASS; k++)
        if (maxk[k] > 0) printf(" %s %d..%d", g_cls_names[k], mink[k], maxk[k]);
    printf("\n");

    {
        float zmin = 1e9f, zmax = -1e9f, gmin = 1e9f, gmax = -1e9f;
        s32 rmin = 0x7fffffff;
        for (i = 0; i < p.n_grade; i++) {
            float z = p.grade[i].z_mm / 1000.0f, g = p.grade[i].permille_x10 / 10.0f;
            if (z < zmin) zmin = z;
            if (z > zmax) zmax = z;
            if (g < gmin) gmin = g;
            if (g > gmax) gmax = g;
        }
        for (i = 0; i < p.n_curve; i++) {
            s32 rr = p.curve[i].radius_m < 0 ? -p.curve[i].radius_m : p.curve[i].radius_m;
            if (rr > 0 && rr < rmin) rmin = rr;
        }
        printf("   height %.1f..%.1f m, gradient %.1f..%.1f permille, min curve radius %d m\n",
               zmin, zmax, gmin, gmax, (int)rmin);
        /* T15: no gradient spikes, and the rows are continuous (each z_mm = the previous row's end height) */
        if (gmin < -40.0f || gmax > 40.0f) { printf("   FAIL gradient beyond +-40 permille\n"); fails++; }
        for (i = 1; i < p.n_grade; i++) {
            double zend = p.grade[i - 1].z_mm + (double)(p.grade[i].s - p.grade[i - 1].s) * p.grade[i - 1].permille_x10 / 10000.0;
            if (fabs(zend - p.grade[i].z_mm) > 5.0) {
                printf("   FAIL height step %.0f mm at s=%.3f km\n", zend - p.grade[i].z_mm, p.grade[i].s / 1e6); fails++;
                break;
            }
        }
    }

    memset(counts, 0, sizeof(counts));
    for (i = 0; i < p.n_obj; i++) {
        const RtObject *o = &p.obj[i];
        counts[o->type]++;
        if (o->flags & RT_OBJF_GENERATED) ngen++;
        if (o->flags & RT_OBJF_BACKSIDE) nback++;
        if (o->flags & RT_OBJF_ASPECTS_OSM) nosm++;
        if (o->flags & RT_OBJF_OTHER_TRACK) nother++;
        if (i > 0 && o->s < p.obj[i - 1].s) { printf("   FAIL objects not sorted at %u\n", i); fails++; }
    }
    printf("   objects by type:");
    for (k = 1; k < RT_OBJ_TYPE_COUNT; k++) if (counts[k]) printf(" %s=%u", g_type_names[k], counts[k]);
    printf("\n   flags: generated=%u backside=%u aspects_from_osm=%u other_track=%u\n", ngen, nback, nosm, nother);

    if (p.n_station > 0) {
        printf("   stations: ");
        for (i = 0; i < p.n_station; i++)
            printf("%s%s@%.2f", i ? ", " : "", sname(&p, p.station[i].code), p.station[i].s_ref / 1e6);
        printf("\n   first station %s (%s), last %s (%s)\n",
               sname(&p, p.station[0].name), sname(&p, p.station[0].code),
               sname(&p, p.station[p.n_station - 1].name), sname(&p, p.station[p.n_station - 1].code));
    } else { printf("   FAIL no stations\n"); fails++; }

    /* geometry continuity: consecutive geo points must be about as far apart in x/y as in s */
    {
        float worst = 0.0f;
        u32 wi = 0;
        for (i = 1; i < p.n_geo; i++) {
            float dx = p.geo[i].x - p.geo[i - 1].x, dy = p.geo[i].y - p.geo[i - 1].y;
            float d2 = dx * dx + dy * dy, ds = (p.geo[i].s - p.geo[i - 1].s) / 1000.0f;
            if (d2 > (ds + 1.0f) * (ds + 1.0f)) {           /* jump: xy distance longer than s distance */
                float ex = d2 - ds * ds;
                if (ex > worst) { worst = ex; wi = i; }
            }
        }
        if (worst > 0.0f) { printf("   FAIL geometry jump near s=%.3f km\n", p.geo[wi].s / 1e6); fails++; }
        else printf("   geometry continuous (%u pts)\n", p.n_geo);
    }
    if (p.n_geo && (p.geo[0].s != 0 || p.geo[p.n_geo - 1].s != p.length_mm)) {
        printf("   FAIL geo does not span 0..length\n"); fails++;
    }
    /* T12 neighbouring tracks (v2): counts per kind, continuity, near the path */
    if (rd_version(buf) >= 2 && p.n_vtrack == 0) { printf("   FAIL v2 file without VTRK\n"); fails++; }
    if (p.n_vtrack) {
        float km[3] = { 0.0f, 0.0f, 0.0f }, maxstep = 0.0f, maxfar = 0.0f;
        u32 nk[3] = { 0, 0, 0 }, nel = 0, nlink = 0, npath = 0, ndead = 0, last_end = 0, j, q;
        for (i = 0; i < p.n_vtrack; i++) {
            const RtVisTrack *t = &p.vtrack[i];
            const RtVisPoint *v = p.vpt + t->first_pt;
            nk[t->kind]++;
            if (t->electrified) nel++;
            if (t->flags & (RT_VTRKF_START_LINK | RT_VTRKF_END_LINK)) nlink++;
            if (t->flags & (RT_VTRKF_START_PATH | RT_VTRKF_END_PATH)) npath++;
            if (t->flags & (RT_VTRKF_START_DEAD | RT_VTRKF_END_DEAD)) ndead++;
            if (t->first_pt + t->n_pt > last_end) last_end = t->first_pt + t->n_pt;
            for (j = 1; j < t->n_pt; j++) {
                float dx = v[j].x - v[j - 1].x, dy = v[j].y - v[j - 1].y, d = (float)sqrt(dx * dx + dy * dy);
                km[t->kind] += d / 1000.0f;
                if (d > maxstep) maxstep = d;
            }
            /* first, middle and last point: within the 60 m corridor of the path (brute force over GEOP) */
            for (q = 0; q < 3; q++) {
                const RtVisPoint *w = v + (q == 0 ? 0 : (q == 1 ? t->n_pt / 2 : t->n_pt - 1));
                float best = 1e30f;
                for (j = 0; j < p.n_geo; j++) {
                    float dx = w->x - p.geo[j].x, dy = w->y - p.geo[j].y, d2 = dx * dx + dy * dy;
                    if (d2 < best) best = d2;
                }
                best = (float)sqrt(best);
                if (best > maxfar) maxfar = best;
            }
            /* a PATH end lies on our line: within 1.5 m of the nearest GEOP chord end (points 5 m apart) */
            if (t->flags & RT_VTRKF_START_PATH || t->flags & RT_VTRKF_END_PATH) {
                const RtVisPoint *w = (t->flags & RT_VTRKF_START_PATH) ? v : v + t->n_pt - 1;
                float best = 1e30f;
                for (j = 0; j < p.n_geo; j++) {
                    float dx = w->x - p.geo[j].x, dy = w->y - p.geo[j].y, d2 = dx * dx + dy * dy;
                    if (d2 < best) best = d2;
                }
                if (best > 3.6f * 3.6f) {
                    printf("   FAIL vtrk %u: path end %.1f m from the path\n", i, (double)sqrt(best)); fails++;
                }
            }
        }
        printf("   vtrk: %u tracks (main %u %.1f km, side %u %.1f km, yard %u %.1f km), %u points, %u electrified, "
               "%u linked (%u to our path), %u with a dead end; max point step %.1f m, max distance from the path %.1f m\n",
               p.n_vtrack, nk[0], km[0], nk[1], km[1], nk[2], km[2], p.n_vpt, nel, nlink, npath, ndead, maxstep, maxfar);
        if (last_end != p.n_vpt) { printf("   FAIL vtrk points not all used (%u of %u)\n", last_end, p.n_vpt); fails++; }
        if (maxstep > 25.0f) { printf("   FAIL vtrk point step %.1f m > 25 m\n", maxstep); fails++; }
        if (maxfar > 62.0f) { printf("   FAIL vtrk point %.1f m from the path (corridor 60 m)\n", maxfar); fails++; }
    }
    /* T15 lane (v3): grid, laterals, and the lane lies on a drawn VTRK centreline (sampled) */
    if (rd_version(buf) >= 3 && p.n_lane == 0) { printf("   FAIL v3 file without LANE\n"); fails++; }
    if (p.n_lane) {
        u32 nleft = 0, runs = 0, j, nchk = 0;
        float maxlat = 0.0f, maxdz = 0.0f, worst = 0.0f;
        s32 worst_s = 0;
        for (i = 0; i < p.n_lane; i++) {
            const RtLaneSample *l = &p.lane[i];
            float la = l->lateral_mm / 1000.0f, dz = l->dz_mm / 1000.0f;
            if (l->s % RT_LANE_STEP_MM != 0) { printf("   FAIL lane sample %u off the 20 m grid (s=%d)\n", i, (int)l->s); fails++; break; }
            if (la > 0.0f) nleft++;
            if (fabs(la) > maxlat) maxlat = (float)fabs(la);
            if (fabs(dz) > maxdz) maxdz = (float)fabs(dz);
            if (fabs(la) < 1.0f || fabs(la) > 62.0f) { printf("   FAIL lane lateral %.2f m at s=%d\n", (double)la, (int)l->s); fails++; break; }
            if (i == 0 || l->s - p.lane[i - 1].s > RT_LANE_STEP_MM) runs++;
        }
        /* every 25th sample: the point (GEOP at s + lateral along the left normal) lies on a VTRK segment */
        for (i = 0; i < p.n_lane && p.n_vtrack; i += 25) {
            const RtLaneSample *l = &p.lane[i];
            float x, y, z, h, px, py, best = 1e30f;
            rt_test_geo(&p, l->s, &x, &y, &z, &h);
            px = x - (float)sin(h) * (l->lateral_mm / 1000.0f);
            py = y + (float)cos(h) * (l->lateral_mm / 1000.0f);
            for (j = 0; j < p.n_vtrack; j++) {
                const RtVisTrack *t = &p.vtrack[j];
                const RtVisPoint *v = p.vpt + t->first_pt;
                u32 q;
                for (q = 0; q + 1 < t->n_pt; q++) {
                    float ax = v[q].x, ay = v[q].y, dx = v[q + 1].x - ax, dy = v[q + 1].y - ay;
                    float L2 = dx * dx + dy * dy, tt, ex, ey, d2;
                    if (fabs(px - ax) > 40.0f || fabs(py - ay) > 40.0f) continue;
                    tt = L2 > 0.0f ? ((px - ax) * dx + (py - ay) * dy) / L2 : 0.0f;
                    if (tt < 0.0f) tt = 0.0f;
                    if (tt > 1.0f) tt = 1.0f;
                    ex = px - ax - tt * dx; ey = py - ay - tt * dy;
                    d2 = ex * ex + ey * ey;
                    if (d2 < best) best = d2;
                }
            }
            best = (float)sqrt(best);
            nchk++;
            if (best > worst) { worst = best; worst_s = l->s; }
        }
        printf("   lane: %u samples (%.1f km, %u runs), %u left / %u right, max |lateral| %.2f m, max |dz| %.2f m; "
               "%u checked on a VTRK line: max %.2f m off (s=%.3f km)\n", p.n_lane, p.n_lane * 0.02, runs, nleft,
               p.n_lane - nleft, (double)maxlat, (double)maxdz, nchk, (double)worst, worst_s / 1e6);
        if (worst > 0.5f) { printf("   FAIL lane %.2f m from the drawn track\n", (double)worst); fails++; }
    }
    /* first few signals for eyeballing */
    {
        int shown = 0;
        printf("   first signals:");
        for (i = 0; i < p.n_obj && shown < 6; i++) {
            const RtObject *o = &p.obj[i];
            if (o->type >= RT_OBJ_SIG_MAIN && o->type <= RT_OBJ_SIG_BLOCK && !(o->flags & (RT_OBJF_BACKSIDE | RT_OBJF_OTHER_TRACK))) {
                printf(" %s@%.3f(%s,asp %02x)", sname(&p, o->name), o->s / 1e6, g_type_names[o->type], o->aspects);
                shown++;
            }
        }
        printf("\n");
    }
    free(buf);
    return fails;
}

static void fmt_time(s32 t, char *b)
{
    if (t < 0) { strcpy(b, "--:--:--"); return; }
    {
        int h = (int)(t / 3600), m = (int)(t / 60 % 60), s = (int)(t % 60);
        b[0] = (char)('0' + h / 10 % 10); b[1] = (char)('0' + h % 10); b[2] = ':';
        b[3] = (char)('0' + m / 10);      b[4] = (char)('0' + m % 10); b[5] = ':';
        b[6] = (char)('0' + s / 10);      b[7] = (char)('0' + s % 10); b[8] = 0;
    }
}

static int test_svc(const char *path, RtArena *a)
{
    u32 size = 0, i;
    u8 *buf = read_file(path, &size);
    RtService s;
    int r;
    char t1[16], t2[16];
    if (!buf) { printf("%s: cannot read\n", path); return 1; }
    r = rt_svc_load((const char *)buf, size, a, &s);
    if (r != RT_LOAD_OK) { printf("%s: rt_svc_load failed: %d (%s)\n", path, r, rt_load_errstr(r)); free(buf); return 1; }
    fmt_time(s.start_time, t1);
    printf("== %s: %s train %s %s on %s, consist %s (%s, %d m), path %s\n", path, s.id, s.kind, s.train, s.date,
           s.consist, s.composition, (int)s.len_m, s.path);
    printf("   start s=%.3f km at %s, end s=%.3f km, %u stops, %u ghost trains\n",
           s.start_s / 1e6, t1, s.end_s / 1e6, s.n_stop, s.n_ghost);
    for (i = 0; i < s.n_stop; i++) {
        const RtSvcStop *st = &s.stop[i];
        if (st->kind == RT_STOP_PASS) continue;
        fmt_time(st->arr, t1);
        fmt_time(st->dep, t2);
        printf("   stop %-4s %-12s track %-3s stop at %.3f km (platform %.3f..%.3f, side %d) arr %s dep %s\n",
               st->code, st->name, st->track, st->s_stop / 1e6, st->plat_s0 / 1e6, st->plat_s1 / 1e6, st->side, t1, t2);
    }
    for (i = 0; i < s.n_ghost && i < 4; i++) {
        const RtSvcGhost *g = &s.ghost[i];
        fmt_time(g->n_pt ? (g->pt[0].dep >= 0 ? g->pt[0].dep : g->pt[0].arr) : -1, t1);
        printf("   ghost %-6s %-4s %3d m, on path %.2f..%.2f km, %u pts, first at %s\n", g->train, g->kind,
               (int)g->len_m, g->enter_s / 1e6, g->exit_s / 1e6, g->n_pt, t1);
    }
    if (s.n_ghost > 4) printf("   ... %u more ghosts\n", s.n_ghost - 4);
    /* T15 traffic */
    {
        u32 npt = 0, k;
        int fails = 0;
        for (i = 0; i < s.n_oncoming; i++) {
            const RtSvcOncoming *o = &s.oncoming[i];
            npt += o->n_pt;
            if (o->n_pt < 2 || !o->models[0]) { printf("   FAIL oncoming %s: %u points\n", o->train, o->n_pt); fails++; }
            for (k = 1; k < o->n_pt; k++)
                if (o->pt[k].t <= o->pt[k - 1].t || o->pt[k].s > o->pt[k - 1].s) {
                    printf("   FAIL oncoming %s point %u not monotone\n", o->train, k); fails++; break;
                }
        }
        for (i = 0; i < s.n_parked; i++)
            if ((s.parked[i].dir != 1 && s.parked[i].dir != -1) || !s.parked[i].models[0]) {
                printf("   FAIL parked %u\n", i); fails++;
            }
        printf("   line '%s'; traffic: %u oncoming trains (%u points), %u parked consists\n", s.line, s.n_oncoming, npt,
               s.n_parked);
        for (i = 0; i < s.n_oncoming && i < 3; i++) {
            const RtSvcOncoming *o = &s.oncoming[i];
            fmt_time(o->pt[0].t, t1);
            fmt_time(o->pt[o->n_pt - 1].t, t2);
            printf("   oncoming %-5s %-3s %3d m %-28s %s %.2f km -> %s %.2f km (%u pts)\n", o->train, o->kind,
                   (int)o->len_m, o->models, t1, o->pt[0].s / 1e6, t2, o->pt[o->n_pt - 1].s / 1e6, o->n_pt);
        }
        for (i = 0; i < s.n_parked && i < 3; i++)
            printf("   parked %-26s front %.3f km lateral %+.2f m dir %+d\n", s.parked[i].models,
                   s.parked[i].s_front / 1e6, s.parked[i].lateral_mm / 1000.0, (int)s.parked[i].dir);
        free(buf);
        return fails;
    }
}

int main(int argc, char **argv)
{
    static u8 mem[8 * 1024 * 1024];
    RtArena a;
    int i, fails = 0;
    if (argc < 2) { printf("usage: test_pathload file.rrp|file.svc ...\n"); return 2; }
    for (i = 1; i < argc; i++) {
        size_t n = strlen(argv[i]);
        a.base = mem; a.size = sizeof(mem); a.used = 0;
        if (n > 4 && strcmp(argv[i] + n - 4, ".svc") == 0) fails += test_svc(argv[i], &a);
        else fails += test_rrp(argv[i], &a);
    }
    /* T12: version 1 accepted, 3 rejected; VTRK without VTPT rejected (patched copies of the first .rrp) */
    for (i = 1; i < argc; i++) {
        size_t n = strlen(argv[i]);
        u32 size = 0, k, nsec;
        u8 *buf;
        RtPath p;
        int r1, r3, rs;
        if (n > 4 && strcmp(argv[i] + n - 4, ".svc") == 0) continue;
        buf = read_file(argv[i], &size);
        if (!buf || size < 16 || rd_version(buf) < 2) { free(buf); continue; }
        a.base = mem; a.size = sizeof(mem); a.used = 0;
        buf[4] = 1;
        r1 = rt_path_load(buf, size, &a, &p);
        if (r1 != RT_LOAD_OK || p.n_vtrack == 0) { printf("FAIL version 1 header not accepted (%d)\n", r1); fails++; }
        buf[4] = 2;
        a.used = 0;
        r3 = rt_path_load(buf, size, &a, &p);
        if (r3 != RT_LOAD_OK) { printf("FAIL version 2 header not accepted (%d)\n", r3); fails++; }
        buf[4] = (u8)(RT_PATH_VERSION + 1);
        a.used = 0;
        r3 = rt_path_load(buf, size, &a, &p);
        if (r3 != RT_LOAD_VERSION) { printf("FAIL version %d not rejected (%d)\n", RT_PATH_VERSION + 1, r3); fails++; }
        buf[4] = (u8)RT_PATH_VERSION;
        nsec = (u32)buf[12] | ((u32)buf[13] << 8);
        for (k = 0; k < nsec; k++) {
            u8 *e = buf + 16 + k * 16;
            if (memcmp(e, "VTPT", 4) == 0) memcpy(e, "XXXX", 4);
        }
        a.used = 0;
        rs = rt_path_load(buf, size, &a, &p);
        if (rs != RT_LOAD_SECTION) { printf("FAIL VTRK without VTPT not rejected (%d)\n", rs); fails++; }
        /* T15: a LANE with a bad element size, then unsorted LANE samples */
        {
            int rl1 = 0, rl2 = 0;
            for (k = 0; k < nsec; k++) {
                u8 *e = buf + 16 + k * 16;
                if (memcmp(e, "XXXX", 4) == 0) memcpy(e, "VTPT", 4);
            }
            for (k = 0; k < nsec; k++) {
                u8 *e = buf + 16 + k * 16;
                if (memcmp(e, "LANE", 4) == 0) {
                    u32 off = (u32)e[4] | ((u32)e[5] << 8) | ((u32)e[6] << 16) | ((u32)e[7] << 24);
                    u8 save[12];
                    e[8]--;                                   /* bytes != count * 12 */
                    a.used = 0;
                    rl1 = rt_path_load(buf, size, &a, &p);
                    e[8]++;
                    memcpy(save, buf + off, 12);
                    memcpy(buf + off, buf + off + 12, 12);    /* sample 0 := sample 1: not strictly increasing */
                    a.used = 0;
                    rl2 = rt_path_load(buf, size, &a, &p);
                    memcpy(buf + off, save, 12);
                }
            }
            a.used = 0;
            r3 = rt_path_load(buf, size, &a, &p);
            if (rl1 != RT_LOAD_SECTION || rl2 != RT_LOAD_DATA || r3 != RT_LOAD_OK) {
                printf("FAIL LANE checks: bad size %d, unsorted %d, restored %d\n", rl1, rl2, r3); fails++;
            }
            printf("T15 LANE checks: bad size %d, unsorted %d, restored %d (n_lane %u)\n", rl1, rl2, r3, p.n_lane);
        }
        printf("T12 version/section checks on %s: v1 %d, v2 ok, v%d rejected, VTRK-only %d\n", argv[i], r1,
               RT_PATH_VERSION + 1, rs);
        free(buf);
        break;
    }
    /* T15: .svc traffic lines: good, then malformed / inconsistent ones */
    {
        static const char base[] = "RATA-SVC 1\nid t\npath t.rrp\nstop A 0 0 0 0 - - - 10:00:00 C A\n"
                                   "stop B 9 9 0 0 - - 10:10:00 - C B\n";
        static const char *cases[][2] = {
            { "line K\noncoming 1 IC 178 sr2+ed+edo | 10:00:00 5000 | 10:01:00 4000 | 10:01:30 4000\n"
              "parked sm5x2 100 -4000 +1\nparked sm4 200 4000 -1\n", "ok" },
            { "oncoming 1 IC 178 sr2 | 10:00:00 5000\n", "syntax" },                       /* one point */
            { "oncoming 1 IC 178 sr2 | 10:00:00 5000 | 10:01:00\n", "syntax" },            /* half a point */
            { "oncoming 1 IC 178 sr2 | 10:00:00 5000 / 10:01:00 4000\n", "syntax" },       /* separator */
            { "oncoming 1 IC 178 sr2 | 10:00:00 5000 | 10:01:00 6000\n", "data" },         /* s increases */
            { "oncoming 1 IC 178 sr2 | 10:00:00 5000 | 10:00:00 4000\n", "data" },         /* time not increasing */
            { "parked sm5 100 0 0\n", "data" },                                             /* dir 0 */
            { "parked sm5 100 0\n", "syntax" },
        };
        static char text[4096];
        u32 c;
        for (c = 0; c < sizeof(cases) / sizeof(cases[0]); c++) {
            RtService s;
            int r, want;
            strcpy(text, base);
            strcat(text, cases[c][0]);
            a.base = mem; a.size = sizeof(mem); a.used = 0;
            r = rt_svc_load(text, (u32)strlen(text), &a, &s);
            want = strcmp(cases[c][1], "ok") == 0 ? RT_LOAD_OK : strcmp(cases[c][1], "data") == 0 ? RT_LOAD_DATA
                                                                                                 : RT_LOAD_SYNTAX;
            if (r != want) { printf("FAIL svc traffic case %u: %d, want %d\n", c, r, want); fails++; }
            if (c == 0 && r == RT_LOAD_OK &&
                (s.n_oncoming != 1 || s.oncoming[0].n_pt != 3 || s.oncoming[0].pt[2].t != 36090 ||
                 s.oncoming[0].pt[1].s != 4000 || strcmp(s.oncoming[0].models, "sr2+ed+edo") != 0 || s.n_parked != 2 ||
                 s.parked[0].dir != 1 || s.parked[1].lateral_mm != 4000 || strcmp(s.line, "K") != 0)) {
                printf("FAIL svc traffic case 0 values\n"); fails++;
            }
        }
        /* a file without traffic lines: counts 0 */
        {
            RtService s;
            a.used = 0;
            if (rt_svc_load(base, (u32)strlen(base), &a, &s) != RT_LOAD_OK || s.n_oncoming || s.n_parked || s.oncoming ||
                s.parked) { printf("FAIL svc without traffic\n"); fails++; }
        }
        printf("T15 svc traffic parser checks done\n");
    }
    /* negative tests: bad magic, truncated */
    {
        u8 junk[64];
        RtPath p;
        RtService s;
        memset(junk, 0, sizeof(junk));
        a.base = mem; a.size = sizeof(mem); a.used = 0;
        if (rt_path_load(junk, sizeof(junk), &a, &p) != RT_LOAD_BADMAGIC) { printf("FAIL bad magic not detected\n"); fails++; }
        if (rt_svc_load("hello\n", 6, &a, &s) != RT_LOAD_BADMAGIC) { printf("FAIL svc bad magic not detected\n"); fails++; }
    }
    printf(fails ? "FAILED (%d)\n" : "all ok\n", fails);
    return fails ? 1 : 0;
}
