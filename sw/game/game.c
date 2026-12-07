/*
 * game.c -- PENEMBAK LUAR ANGKASA MINI  ("SPACE SHOOTER")
 *
 * Pesawat biru (pemain) terbang dari kiri ke kanan layar, musuh (pesawat merah
 * dan kuning) muncul acak dari kanan dan bergerak ke kiri.
 *
 * KONTROL
 *   Panah / W A S D : gerak atas, bawah, kiri, kanan
 *   Spasi           : tembak (tahan = tembak terus, maks. 3 peluru di layar)
 *   P               : jeda / lanjut
 *   Enter           : mulai / main lagi          Esc : kembali ke menu
 *   (di board: btnU/D/L/R = panah, btnC = Enter + Spasi)
 *
 * ATURAN
 *   - 5 gelombang. Gelombang n berisi (4 + 2n) musuh, makin cepat tiap gelombang.
 *   - Musuh MERAH  : lambat, kuat (3 tembakan), mengikuti tinggi pemain, skor 30.
 *   - Musuh KUNING : cepat, zig-zag (2 tembakan), skor 20.
 *   - Nyawa 5. Nyawa berkurang bila: terkena peluru musuh, menabrak musuh,
 *     atau ada musuh lolos melewati sisi kiri layar.
 *   - Menang bila semua musuh di gelombang 5 hancur; kalah bila nyawa habis.
 *   - Skor tampil di layar VGA dan di 7-segment; LED menunjukkan sisa nyawa.
 *
 * CATATAN TEKNIS (sesuai aturan kit)
 *   - Hanya memakai fungsi dari hal.h  -> jalan di laptop DAN di FPGA.
 *   - Tidak ada fb_clear() per frame: setiap objek digambar ulang dengan tepi
 *     hitam (padding) selebar langkah geraknya, jadi jejak lama otomatis terhapus
 *     dan tidak ada kedip. Objek yang hilang dihapus lewat "daftar hapus".
 *   - Tidak ada perkalian/pembagian dengan variabel di jalur utama (hanya geser
 *     dan konstanta). Posisi musuh memakai fixed-point x16.
 *   - Struktur: game_init / game_input / game_update / game_draw.
 *   - Profil waktu: tahan F1 saat main untuk melihat siklus update/draw (timer hardware).
 */
#include "hal.h"

#define NAMA_KELOMPOK "KELOMPOK 01"      /* ganti sesuai kelompok Anda */

/* ---- Konstanta layar & gameplay ------------------------------------------ */
#define HUD_LINE_Y   8                   /* garis pemisah HUD                 */
#define PLAY_TOP     12                  /* batas atas area main              */
#define MAX_WAVE     5
#define START_LIVES  5

#define PW 17                            /* ukuran sprite pemain              */
#define PH 13
#define PSPEED      2                    /* piksel per frame                  */
#define PBUL_MAX    3
#define PBUL_W      5
#define PBUL_H      2
#define PBUL_SPD    5
#define FIRE_COOL   8                    /* jeda antar tembakan (frame)       */
#define EBUL_MAX    6
#define EBUL_W      4
#define EBUL_H      2
#define EBUL_SPD    2
#define EN_MAX      5                    /* musuh maksimum di layar           */
#define EXP_MAX     4
#define STAR_N      16
#define ERASE_MAX   24
#define INVULN      120                  /* kebal setelah terkena (frame)     */

/* ---- Sprite (1 karakter = 1 piksel, '.' = transparan) -------------------- */
/* Pemain (biru), hidung menghadap kanan */
static const char spr_player[PH][PW + 1] = {
    "..kkkk...........",
    "..kccbk..........",
    "...kccbbk........",
    "...kbbbbbkk......",
    "ffkkbbbbbbbkk....",
    "ffobbbbccccbbkk..",
    "ffobbbbceeeeeewkk",
    "ffobbbbccccbbkk..",
    "ffkkbbbbbbbkk....",
    "...kbbbbbkk......",
    "...kccbbk........",
    "..kccbk..........",
    "..kkkk..........."
};

/* Musuh merah (berat, dua meriam abu-abu), hidung menghadap kiri */
#define RW 15
#define RH 13
static const char spr_red[RH][RW + 1] = {
    "...dGGGGGGGGd..",
    "...dggggggggd..",
    "....drrrrrrd...",
    "..ddrrrpprrrrd.",
    ".drrrRrrpppprrd",
    ".dGrrRRrrmmmrrd",
    "GGGrRRRrmeeemrd",
    ".dGrrRRrrmmmrrd",
    ".drrrRrrpppprrd",
    "..ddrrrpprrrrd.",
    "....drrrrrrd...",
    "...dggggggggd..",
    "...dGGGGGGGGd.."
};

/* Musuh kuning (cepat, sayap delta), hidung menghadap kiri */
#define YW 15
#define YH 11
static const char spr_yel[YH][YW + 1] = {
    "............nyn",
    "...........nyyn",
    "..nGGn....nyYyn",
    ".nGyyynnnnyyyyn",
    "nyyyYYyyyyYYyyn",
    "GGyyyeeYyyyyyon",
    "nyyyYYyyyyYYyyn",
    ".nGyyynnnnyyyyn",
    "..nGGn....nyYyn",
    "...........nyyn",
    "............nyn"
};

/* Tabel jenis musuh: 0 = merah, 1 = kuning */
static const char *const E_SPR[2] = { &spr_red[0][0], &spr_yel[0][0] };
static const int E_W[2]   = { RW, YW };
static const int E_H[2]   = { RH, YH };
static const int E_HP[2]  = { 3, 2 };
static const int E_PTS[2] = { 30, 20 };

/* Palet sprite (karakter -> warna RGB332) */
static uint8_t pal[128];

static void pal_init(void)
{
    pal['k'] = 0x0B;  pal['b'] = 0x2F;  pal['c'] = 0x57;  pal['e'] = 0x1F;
    pal['o'] = 0xF0;  pal['f'] = 0xF4;  pal['w'] = 0xFF;
    pal['g'] = 0x6D;  pal['G'] = 0xB6;
    pal['r'] = 0xE0;  pal['R'] = 0x80;  pal['d'] = 0x60;
    pal['y'] = 0xFC;  pal['Y'] = 0xD0;  pal['n'] = 0x94;
    pal['p'] = 0xA3;  pal['m'] = 0xE3;                 /* ungu dan magenta (musuh merah) */
}

/* ---- Tipe data ------------------------------------------------------------ */
typedef enum {
    ST_MENU,        /* halaman muka */
    ST_PLAY,
    ST_PAUSE,
    ST_GAMEOVER,
    ST_WIN
} state_t;

typedef struct { int on, x, y, fresh; }                              bullet_t;
typedef struct { int on, type, x16, y, hp, flash, shoot_t, ydir, ydir_t; } enemy_t;
typedef struct { int on, x, y, t; }                                  expl_t;
typedef struct { int x, y, ox; uint8_t col, slow; }                  star_t;
typedef struct { int x, y, w, h; }                                   rect_t;

typedef struct {
    state_t state;
    int score, lives, wave, to_spawn, spawn_t, banner_t, st_t;
    int px, py, p_inv, p_cool, p_dirty;
    int in_dx, in_dy, in_fire;               /* niat gerak dari game_input   */
    int need_clear, hud_dirty, shown_score, blink;
    bullet_t pb[PBUL_MAX];
    bullet_t eb[EBUL_MAX];
    enemy_t  en[EN_MAX];
    expl_t   ex[EXP_MAX];
    star_t   star[STAR_N];
    rect_t   er[ERASE_MAX];
    int      n_er;
} game_t;

static int g_hi;                             /* skor tertinggi selama board menyala */

/* ---- Utilitas --------------------------------------------------------------- */
static int hit(int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static void push_erase(game_t *g, int x, int y, int w, int h)
{
    if (g->n_er < ERASE_MAX) {
        rect_t *r = &g->er[g->n_er++];
        r->x = x; r->y = y; r->w = w; r->h = h;
    }
}

static int rnd(int n)                        /* 0..n-1, n <= 256 (tanpa bagi) */
{
    return ((rand16() & 0xFF) * n) >> 8;
}

/* Gambar sprite berwarna; pl/pr/pt/pb = tepi hitam di kiri/kanan/atas/bawah.
 * Piksel '.' ditulis hitam, sehingga posisi lama tertimpa tanpa fb_clear(). */
static void draw_spr(int x, int y, const char *s, int w, int h,
                     int pl, int pr, int pt, int pb, int flash)
{
    int stride = w + 1;
    if (pt) fb_rect(x - pl, y - pt, w + pl + pr, pt, COLOR_BLACK);
    for (int j = 0; j < h; j++, s += stride) {
        int yy = y + j;
        for (int i = -pl; i < w + pr; i++) {
            uint8_t c = COLOR_BLACK;
            if (i >= 0 && i < w && s[i] != '.')
                c = flash ? COLOR_WHITE : pal[(uint8_t)s[i] & 127];
            fb_pixel(x + i, yy, c);
        }
    }
    if (pb) fb_rect(x - pl, y + h, w + pl + pr, pb, COLOR_BLACK);
}

static void ctext(int y, const char *s, uint8_t c, int scale)
{
    fb_text_big((SCREEN_W - fb_text_width(s, scale)) >> 1, y, s, c, scale);
}

static void cnumber(int y, int n, uint8_t c)
{
    int d = 1, t = n;
    while (t >= 10) { t /= 10; d++; }
    fb_number((SCREEN_W - (d * 4 - 1)) >> 1, y, n, c);
}

/* ---- Efek ---------------------------------------------------------------------- */
static void add_exp(game_t *g, int cx, int cy)
{
    for (int i = 0; i < EXP_MAX; i++)
        if (!g->ex[i].on) {
            g->ex[i].on = 1; g->ex[i].x = cx; g->ex[i].y = cy; g->ex[i].t = 0;
            return;
        }
}

static void star_reset(star_t *s, int first)
{
    s->x  = first ? rnd(SCREEN_W) : SCREEN_W - 1;
    s->y  = PLAY_TOP + rnd(100);
    if (first) s->ox = s->x;                 /* bila bukan awal: biarkan ox agar titik lama terhapus */
    s->slow = (uint8_t)(rand16() & 1);
    s->col  = s->slow ? 0x49 : 0x92;
}

/* ---- Inisialisasi ------------------------------------------------------------------ */
static void start_play(game_t *g)
{
    g->state = ST_PLAY;
    g->st_t = 0;
    g->score = 0;  g->shown_score = -1;
    g->lives = START_LIVES;
    g->wave = 1;
    g->to_spawn = 4 + (g->wave << 1);
    g->spawn_t = 30;
    g->banner_t = 100;
    g->px = 10;  g->py = PLAY_TOP + 40;
    g->p_inv = 0; g->p_cool = 0; g->p_dirty = 1;
    g->in_dx = g->in_dy = g->in_fire = 0;
    g->n_er = 0;
    for (int i = 0; i < PBUL_MAX; i++) g->pb[i].on = 0;
    for (int i = 0; i < EBUL_MAX; i++) g->eb[i].on = 0;
    for (int i = 0; i < EN_MAX;   i++) g->en[i].on = 0;
    for (int i = 0; i < EXP_MAX;  i++) g->ex[i].on = 0;
    for (int i = 0; i < STAR_N;   i++) star_reset(&g->star[i], 1);
    g->need_clear = 1;
    g->hud_dirty = 1;
}

static void game_init(game_t *g)
{
    pal_init();
    g->state = ST_MENU;
    g->st_t = 0;
    g->need_clear = 1;
    g->blink = -1;
    g->n_er = 0;
    g->score = 0;
}

static void end_game(game_t *g, state_t st)
{
    g->state = st;
    g->st_t = 0;
    g->need_clear = 1;
    g->blink = -1;
    if (g->score > g_hi) g_hi = g->score;
    led_set(0);
}

/* ---- Masukan ------------------------------------------------------------------------ */
static void game_input(game_t *g)
{
    switch (g->state) {
    case ST_MENU:
        if (key_pressed(KEY_ENTER) || key_pressed(KEY_SPACE)) start_play(g);
        break;

    case ST_PLAY:
        g->in_dx = 0; g->in_dy = 0;
        if (key_down(KEY_LEFT)  || key_down(KEY_A)) g->in_dx -= 1;
        if (key_down(KEY_RIGHT) || key_down(KEY_D)) g->in_dx += 1;
        if (key_down(KEY_UP)    || key_down(KEY_W)) g->in_dy -= 1;
        if (key_down(KEY_DOWN)  || key_down(KEY_S)) g->in_dy += 1;
        g->in_fire = key_down(KEY_SPACE);
        if (key_pressed(KEY_P)) { g->state = ST_PAUSE; g->need_clear = 1; }
        break;

    case ST_PAUSE:
        if (key_pressed(KEY_P) || key_pressed(KEY_ENTER)) {
            g->state = ST_PLAY;
            g->need_clear = 1;               /* gambar ulang seluruh layar   */
            g->hud_dirty = 1;
            g->p_dirty = 1;
        }
        break;

    case ST_GAMEOVER:
    case ST_WIN:
        if (g->st_t > 40) {                  /* cegah lompat tak sengaja     */
            if (key_pressed(KEY_ENTER) || key_pressed(KEY_SPACE)) start_play(g);
            if (key_pressed(KEY_ESC)) { g->state = ST_MENU; g->st_t = 0; g->need_clear = 1; g->blink = -1; }
        }
        break;
    }
}

/* ---- Logika ----------------------------------------------------------------------------- */
static void hurt_player(game_t *g)
{
    if (g->p_inv > 0) return;
    g->lives--;
    g->hud_dirty = 1;
    g->p_inv = INVULN;
    add_exp(g, g->px + (PW >> 1), g->py + (PH >> 1));
    if (g->lives <= 0) end_game(g, ST_GAMEOVER);
}

static void kill_enemy(game_t *g, enemy_t *e, int give_score)
{
    int ex = e->x16 >> 4, t = e->type;
    add_exp(g, ex + (E_W[t] >> 1), e->y + (E_H[t] >> 1));
    push_erase(g, ex, e->y - 1, E_W[t] + 2, E_H[t] + 2);
    e->on = 0;
    if (give_score) { g->score += E_PTS[t]; g->hud_dirty = 1; }
}

static int count_enemies(const game_t *g)
{
    int n = 0;
    for (int i = 0; i < EN_MAX; i++) n += g->en[i].on;
    return n;
}

static void spawn_enemy(game_t *g)
{
    for (int i = 0; i < EN_MAX; i++) {
        enemy_t *e = &g->en[i];
        if (e->on) continue;
        int red_lim = (g->wave >= 3) ? 2 : 1;        /* peluang merah 25% / 50% */
        e->on = 1;
        e->type = ((rand16() & 3) < red_lim) ? 0 : 1;
        e->hp = E_HP[e->type];
        e->x16 = SCREEN_W << 4;                      /* mulai di luar layar kanan */
        e->y = PLAY_TOP + 1 + rnd(90);
        e->flash = 0;
        e->ydir = (rand16() & 1) ? 1 : -1;
        e->ydir_t = 20 + rnd(20);
        e->shoot_t = 60 + rnd(60);
        g->to_spawn--;
        return;
    }
}

static void spawn_ebullet(game_t *g, int x, int y)
{
    for (int i = 0; i < EBUL_MAX; i++)
        if (!g->eb[i].on) {
            g->eb[i].on = 1; g->eb[i].fresh = 1; g->eb[i].x = x; g->eb[i].y = y;
            return;
        }
}

static void update_play(game_t *g)
{
    int i, j;

    /* -- bintang latar (gerak saja, digambar di game_draw) -- */
    for (i = 0; i < STAR_N; i++) {
        star_t *s = &g->star[i];
        s->ox = s->x;
        if (!s->slow || !(g->st_t & 1)) s->x--;
        if (s->x < 0) star_reset(s, 0);
    }

    /* -- pemain -- */
    if (g->in_dx || g->in_dy) {
        g->px += g->in_dx * PSPEED;
        g->py += g->in_dy * PSPEED;
        if (g->px < 2) g->px = 2;
        if (g->px > SCREEN_W - PW - 2) g->px = SCREEN_W - PW - 2;
        if (g->py < PLAY_TOP + 2) g->py = PLAY_TOP + 2;
        if (g->py > SCREEN_H - PH - 2) g->py = SCREEN_H - PH - 2;
        g->p_dirty = 1;
    }
    if (g->p_inv > 0) { g->p_inv--; g->p_dirty = 1; }

    /* -- peluru pemain: gerak -- */
    for (i = 0; i < PBUL_MAX; i++) {
        bullet_t *b = &g->pb[i];
        if (!b->on) continue;
        b->x += PBUL_SPD;
        if (b->x >= SCREEN_W) {
            push_erase(g, b->x - PBUL_SPD, b->y, PBUL_W, PBUL_H);
            b->on = 0;
        }
    }
    /* -- tembak -- */
    if (g->p_cool > 0) g->p_cool--;
    if (g->in_fire && g->p_cool == 0) {
        for (i = 0; i < PBUL_MAX; i++)
            if (!g->pb[i].on) {
                g->pb[i].on = 1; g->pb[i].fresh = 1;
                g->pb[i].x = g->px + PW;
                g->pb[i].y = g->py + 5;
                g->p_cool = FIRE_COOL;
                break;
            }
    }

    /* -- gelombang: banner, spawn, selesai -- */
    if (g->banner_t > 0) {
        if (--g->banner_t == 0) {
            push_erase(g, 20, 44, 120, 56);
            g->p_dirty = 1;
            g->hud_dirty = 1;
        }
    } else if (g->to_spawn > 0 && count_enemies(g) < EN_MAX) {
        if (--g->spawn_t <= 0) {
            spawn_enemy(g);
            g->spawn_t = 50 - (g->wave << 2) + rnd(60);
        }
    }

    /* -- musuh -- */
    for (i = 0; i < EN_MAX; i++) {
        enemy_t *e = &g->en[i];
        if (!e->on) continue;
        int t = e->type, ew = E_W[t], eh = E_H[t];

        e->x16 -= (t == 0) ? (10 + g->wave) : (20 + (g->wave << 1));
        int ex = e->x16 >> 4;
        if (e->flash > 0) e->flash--;

        if (t == 1) {                                /* kuning: zig-zag */
            if (--e->ydir_t <= 0) { e->ydir = -e->ydir; e->ydir_t = 28 + rnd(16); }
            if (!(g->st_t & 1)) e->y += e->ydir;
        } else if (!(g->st_t & 3)) {                 /* merah: ikuti pemain */
            int d = (g->py + (PH >> 1)) - (e->y + (eh >> 1));
            if (d > 2) e->y++; else if (d < -2) e->y--;
        }
        if (e->y < PLAY_TOP + 1)            { e->y = PLAY_TOP + 1;            e->ydir = 1; }
        if (e->y > SCREEN_H - eh - 1)       { e->y = SCREEN_H - eh - 1;       e->ydir = -1; }

        /* menembak ke kiri */
        if (--e->shoot_t <= 0) {
            if (ex < SCREEN_W - 12 && ex > g->px + PW)
                spawn_ebullet(g, ex - EBUL_W, e->y + (eh >> 1) - 1);
            int base = (t == 0) ? 80 : 130;
            e->shoot_t = base - g->wave * 6 + rnd(64);
            if (e->shoot_t < 40) e->shoot_t = 40;
        }

        /* lolos ke kiri layar */
        if (ex + ew <= 0) {
            e->on = 0;
            push_erase(g, 0, e->y - 1, ew + 2, eh + 2);
            g->lives--;
            g->hud_dirty = 1;
            if (g->lives <= 0) { end_game(g, ST_GAMEOVER); return; }
            continue;
        }

        /* tabrakan dengan pemain */
        if (g->p_inv == 0 &&
            hit(ex + 1, e->y + 1, ew - 2, eh - 2, g->px + 3, g->py + 3, PW - 6, PH - 6)) {
            kill_enemy(g, e, 1);
            hurt_player(g);
            if (g->state != ST_PLAY) return;
        }
    }

    /* -- peluru pemain vs musuh -- */
    for (i = 0; i < PBUL_MAX; i++) {
        bullet_t *b = &g->pb[i];
        if (!b->on) continue;
        for (j = 0; j < EN_MAX; j++) {
            enemy_t *e = &g->en[j];
            if (!e->on) continue;
            int t = e->type;
            if (hit(b->x, b->y, PBUL_W, PBUL_H, e->x16 >> 4, e->y, E_W[t], E_H[t])) {
                push_erase(g, b->x - PBUL_SPD, b->y, PBUL_W + PBUL_SPD, PBUL_H);
                b->on = 0;
                e->flash = 3;
                if (--e->hp <= 0) kill_enemy(g, e, 1);
                break;
            }
        }
    }

    /* -- peluru musuh -- */
    for (i = 0; i < EBUL_MAX; i++) {
        bullet_t *b = &g->eb[i];
        if (!b->on) continue;
        b->x -= EBUL_SPD;
        if (b->x + EBUL_W <= 0) {
            push_erase(g, 0, b->y, EBUL_W + EBUL_SPD, EBUL_H);
            b->on = 0;
            continue;
        }
        if (g->p_inv == 0 &&
            hit(b->x, b->y, EBUL_W, EBUL_H, g->px + 3, g->py + 3, PW - 6, PH - 6)) {
            push_erase(g, b->x, b->y, EBUL_W + EBUL_SPD, EBUL_H);
            b->on = 0;
            hurt_player(g);
            if (g->state != ST_PLAY) return;
        }
    }

    /* -- ledakan -- */
    for (i = 0; i < EXP_MAX; i++) {
        expl_t *x = &g->ex[i];
        if (!x->on) continue;
        if (hit(x->x - 6, x->y - 6, 13, 13, g->px - 2, g->py - 2, PW + 4, PH + 4))
            g->p_dirty = 1;                          /* jangan tinggalkan lubang hitam */
        if (++x->t >= 10) {
            x->on = 0;
            push_erase(g, x->x - 6, x->y - 6, 13, 13);
        }
    }

    /* -- gelombang selesai? -- */
    if (g->banner_t == 0 && g->to_spawn == 0 && count_enemies(g) == 0) {
        if (g->wave >= MAX_WAVE) {
            end_game(g, ST_WIN);
        } else {
            g->wave++;
            g->to_spawn = 4 + (g->wave << 1);
            g->banner_t = 100;
            g->spawn_t = 30;
            g->hud_dirty = 1;
        }
    }
}

static void game_update(game_t *g)
{
    g->st_t++;
    if (g->state == ST_PLAY) update_play(g);
}

/* ---- Gambar ----------------------------------------------------------------------------- */
static void draw_hud(const game_t *g)
{
    fb_rect(0, 0, SCREEN_W, HUD_LINE_Y, COLOR_BLACK);
    fb_text(2, 1, "SKOR", COLOR_WHITE);
    fb_number(22, 1, g->score, COLOR_YELLOW);
    fb_text(58, 1, "GEL", COLOR_WHITE);
    fb_number(74, 1, g->wave, COLOR_CYAN);
    fb_text(78, 1, "/5", COLOR_GRAY);
    fb_text(96, 1, "NYAWA", COLOR_WHITE);
    for (int i = 0; i < START_LIVES; i++)
        fb_rect(118 + (i << 3), 2, 6, 4, i < g->lives ? 0x2F : 0x49);
    fb_rect(0, HUD_LINE_Y, SCREEN_W, 1, COLOR_DARKGRAY);
}

static void draw_menu_static(game_t *g)
{
    (void)g;
    fb_clear(COLOR_BLACK);
    for (int i = 0; i < 40; i++)
        fb_pixel(rnd(SCREEN_W), rnd(SCREEN_H), (i & 1) ? 0x49 : 0x92);
    ctext(8,  "SPACE",   COLOR_CYAN,   3);
    ctext(28, "SHOOTER", COLOR_YELLOW, 3);
    ctext(50, NAMA_KELOMPOK, COLOR_GREEN, 1);
    draw_spr(16,  62, &spr_player[0][0], PW, PH, 0, 0, 0, 0, 0);
    draw_spr(100, 60, &spr_red[0][0],    RW, RH, 0, 0, 0, 0, 0);
    draw_spr(126, 66, &spr_yel[0][0],    YW, YH, 0, 0, 0, 0, 0);
    ctext(82, "PANAH ATAU WASD: GERAK", COLOR_WHITE, 1);
    ctext(90, "SPASI: TEMBAK   P: JEDA", COLOR_WHITE, 1);
    fb_text(44, 99, "SKOR TERTINGGI", COLOR_GRAY);
    fb_number(104, 99, g_hi, COLOR_YELLOW);
}

static void draw_end_static(const game_t *g, int win)
{
    fb_clear(COLOR_BLACK);
    if (win) {
        ctext(14, "MENANG!", COLOR_GREEN, 3);
        ctext(40, "BUMI SELAMAT DARI SERANGAN", COLOR_WHITE, 1);
    } else {
        ctext(14, "GAME OVER", COLOR_RED, 3);
        ctext(40, "BUMI DALAM BAHAYA", COLOR_WHITE, 1);
    }
    ctext(56, "SKOR AKHIR", COLOR_GRAY, 1);
    cnumber(64, g->score, COLOR_YELLOW);
    ctext(78, "SKOR TERTINGGI", COLOR_GRAY, 1);
    cnumber(86, g_hi, COLOR_YELLOW);
    ctext(110, "ESC: KEMBALI KE MENU", COLOR_DARKGRAY, 1);
}

static void draw_blink(game_t *g, int y, const char *s)
{
    int b = (g->st_t >> 5) & 1;
    if (b != g->blink) {
        g->blink = b;
        fb_rect(0, y - 1, SCREEN_W, 8, COLOR_BLACK);
        if (!b) ctext(y, s, COLOR_WHITE, 1);
    }
}

static void draw_play(game_t *g)
{
    int i;

    /* 1) hapus sisa objek yang sudah hilang */
    for (i = 0; i < g->n_er; i++)
        fb_rect(g->er[i].x, g->er[i].y, g->er[i].w, g->er[i].h, COLOR_BLACK);
    g->n_er = 0;

    /* 2) bintang: hapus titik lama (hanya bila masih warna bintang), gambar baru */
    for (i = 0; i < STAR_N; i++) {
        star_t *s = &g->star[i];
        if (fb_get(s->ox, s->y) == s->col) fb_pixel(s->ox, s->y, COLOR_BLACK);
        if (fb_get(s->x, s->y) == COLOR_BLACK) fb_pixel(s->x, s->y, s->col);
    }

    /* 3) ledakan */
    for (i = 0; i < EXP_MAX; i++) {
        const expl_t *x = &g->ex[i];
        if (!x->on) continue;
        int r = x->t >> 1;
        uint8_t col = x->t < 4 ? COLOR_YELLOW : (x->t < 7 ? COLOR_ORANGE : COLOR_RED);
        fb_rect(x->x - 5, x->y - 5, 11, 11, COLOR_BLACK);
        if (x->t < 6) fb_rect(x->x - r, x->y - r, 2 * r + 1, 2 * r + 1, col);
        else          fb_frame(x->x - r, x->y - r, 2 * r + 1, 2 * r + 1, col);
        if (x->t < 4) fb_rect(x->x - (r >> 1), x->y - (r >> 1), (r >> 1) * 2 + 1, (r >> 1) * 2 + 1, COLOR_WHITE);
    }

    /* 4) pemain (hanya bila berubah) */
    if (g->p_dirty) {
        if (g->p_inv > 0 && ((g->p_inv >> 2) & 1))
            fb_rect(g->px - 2, g->py - 2, PW + 4, PH + 4, COLOR_BLACK);   /* berkedip */
        else
            draw_spr(g->px, g->py, &spr_player[0][0], PW, PH, 2, 2, 2, 2, 0);
        g->p_dirty = (g->p_inv > 0);
    }

    /* 5) musuh: tepi hitam kanan 2 px (arah gerak), atas/bawah 1 px */
    for (i = 0; i < EN_MAX; i++) {
        const enemy_t *e = &g->en[i];
        if (!e->on) continue;
        int x = e->x16 >> 4;
        if (x >= SCREEN_W) continue;
        draw_spr(x, e->y, E_SPR[e->type], E_W[e->type], E_H[e->type], 0, 2, 1, 1, e->flash);
    }

    /* 6) peluru */
    for (i = 0; i < PBUL_MAX; i++) {
        bullet_t *b = &g->pb[i];
        if (!b->on) continue;
        if (!b->fresh) fb_rect(b->x - PBUL_SPD, b->y, PBUL_SPD, PBUL_H, COLOR_BLACK);
        b->fresh = 0;
        fb_rect(b->x, b->y, PBUL_W, PBUL_H, COLOR_CYAN);
        fb_rect(b->x + PBUL_W - 2, b->y, 2, PBUL_H, COLOR_WHITE);
    }
    for (i = 0; i < EBUL_MAX; i++) {
        bullet_t *b = &g->eb[i];
        if (!b->on) continue;
        if (!b->fresh) fb_rect(b->x + EBUL_W, b->y, EBUL_SPD, EBUL_H, COLOR_BLACK);
        b->fresh = 0;
        fb_rect(b->x, b->y, EBUL_W, EBUL_H, COLOR_ORANGE);
        fb_rect(b->x, b->y, 2, EBUL_H, COLOR_YELLOW);
    }

    /* 7) banner gelombang (di atas semuanya) */
    if (g->banner_t > 0) {
        char d[2];
        d[0] = (char)('0' + g->wave); d[1] = 0;
        ctext(46, "GELOMBANG", COLOR_YELLOW, 2);
        ctext(62, d, COLOR_WHITE, 3);
        if (g->wave == MAX_WAVE) ctext(84, "TERAKHIR!", COLOR_RED, 1);
    }

    /* 8) HUD, 7-segment, LED (hanya saat berubah) */
    if (g->hud_dirty) {
        draw_hud(g);
        led_set((uint16_t)((1u << g->lives) - 1u));
        g->hud_dirty = 0;
    }
    if (g->score != g->shown_score) {
        score_show(g->score / 100, g->score % 100);
        g->shown_score = g->score;
    }
}

static void game_draw(game_t *g)
{
    if (g->need_clear) {
        g->need_clear = 0;
        switch (g->state) {
        case ST_MENU:     draw_menu_static(g);        g->blink = -1; break;
        case ST_PLAY:     fb_clear(COLOR_BLACK);
                          draw_hud(g);
                          g->p_dirty = 1;
                          for (int i = 0; i < STAR_N; i++) g->star[i].ox = g->star[i].x;
                          break;
        case ST_PAUSE:    fb_rect(46, 48, 68, 26, COLOR_BLACK);
                          fb_frame(46, 48, 68, 26, COLOR_WHITE);
                          ctext(52, "JEDA", COLOR_YELLOW, 2);
                          ctext(64, "P: LANJUT", COLOR_GRAY, 1);
                          break;
        case ST_GAMEOVER: draw_end_static(g, 0); g->blink = -1; break;
        case ST_WIN:      draw_end_static(g, 1); g->blink = -1; break;
        }
        if (g->state == ST_GAMEOVER || g->state == ST_WIN)
            score_show(g->score / 100, g->score % 100);
    }

    switch (g->state) {
    case ST_MENU:     draw_blink(g, 110, "TEKAN ENTER UNTUK MULAI");    break;
    case ST_PLAY:     draw_play(g);                                     break;
    case ST_GAMEOVER:
    case ST_WIN:      draw_blink(g, 100, "TEKAN ENTER UNTUK MAIN LAGI"); break;
    case ST_PAUSE:    break;
    }
}

/* ---- Profil waktu (TUGAS HARDWARE: periferal timer) -------------------------
 * Ukur siklus clock game_update dan game_draw dengan cycle_count().
 *   Tahan F1 saat bermain : tampilkan UPD / DRW / MAX (siklus) di baris HUD
 *   Tekan F2              : reset nilai maksimum
 * Anggaran 1 frame = 25 MHz / 60 = sekitar 416.667 siklus. Bila UPD + DRW lebih
 * besar dari itu, game melewatkan frame (gerak melambat). Di laptop nilainya
 * hanya perkiraan dari jam PC.                                                */
static uint32_t prof_max_upd, prof_max_drw, prof_max_tot;
static int      prof_on;

static void prof_show(game_t *g, uint32_t upd, uint32_t drw)
{
    if (upd > prof_max_upd) prof_max_upd = upd;
    if (drw > prof_max_drw) prof_max_drw = drw;
    if (upd + drw > prof_max_tot) prof_max_tot = upd + drw;
    if (key_pressed(KEY_F2)) prof_max_upd = prof_max_drw = prof_max_tot = 0;

    if (g->state == ST_PLAY && key_down(KEY_F1)) {
        if ((frame_count() & 7) == 0) {          /* segarkan 7,5x per detik */
            fb_rect(0, 0, SCREEN_W, HUD_LINE_Y, COLOR_BLACK);
            fb_text(1, 1, "UPD", COLOR_CYAN);    fb_number(14, 1, (int)upd, COLOR_WHITE);
            fb_text(46, 1, "DRW", COLOR_CYAN);   fb_number(59, 1, (int)drw, COLOR_WHITE);
            fb_text(92, 1, "MAX", COLOR_ORANGE); fb_number(105, 1, (int)prof_max_tot, COLOR_YELLOW);
        }
        prof_on = 1;
    } else if (prof_on) {
        prof_on = 0;
        g->hud_dirty = 1;                        /* kembalikan HUD normal */
    }
}

int main(void)
{
    game_t g;
    hal_init();
    game_init(&g);
    for (;;) {
        wait_vsync();
        game_input(&g);
        uint32_t t0 = cycle_count();
        game_update(&g);
        uint32_t t1 = cycle_count();
        game_draw(&g);
        uint32_t t2 = cycle_count();
        prof_show(&g, t1 - t0, t2 - t1);
    }
}
