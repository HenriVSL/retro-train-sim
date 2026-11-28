/* scene_gal.inl - T14: the rolling-stock gallery (main menu "Trains / Junat"). Included by scene.cpp: it uses the
   scene's batches and the model code (mdl_draw, lamps) without a driving session. gallery_open(quality) loads the art
   and the lo or hi model set (the lo/hi toggle reopens it), gallery_draw puts one vehicle or consist on a turntable
   (a straight piece of track on a grey disc) in a screen rectangle; the consist lies along the track, centred, the
   camera looks at it from a fixed spot while the turntable turns. gallery_close frees everything and restores
   [video] quality (the next session reloads its own set). Texts: Latin-1 (the UI fonts). */

typedef struct GalItem { const char *name, *fi, *en, *models; } GalItem;
static const GalItem kGal[] = {
    { "Sr2", "Sr2-s" "\xE4" "hk" "\xF6" "veturi",
      "Electric locomotive (SLM/ABB, 1995-2003, 46 built): 6.1 MW, 210 km/h. Hauls the InterCity trains.", "sr2" },
    { "Sr3", "Sr3-s" "\xE4" "hk" "\xF6" "veturi (Vectron)",
      "Siemens Vectron electric locomotive, in service from 2017: 6.4 MW, 200 km/h. Mostly freight.", "sr3" },
    { "Dr16", "Dr16-dieselveturi",
      "Diesel-electric locomotive (Valmet / Str" "\xF6" "mberg, 1985-1992) for freight and shunting.", "dr16" },
    { "Ed", "Ed-kaksikerrosvaunu",
      "InterCity double-deck coach (Transtech, from 1998), 200 km/h. Eds, ERd, CEd and Edfs look alike.", "ed" },
    { "Edo", "Edo-ohjausvaunu",
      "Double-deck driving trailer: the driver sits here and the loco at the rear pushes (push-pull).", "edo" },
    { "Sm5 Flirt", "Sm5-l" "\xE4" "hijuna",
      "Stadler FLIRT commuter unit of the Helsinki region (HSL), from 2009: 4 cars, 75 m, 160 km/h.", "sm5" },
    { "Sm4", "Sm4-l" "\xE4" "hijuna",
      "Regional and commuter unit (CAF / Transtech, 1999-2005): 2 cars, 54 m, 160 km/h.", "sm4" },
    { "Sm3 Pendolino", "Sm3 Pendolino",
      "Tilting high-speed train (Fiat / Alstom, 1995-2006): 6 cars, 159 m, 220 km/h.", "sm3" },
    { "Covered wagon", "Umpivaunu",
      "Covered goods wagon for paper, packaged and general goods.", "wagon_box" },
    { "Tank wagon", "S" "\xE4" "ili" "\xF6" "vaunu",
      "Tank wagon for oil products and chemicals (orange hazard plate).", "wagon_tank" },
    { "Log wagon", "Puutavaravaunu",
      "Stake wagon loaded with pulpwood for the paper mills.", "wagon_log" },
    { "Open wagon", "Avovaunu",
      "Open wagon (gondola) with crushed stone.", "wagon_open" },
    { "InterCity train", "InterCity-juna",
      "Sr2 + double-deck coaches with an Edo cab car at the rear: like IC 93 and IC 183.", "sr2+ed+ed+ed+ed+edo" },
    { "Push-pull InterCity", "IC, ohjausvaunu edess" "\xE4" "",
      "The Edo cab car leads and the Sr2 at the rear pushes: like IC 142 to Helsinki.", "edo+ed+ed+ed+ed+sr2" },
    { "Sm5 x 2", "Sm5, kaksi yksikk" "\xF6" "\xE4" "",
      "Two Sm5 units coupled: a 150 m commuter train (lines R and D).", "sm5x2" },
    { "Sm4 x 2", "Sm4, kaksi yksikk" "\xF6" "\xE4" "",
      "Two Sm4 units coupled: a 109 m regional train.", "sm4x2" },
    { "Freight train", "Tavarajuna",
      "Dr16 with covered, tank, log and open wagons.", "dr16+wagon_box+wagon_box+wagon_tank+wagon_tank+wagon_log+wagon_log+wagon_open+wagon_open" },
};
static GCons s_galGc[sizeof(kGal) / sizeof(kGal[0])];
static int   s_galOpen, s_galSavedQ, s_galStage;
static int   s_galTris, s_galEarly;              /* T20: last gallery_draw (gallery_stats) */

/* 1 = A4's menu_gallery.bmp backdrop is drawn behind (its own turntable): no disc, camera ~15 deg down to match the
   painted ellipse (ART_MENU_GALLERY_STAGE_RY / RX = 0.26) */
void gallery_set_stage(int backdrop) { s_galStage = backdrop; }

int gallery_count(void) { return (int)(sizeof(kGal) / sizeof(kGal[0])); }

int gallery_open(int quality)
{
    int i;
    if (s_galOpen) gallery_close();
    s_galSavedQ = g_quality;
    g_quality = quality ? 1 : 0;
    scene_free();
    cfg_read();
    load_art();
    models_init();
    for (i = 0; i < gallery_count(); i++) gc_from_models(&s_galGc[i], kGal[i].models);
    s_galOpen = 1;
    log_printf(LOG_INFO, "gallery: open items=%d quality=%s models_ok=%d materials=%d tex_kb=%d", gallery_count(),
               g_quality ? "high" : "low", s_mdOk, s_nmat, r_tex_kb());
    return s_mdOk;
}

void gallery_close(void)
{
    if (!s_galOpen) return;
    scene_free();
    g_quality = s_galSavedQ;
    s_galOpen = 0;
}

void gallery_info(int item, const char **name, const char **fi, const char **en, float *len_m, int *tris)
{
    const GCons *c;
    int j, t = 0;
    if (item < 0 || item >= gallery_count()) item = 0;
    c = &s_galGc[item];
    if (name) *name = kGal[item].name;
    if (fi) *fi = kGal[item].fi;
    if (en) *en = kGal[item].en;
    if (len_m) *len_m = (float)gc_len_mm(c) * 0.001f;
    for (j = 0; j < c->n; j++) if (s_md[c->md[j]].ok) t += mesh_lod_tris(&s_md[c->md[j]].m, 0);
    if (tris) *tris = t;
}

/* turntable: the consist centred on the origin along local +Z, turned by `angle` about Y; camera fixed */
void gallery_draw(int item, float angle, float zoom, float x, float y, float w, float h)
{
    const GCons *c;
    Vec3 eye, at, dir, fw, rg;
    Mat4 view, proj;
    float Lt, pos, D, fovY, aspect, ca, sa;
    int j, b, o, ef0, px = e_ftoi(x), py = e_ftoi(y), pw = e_ftoi(w), ph = e_ftoi(h);
    if (!s_galOpen || !s_mdOk || pw < 16 || ph < 16) return;
    if (item < 0 || item >= gallery_count()) item = 0;
    c = &s_galGc[item];
    Lt = (float)gc_len_mm(c) * 0.001f;
    D = (Lt * 0.48f + 13.0f) * zoom;
    eye = s_galStage ? v3(D * 0.81f, D * 0.26f + 1.0f, -D * 0.53f) : v3(D * 0.80f, D * 0.36f + 2.0f, -D * 0.52f);
    at = v3(0.0f, 0.6f, 0.0f);
    dir = v3_norm(v3_sub(at, eye));
    m4_look_lh(&view, vup(0.0f), dir, vup(1.0f));
    s_camR = v3(view.m[0][0], view.m[1][0], view.m[2][0]);
    s_camU = v3(view.m[0][1], view.m[1][1], view.m[2][1]);
    s_camF = v3(view.m[0][2], view.m[1][2], view.m[2][2]);
    aspect = (float)pw / (float)ph;
    fovY = E_DEG2RAD(34.0f);
    m4_persp_lh(&proj, fovY, aspect, 0.5f, D * 4.0f + 400.0f);
    s_tanY = (float)tan(fovY * 0.5f);
    s_tanX = s_tanY * aspect;
    s_kx = (float)sqrt(1.0f + s_tanX * s_tanX);
    s_ky = (float)sqrt(1.0f + s_tanY * s_tanY);
    s_farZ = D * 4.0f + 400.0f;
    s_lodScale = 1.0f;
    s_tris = s_qtris = s_mdTris = 0;
    s_noZDone = 1;                                   /* no ground pass here: Z batches flush whenever full */
    s_eye = eye;
    /* T20: the render state goes first. With the A5 hi models a consist overfills a batch (4 Ed LOD0 = 12.8k
       vertices of one atlas vs BATCH_V 6000), and flush_full() draws that batch at once, mid-append: it used to run
       with the previous frame's full-screen viewport (restored at the end) instead of the stage rectangle, so those
       cars came out stretched and shifted up ("models float in the air at weird angles"). */
    r_set_viewport(px, py, pw, ph);
    r_set_proj(&proj);
    r_set_view(&view);
    r_set_world(NULL);
    r_set_fog(0, 0, 0.0f, 1.0f);
    ef0 = s_earlyFlushes;
    ca = (float)cos(angle);
    sa = (float)sin(angle);
    fw = v3(sa, 0.0f, ca);                          /* local +Z after the turn */
    rg = v3(ca, 0.0f, -sa);
    {   /* turntable disc + a track piece (rails, ballast) */
        float R = Lt * 0.5f + 7.0f, a0, a1;
        int k, N = 28;
        Vec3 cc = v3_sub(v3(0.0f, -0.66f, 0.0f), eye);
        for (k = 0; k < N && !s_galStage; k++) {
            a0 = (float)k * 2.0f * E_PI / (float)N;
            a1 = (float)(k + 1) * 2.0f * E_PI / (float)N;
            tri(M_FLAT, cc, v3_add(cc, v3((float)cos(a0) * R, 0.0f, (float)sin(a0) * R)),
                v3_add(cc, v3((float)cos(a1) * R, 0.0f, (float)sin(a1) * R)), (k & 1) ? 0xFF4A4C50 : 0xFF525458);
        }
        for (k = 0; k < 3; k++) {
            float half = Lt * 0.5f + 5.0f, lat = k == 0 ? 0.0f : (k == 1 ? -0.7975f : 0.7975f), wd = k == 0 ? 2.4f : 0.036f;
            float yy = k == 0 ? -0.2f : 0.0f;
            Vec3 a = v3_sub(v3_add(v3_scale(fw, -half), v3_add(v3_scale(rg, lat), vup(yy))), eye);
            Vec3 bb = v3_sub(v3_add(v3_scale(fw, half), v3_add(v3_scale(rg, lat), vup(yy))), eye);
            quad(k == 0 ? M_BALLAST : M_RAILHEAD, v3_sub(a, v3_scale(rg, wd)), v3_add(a, v3_scale(rg, wd)),
                 v3_add(bb, v3_scale(rg, wd)), v3_sub(bb, v3_scale(rg, wd)), 0xFFFFFFFF, 0.0f, 0.0f, 1.0f, half * 2.0f / 2.4f);
        }
    }
    pos = Lt * 0.5f;                                 /* front of vehicle j's slot along local Z */
    for (j = 0; j < c->n; j++) {
        int id = c->md[j], rev = c->rev[j];
        Mdl *M = &s_md[id];
        float L = M->ok ? M->len : 20.0f, z0;
        Vec3 org, f;
        Mat4 xf;
        if (!M->ok) { pos -= L; continue; }
        z0 = rev ? pos : pos - L;                    /* model origin (z = 0): rear, or the front when turned */
        f = rev ? v3_scale(fw, -1.0f) : fw;
        org = v3_sub(v3_scale(fw, z0), eye);
        xf_make(&xf, org, f);
        mdl_append(id, &xf, mesh_lod(&M->m, v3_len(m4_mul_point(&xf, M->ctr)), 1.0f));
        if (j == 0) ghost_lamps(id, &xf, 1, rev);
        if (j == c->n - 1) ghost_lamps(id, &xf, 0, rev);
        if (is_sm5_joint_next(c, j) && md_ok(MD_SM5_BOGIE)) {
            Mat4 bx;
            xf_make(&bx, v3_sub(v3_scale(fw, pos - L), eye), fw);
            mdl_append(MD_SM5_BOGIE, &bx, mesh_lod(&s_md[MD_SM5_BOGIE].m, v3_len(m4_mul_point(&bx, s_md[MD_SM5_BOGIE].ctr)), 1.0f));
        }
        pos -= L;
    }
    for (o = 0; o < O_COUNT; o++)
        for (b = 0; b < s_nmat; b++) if (s_b[b].order == o) flush(b);
    s_galEarly = s_earlyFlushes - ef0;
    s_galTris = s_tris;
    r_set_viewport(0, 0, g_scrW, g_scrH);
}

void gallery_stats(int *tris, int *earlyFlushes)
{
    if (tris) *tris = s_galTris;
    if (earlyFlushes) *earlyFlushes = s_galEarly;
}
