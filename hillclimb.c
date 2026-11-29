/*
 * HILL CLIMB pour Rockbox (cible : FiiO M3K, 240x320)
 *
 *  - 5 voitures, 5 maps, 5 ameliorations par voiture, monnaie unique (pieces)
 *  - tricks avec notifications : backflip, frontflip, double/triple, air time, wheelie
 *  - 16 trophees, statistiques, meilleur score par map, tout sauvegarde
 *  - FIN : atteindre 1500 m sur chaque map => titre "LEGEND"... puis le jeu continue
 *    a l'infini (terrain sans fin, rang Legend qui monte avec la distance)
 *  - orientation reglable (portrait / paysage x2), touches apprises (n'importe quel bouton)
 *
 * Tout en entiers (pas de float) : virgule fixe 8.8
 */
#include "plugin.h"

#define SAVE_FILE ROCKBOX_DIR "/hillclimb.cfg"
#define MAGIC     0x48433033

#define FP     8
#define ONE    (1 << FP)
#define TN     512
#define TMASK  (TN - 1)
#define TSTEP  8

#define NV     5
#define NM     5
#define NUP    5
#define NA     16
#define MAXUP  6
#define NACT   3
#define GOAL   1500          /* metres a atteindre sur chaque map pour finir le jeu */

enum { A_GAS, A_BRAKE, A_PAUSE };
enum { O_PORT, O_LEFT, O_RIGHT };

/* ------------------------------------------------------------------ */
/*  Donnees du jeu                                                     */
/* ------------------------------------------------------------------ */
struct veh {
    const char *name;
    int price, bl, wr, eng, vmax, fuel, air, base;
    int r, g, b;
};
static const struct veh VH[NV] = {
    /* nom      prix  bl wr eng vmax fuel air base   couleur */
    { "Jeep",      0, 30,  8, 30, 6, 100, 5,  40, 220,  40,  40 },
    { "Moto",    800, 26,  7, 34, 7,  90, 8,  60,  40, 120, 220 },
    { "Truck",  2500, 36, 10, 42, 5, 140, 3,  80, 230, 150,  30 },
    { "Buggy",  5000, 30,  9, 38, 7, 110, 7, 100, 250, 200,  40 },
    { "Monster",9000, 40, 13, 48, 7, 160, 4, 130, 160,  40, 200 }
};

struct map {
    const char *name;
    int price, grav, grip, hill;
    int sky[3], top[3], dirt[3];
};
static const struct map MP[NM] = {
    { "Meadow",     0, 40, 100,  6, {135,206,235}, { 60,170, 60}, {120, 80, 40} },
    { "Desert",  1500, 40,  92,  8, {250,210,150}, {230,190, 90}, {190,130, 60} },
    { "Arctic",  4000, 40,  65,  8, {190,220,245}, {245,250,255}, {150,190,220} },
    { "Moon",    8000, 22, 100,  9, { 10, 10, 30}, {170,170,180}, {100,100,110} },
    { "Volcano",15000, 48,  85, 11, { 60, 20, 20}, { 90, 50, 40}, { 40, 25, 25} }
};

static const char *UNAME[NUP] = { "Engine", "Tires", "Fuel tank", "Air control", "Coin magnet" };

struct ach { const char *name; int reward; };
static const struct ach AC[NA] = {
    { "First backflip",      100 }, { "First frontflip",     100 },
    { "Double flip",         200 }, { "Triple flip",         500 },
    { "500 m in one run",    150 }, { "1000 m in one run",   400 },
    { "2500 m in one run",  1500 }, { "Drive 10000 m total", 500 },
    { "100 flips total",     800 }, { "Earn 2000 coins",     300 },
    { "Own 3 vehicles",      600 }, { "Unlock all maps",    3000 },
    { "Max an upgrade",      500 }, { "10 wheelies",         300 },
    { "5 s air time",        400 }, { "Legend (finish game)",5000 }
};

static const int MS[] = { 100, 250, 500, 750, 1000, 1500, 2000, 3000, 4000, 5000, 7500, 10000 };
#define NMS ((int)(sizeof(MS) / sizeof(MS[0])))

static const char *ONAME[3] = { "Portrait", "Land. top left", "Land. top right" };

/* ------------------------------------------------------------------ */
/*  Sauvegarde                                                         */
/* ------------------------------------------------------------------ */
struct save {
    int magic, orient, coins, veh, map, own_veh, own_map, ending, ach;
    int btn[NACT];
    int up[NV][NUP];
    int best[NM];
    int tot_dist, tot_back, tot_front, tot_wheel, tot_coins, runs, best_air, best_flips;
};
static struct save sv;

#define ISDOWN(h, c) ((c) != 0 && ((h) & (c)) == (c))
#define PUTS(x, y, s) rb->lcd_putsxy((x), (y), (const unsigned char *)(s))

static void defaults(void)
{
    int i, j;
    sv.magic = MAGIC; sv.orient = O_PORT; sv.coins = 0;
    sv.veh = 0; sv.map = 0; sv.own_veh = 1; sv.own_map = 1; sv.ending = 0; sv.ach = 0;
    for (i = 0; i < NACT; i++) sv.btn[i] = 0;
    for (i = 0; i < NV; i++) for (j = 0; j < NUP; j++) sv.up[i][j] = 0;
    for (i = 0; i < NM; i++) sv.best[i] = 0;
    sv.tot_dist = sv.tot_back = sv.tot_front = sv.tot_wheel = 0;
    sv.tot_coins = sv.runs = sv.best_air = sv.best_flips = 0;
}

static void save_cfg(void)
{
    int fd = rb->open(SAVE_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd >= 0) { rb->write(fd, &sv, sizeof(sv)); rb->close(fd); }
}

static void load_cfg(void)
{
    int fd;
    defaults();
    fd = rb->open(SAVE_FILE, O_RDONLY);
    if (fd >= 0) {
        if (rb->read(fd, &sv, sizeof(sv)) != (int)sizeof(sv) || sv.magic != MAGIC
            || sv.veh < 0 || sv.veh >= NV || sv.map < 0 || sv.map >= NM
            || sv.orient < 0 || sv.orient > 2)
            defaults();
        rb->close(fd);
    }
    sv.own_veh |= 1; sv.own_map |= 1;
}

/* ------------------------------------------------------------------ */
/*  Dessin avec rotation d'ecran                                       */
/* ------------------------------------------------------------------ */
static int LW, LH;

static void set_logical(void)
{
    if (sv.orient == O_PORT) { LW = LCD_WIDTH;  LH = LCD_HEIGHT; }
    else                     { LW = LCD_HEIGHT; LH = LCD_WIDTH;  }
}

static void setc(int r, int g, int b) { rb->lcd_set_foreground(LCD_RGBPACK(r, g, b)); }

static void rect(int x, int y, int w, int h)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > LW) w = LW - x;
    if (y + h > LH) h = LH - y;
    if (w <= 0 || h <= 0) return;
    switch (sv.orient) {
    case O_PORT: rb->lcd_fillrect(x, y, w, h); break;
    case O_LEFT: rb->lcd_fillrect(LCD_WIDTH - (y + h), x, h, w); break;
    default:     rb->lcd_fillrect(y, LCD_HEIGHT - (x + w), h, w); break;
    }
}

static int isqrt(int n)
{
    int r = 0, b = 1 << 30;
    if (n <= 0) return 0;
    while (b > n) b >>= 2;
    while (b) {
        if (n >= r + b) { n -= r + b; r = (r >> 1) + b; }
        else r >>= 1;
        b >>= 2;
    }
    return r;
}

static void disk(int cx, int cy, int r)
{
    int dy, dx;
    for (dy = -r; dy <= r; dy++) {
        dx = isqrt(r * r - dy * dy);
        rect(cx - dx, cy + dy, 2 * dx + 1, 1);
    }
}

static void thick_line(int x0, int y0, int x1, int y1, int t)
{
    int dx = x1 - x0, dy = y1 - y0, n, i, ay = dy < 0 ? -dy : dy;
    n = dx < 0 ? -dx : dx;
    if (ay > n) n = ay;
    if (n == 0) { rect(x0, y0, t, t); return; }
    for (i = 0; i <= n; i++)
        rect(x0 + dx * i / n - t / 2, y0 + dy * i / n - t / 2, t, t);
}

/* mini police 3x5 : chiffres et lettres (sans Q ni Z) */
static const char CH[] = "0123456789ABCDEFGHIJKLMNOPRSTUVWXY";
static const unsigned char GL[34][5] = {
    {7,5,5,5,7},{2,6,2,2,7},{7,1,7,4,7},{7,1,7,1,7},{5,5,7,1,1},
    {7,4,7,1,7},{7,4,7,5,7},{7,1,1,1,1},{7,5,7,5,7},{7,5,7,1,7},
    {2,5,7,5,5},{6,5,6,5,6},{7,4,4,4,7},{6,5,5,5,6},{7,4,7,4,7},
    {7,4,6,4,4},{7,4,5,5,7},{5,5,7,5,5},{7,2,2,2,7},{1,1,1,5,2},
    {5,5,6,5,5},{4,4,4,4,7},{5,7,7,5,5},{6,5,5,5,5},{7,5,5,5,7},
    {7,5,7,4,4},{6,5,6,5,5},{7,4,7,1,7},{7,2,2,2,2},{5,5,5,5,7},
    {5,5,5,5,2},{5,5,7,7,5},{5,5,2,5,5},{5,5,2,2,2}
};

static void gtext(int x, int y, int s, const char *t)
{
    int i, r, c, k;
    for (; *t; t++) {
        k = -1;
        for (i = 0; CH[i]; i++) if (CH[i] == *t) { k = i; break; }
        if (k >= 0)
            for (r = 0; r < 5; r++)
                for (c = 0; c < 3; c++)
                    if (GL[k][r] & (4 >> c)) rect(x + c * s, y + r * s, s, s);
        x += 4 * s;
    }
}

static int slen(const char *s) { int n = 0; while (s[n]) n++; return n; }

/* ------------------------------------------------------------------ */
/*  Parametres de la partie (voiture + map + ameliorations)            */
/* ------------------------------------------------------------------ */
static int BLv, WRv, GRAVv, ENG, VMAX, GRIP, TQ, MAG, HILL, fmaxv;

static void setup_params(void)
{
    const struct veh *v = &VH[sv.veh];
    const struct map *m = &MP[sv.map];
    int *u = sv.up[sv.veh];
    BLv = v->bl; WRv = v->wr; GRAVv = m->grav; HILL = m->hill;
    ENG = v->eng + 6 * u[0];
    VMAX = (v->vmax << FP) + 64 * u[0];
    GRIP = m->grip + 8 * u[1];
    if (GRIP > 130) GRIP = 130;
    fmaxv = (v->fuel + 25 * u[2]) * 256;
    TQ = v->air * 2 + 3 * u[3];
    MAG = 18 + 5 * u[4];
}

/* ------------------------------------------------------------------ */
/*  Terrain                                                            */
/* ------------------------------------------------------------------ */
static short H[TN];
static int tgen, t_hq, t_sl, t_target, t_seg, t_ramp;
static unsigned t_rng;

static unsigned rnd(void)
{
    t_rng = t_rng * 1664525u + 1013904223u;
    return t_rng >> 8;
}

static unsigned hsh(unsigned i)
{
    i ^= i >> 16; i *= 0x7feb352dU;
    i ^= i >> 15; i *= 0x846ca68bU;
    i ^= i >> 16;
    return i;
}

static void terrain_init(unsigned seed)
{
    t_rng = seed; t_hq = 0; t_sl = 0; t_target = 0; t_seg = 0; t_ramp = 0; tgen = -1;
}

static void gen_next(void)
{
    int i = ++tgen, m;
    if (i < 40) { H[i & TMASK] = 0; t_hq = 0; return; }
    if (t_ramp > 0) {                       /* tremplin : montee puis chute, bosses arrondies */
        t_ramp--;
        t_target = (t_ramp >= 12) ? 12 + 16 * GRIP / 100 : (t_ramp >= 4) ? -14 : 0;
        t_seg = 2;
    } else if (--t_seg <= 0) {
        if (i > 100 && rnd() % 6 == 0) {
            t_ramp = 20; t_seg = 2; t_target = 12 + 16 * GRIP / 100;
        } else {
            m = HILL + i / 120;               /* de plus en plus dur, sans limite de distance */
            if (m > 26) m = 26;
            t_target = (int)(rnd() % (unsigned)(2 * m + 1)) - m;
            t_target -= (t_hq >> 2) / 40;
            t_seg = 8 + (int)(rnd() % 20);
        }
    }
    if (t_sl < t_target) t_sl += 1 + (t_target - t_sl) / 4;
    else if (t_sl > t_target) t_sl -= 1 + (t_sl - t_target) / 4;
    t_hq += t_sl;
    H[i & TMASK] = (short)(t_hq >> 2);
}

static int ground_at(int xfp, int *slope)
{
    int px = xfp >> FP, i, f, h0, h1;
    if (px < 0) px = 0;
    i = px / TSTEP; f = px % TSTEP;
    h0 = H[i & TMASK]; h1 = H[(i + 1) & TMASK];
    if (slope) *slope = (h1 - h0) * 32;
    return (h0 * (TSTEP - f) + h1 * f) * 32;
}

/* ------------------------------------------------------------------ */
/*  Etat de la voiture et de la partie                                 */
/* ------------------------------------------------------------------ */
static int X[2], Y[2], PX[2], PY[2], CON[2];
static int fuel, runcoins, camx, camy, paused;
static unsigned seedh;
static int taken[32], ntaken;

/* tricks */
static int pdx, pdy, airfr, airang, whfr, whdone;
static int pend_flips, pend_air, pend_wheelie;
static int run_back, run_front, run_wheel, run_maxflip, run_bestair, ms_i;

/* notifications */
#define NQ 4
static char nq[NQ][28];
static int nqn, nqt;

static void notify(const char *s)
{
    if (nqn < NQ) { rb->snprintf(nq[nqn], sizeof(nq[0]), "%s", s); nqn++; }
}

static void nq_tick(void)
{
    int i;
    if (!nqn) return;
    if (nqt <= 0) nqt = 70;
    if (--nqt <= 0) {
        for (i = 0; i < nqn - 1; i++) rb->snprintf(nq[i], sizeof(nq[0]), "%s", nq[i + 1]);
        nqn--; nqt = 0;
    }
}

static int is_coin(int i)
{
    return i >= 12 && (hsh((unsigned)(i / 3) ^ seedh) & 15) == 0;
}
static int is_fuel(int i)
{
    return i >= 30 && !is_coin(i) &&
           (hsh((unsigned)i * 7919u ^ seedh ^ 0x9e37u) % 500) == 0;
}
static int was_taken(int key)
{
    int k;
    for (k = 0; k < 32; k++) if (taken[k] == key) return 1;
    return 0;
}
static void take(int key) { taken[ntaken++ & 31] = key; }

static void constrain(void)
{
    int dx = X[1] - X[0], dy = Y[1] - Y[0];
    int d = isqrt((dx >> 4) * (dx >> 4) + (dy >> 4) * (dy >> 4)) << 4;
    int diff, cx, cy;
    if (d <= 0) return;
    diff = d - (BLv << FP);
    cx = dx * diff / (2 * d);
    cy = dy * diff / (2 * d);
    X[0] += cx; Y[0] += cy; X[1] -= cx; Y[1] -= cy;
}

static void collide(void)
{
    int k, s, g, rv, vx;
    for (k = 0; k < 2; k++) {
        g = ground_at(X[k], &s);
        rv = (WRv << FP) + ((WRv << FP) * ((s * s) >> FP)) / 512;
        if (Y[k] + rv >= g) {
            vx = X[k] - PX[k];
            Y[k] = g - rv;
            PY[k] = Y[k] - ((vx * s) >> FP);
            CON[k] = 1;
        } else CON[k] = 0;
    }
}

static void physics(int gas, int brake)
{
    int k, it, s, vx, vy, ax, ay, f, t, mn, sg;
    int cnt = CON[0] + CON[1];
    int rdx = X[1] - X[0], rdy = Y[1] - Y[0];
    int rd = isqrt((rdx >> 4) * (rdx >> 4) + (rdy >> 4) * (rdy >> 4)) << 4;
    int pnx = 0, pny = 0;                      /* normale "vers le haut" de la barre (8.8) */
    if (rd > 0) { pnx = rdy * ONE / rd; pny = -rdx * ONE / rd; }
    for (k = 0; k < 2; k++) {
        vx = X[k] - PX[k];
        vy = Y[k] - PY[k];
        ax = 0; ay = GRAVv;
        vx -= vx >> 7;
        vy -= vy >> 8;
        if (CON[k]) {
            ground_at(X[k], &s);
            ax += GRAVv * s / (ONE + ((s * s) >> FP));
            ax = ax * 100 / GRIP;                      /* glisse sur la glace */
            if (gas && fuel > 0) {
                f = ONE - (vx * ONE) / VMAX;
                if (f < 0) f = 0;
                ax += (ENG * f / ONE) * GRIP / 100;
            }
            if (brake) {
                if (vx > 64) vx -= (vx >> 3) + 4;
                else if (vx > -VMAX / 3) ax -= ENG / 2;
            }
        }
        if (cnt < 2) {      /* rotation : force perpendiculaire a la barre, pleine en l'air */
            t = cnt == 0 ? TQ : TQ / 2;
            sg = (k == 1) ? 1 : -1;               /* avant monte / arriere descend (gaz) */
            if (gas && fuel > 0) { ax += sg * t * pnx / ONE; ay += sg * t * pny / ONE; }
            if (brake)           { ax -= sg * t * pnx / ONE; ay -= sg * t * pny / ONE; }
        }
        PX[k] = X[k]; PY[k] = Y[k];
        X[k] += vx + ax;
        Y[k] += vy + ay;
    }
    for (it = 0; it < 3; it++) { constrain(); collide(); }
    mn = (tgen - TN + 8) * TSTEP;
    if (mn < 40) mn = 40;
    mn <<= FP;
    for (k = 0; k < 2; k++)
        if (X[k] < mn) { X[k] = mn; PX[k] = mn; }
}

static void pickups(void)
{
    int mx = ((X[0] + X[1]) / 2) >> FP, my = ((Y[0] + Y[1]) / 2) >> FP;
    int i0 = mx / TSTEP, i, wx, wy, dx, dy;
    for (i = i0 - 7; i <= i0 + 7; i++) {
        if (i < 0) continue;
        wx = i * TSTEP;
        wy = (ground_at(wx << FP, 0) >> FP) - 22;
        dx = wx - mx; dy = wy - my;
        if (dx * dx + dy * dy > MAG * MAG) continue;
        if (is_coin(i) && !was_taken(i * 2)) { take(i * 2); runcoins += 5; }
        else if (is_fuel(i) && !was_taken(i * 2 + 1)) {
            take(i * 2 + 1);
            fuel += 40 * 256;
            if (fuel > fmaxv) fuel = fmaxv;
        }
    }
}

static int head_crash(void)
{
    int dx = X[1] - X[0], dy = Y[1] - Y[0];
    int d = isqrt((dx >> 4) * (dx >> 4) + (dy >> 4) * (dy >> 4)) << 4;
    int hx, hy;
    if (d <= 0) return 0;
    hx = (X[0] + X[1]) / 2 + (dy * (16 << FP)) / d;
    hy = (Y[0] + Y[1]) / 2 - (dx * (16 << FP)) / d;
    return hy + (3 << FP) > ground_at(hx, 0);
}

static int dist_m(void)
{
    int d = ((X[0] >> FP) - 100) / 20;
    return d < 0 ? 0 : d;
}

/* ------------------------------------------------------------------ */
/*  Tricks : rotation cumulee en l'air (backflip / frontflip)          */
/* ------------------------------------------------------------------ */
static void tricks_update(void)
{
    int dx = X[1] - X[0], dy = Y[1] - Y[0], cr, dt, inc = 0, fl, a;
    int air = (!CON[0] && !CON[1]);
    if (pdx || pdy) {
        cr = (pdx >> 5) * (dy >> 5) - (pdy >> 5) * (dx >> 5);
        dt = (pdx >> 5) * (dx >> 5) + (pdy >> 5) * (dy >> 5);
        if (dt > 0) inc = cr * 256 / dt;      /* angle en 1/256 rad, <0 = nez en haut */
    }
    pdx = dx; pdy = dy;
    if (air) { airfr++; airang += inc; }
    else {
        if (airfr >= 12) {
            a = airang < 0 ? -airang : airang;
            fl = (a + 400) / 1608;            /* 1608 = un tour complet */
            if (fl >= 1) pend_flips = airang < 0 ? -fl : fl;
            if (airfr >= 100) pend_air = airfr;
        }
        airfr = 0; airang = 0;
    }
    if (CON[0] && !CON[1]) {
        if (++whfr >= 75 && !whdone) { whdone = 1; pend_wheelie = 1; }
    } else { whfr = 0; whdone = 0; }
}

static void commit_tricks(void)
{
    char b[28];
    int n, reward, secs;
    if (pend_flips) {
        n = pend_flips < 0 ? -pend_flips : pend_flips;
        reward = n * 25 + (n - 1) * 25;
        rb->snprintf(b, sizeof(b), "%s%s %d",
                     n == 1 ? "" : n == 2 ? "DOUBLE " : n == 3 ? "TRIPLE " : "MEGA ",
                     pend_flips < 0 ? "BACKFLIP" : "FRONTFLIP", reward);
        notify(b);
        runcoins += reward;
        if (pend_flips < 0) run_back += n; else run_front += n;
        if (n > run_maxflip) run_maxflip = n;
    }
    if (pend_air) {
        secs = pend_air / 50; reward = secs * 5;
        rb->snprintf(b, sizeof(b), "AIR %dS %d", secs, reward);
        notify(b);
        runcoins += reward;
        if (pend_air > run_bestair) run_bestair = pend_air;
    }
    if (pend_wheelie) {
        notify("WHEELIE 10");
        runcoins += 10; run_wheel++;
    }
    pend_flips = pend_air = pend_wheelie = 0;
}

/* ------------------------------------------------------------------ */
/*  Affichage                                                          */
/* ------------------------------------------------------------------ */
static void draw_frame(void)
{
    const struct veh *v = &VH[sv.veh];
    const struct map *m = &MP[sv.map];
    int sx, g, i, i0, i1, wx, wy, w, s, len;
    int rx, ry, fx, fy, ox, oy, mx, my, hx, hy;
    char buf[28];

    setc(m->sky[0], m->sky[1], m->sky[2]);
    rect(0, 0, LW, LH);

    for (sx = 0; sx < LW; sx += 2) {
        g = (ground_at((camx + sx) << FP, 0) >> FP) - camy;
        if (g >= LH) continue;
        if (g < 0) g = 0;
        setc(m->dirt[0], m->dirt[1], m->dirt[2]);
        rect(sx, g + 3, 2, LH - g - 3);
        setc(m->top[0], m->top[1], m->top[2]);
        rect(sx, g, 2, 3);
    }

    i0 = camx / TSTEP - 1; if (i0 < 0) i0 = 0;
    i1 = (camx + LW) / TSTEP + 1;
    for (i = i0; i <= i1; i++) {
        if (is_coin(i) && !was_taken(i * 2)) {
            wx = i * TSTEP; wy = (ground_at(wx << FP, 0) >> FP) - 22;
            setc(255, 215, 0);
            disk(wx - camx, wy - camy, 5);
        } else if (is_fuel(i) && !was_taken(i * 2 + 1)) {
            wx = i * TSTEP; wy = (ground_at(wx << FP, 0) >> FP) - 22;
            setc(200, 30, 30);
            rect(wx - camx - 5, wy - camy - 6, 10, 12);
            setc(255, 255, 255);
            rect(wx - camx - 2, wy - camy - 3, 4, 4);
        }
    }

    rx = (X[0] >> FP) - camx; ry = (Y[0] >> FP) - camy;
    fx = (X[1] >> FP) - camx; fy = (Y[1] >> FP) - camy;
    ox = ((fy - ry) * 6) / BLv;
    oy = (-(fx - rx) * 6) / BLv;
    setc(v->r, v->g, v->b);
    thick_line(rx + ox, ry + oy, fx + ox, fy + oy, 6);
    mx = (rx + fx) / 2; my = (ry + fy) / 2;
    hx = mx + ((fy - ry) * 16) / BLv;
    hy = my - ((fx - rx) * 16) / BLv;
    setc(40, 60, 200);
    thick_line(mx + ox, my + oy, hx, hy, 3);
    setc(240, 200, 160);
    disk(hx, hy, 4);
    setc(20, 20, 20);
    disk(rx, ry, WRv);
    disk(fx, fy, WRv);
    setc(150, 150, 150);
    disk(rx, ry, WRv / 2);
    disk(fx, fy, WRv / 2);

    /* HUD */
    w = LW / 3;
    setc(255, 255, 255);
    rect(4, 4, w + 4, 10);
    setc(60, 60, 60);
    rect(6, 6, w, 6);
    setc(fuel < 20 * 256 ? 230 : 60, fuel < 20 * 256 ? 50 : 200, 50);
    rect(6, 6, (int)((long)fuel * w / fmaxv), 6);
    setc(255, 255, 255);
    rb->snprintf(buf, sizeof(buf), "%dM", dist_m());
    gtext(4, 18, 2, buf);
    setc(255, 215, 0);
    disk(LW - 60, 11, 5);
    setc(255, 255, 255);
    rb->snprintf(buf, sizeof(buf), "%d", runcoins);
    gtext(LW - 50, 6, 2, buf);

    /* notification (trick, jalon...) */
    if (nqn > 0) {
        len = slen(nq[0]);
        s = (len * 8 <= LW - 8) ? 2 : 1;
        w = len * 4 * s;
        setc(0, 0, 0);
        rect(LW / 2 - w / 2 - 4, 44, w + 8, 5 * s + 8);
        setc(255, 215, 0);
        gtext(LW / 2 - w / 2, 48, s, nq[0]);
    }

    if (paused) {
        setc(0, 0, 0);
        rect(LW / 2 - 50, LH / 2 - 20, 100, 40);
        setc(255, 255, 255);
        gtext(LW / 2 - 30, LH / 2 - 8, 3, "PAUSE");
    }
}

/* ------------------------------------------------------------------ */
/*  Menus (portrait, touches standard Rockbox)                         */
/* ------------------------------------------------------------------ */
static void ui_clear(void)
{
    rb->lcd_set_background(LCD_RGBPACK(255, 255, 255));
    rb->lcd_set_foreground(LCD_RGBPACK(0, 0, 0));
    rb->lcd_set_drawmode(DRMODE_SOLID);
    rb->lcd_clear_display();
}

static int run_menu(const char *title, char it[][44], int n, int sel)
{
    int fh = 8, fw, i, act;
    char line[52];
    rb->lcd_getstringsize((const unsigned char *)"A", &fw, &fh);
    fh += 3;
    if (sel < 0 || sel >= n) sel = 0;
    while (1) {
        ui_clear();
        PUTS(2, 2, title);
        for (i = 0; i < n; i++) {
            rb->snprintf(line, sizeof(line), "%s%s", i == sel ? "> " : "  ", it[i]);
            PUTS(2, 2 + fh * (i + 2), line);
        }
        rb->lcd_update();
        act = rb->get_action(CONTEXT_STD, TIMEOUT_BLOCK);
        switch (act) {
        case ACTION_STD_PREV:
        case ACTION_STD_PREVREPEAT: sel = (sel + n - 1) % n; break;
        case ACTION_STD_NEXT:
        case ACTION_STD_NEXTREPEAT: sel = (sel + 1) % n; break;
        case ACTION_STD_OK:         return sel;
        case ACTION_STD_CANCEL:
        case ACTION_STD_MENU:       return -1;
        default: break;
        }
    }
}

static void text_page(const char **lines, int n)
{
    int fh = 8, fw, i, act;
    rb->lcd_getstringsize((const unsigned char *)"A", &fw, &fh);
    fh += 4;
    ui_clear();
    for (i = 0; i < n; i++) PUTS(4, 6 + fh * i, lines[i]);
    rb->lcd_update();
    do act = rb->get_action(CONTEXT_STD, TIMEOUT_BLOCK);
    while (act != ACTION_STD_OK && act != ACTION_STD_CANCEL && act != ACTION_STD_MENU);
}

static int learn(const char *name)
{
    char b[48];
    int ev, code, t = 0;
    ui_clear();
    PUTS(4, 6, "Press the button");
    rb->snprintf(b, sizeof(b), "for:  %s", name);
    PUTS(4, 24, b);
    rb->lcd_update();
    while (rb->button_status() && t++ < 100) rb->sleep(HZ / 20);
    while (1) {
        ev = rb->button_get(true);
        if (ev == BUTTON_NONE || (ev & BUTTON_REL)) continue;
        code = ev & ~(BUTTON_REPEAT | BUTTON_REL);
        if (code == 0) continue;
        t = 0;
        while (rb->button_status() && t++ < 100) rb->sleep(HZ / 20);
        return code;
    }
}

static int controls_set(void)
{
    int i;
    for (i = 0; i < NACT; i++) if (sv.btn[i] == 0) return 0;
    return 1;
}

static const char *CNAME[NACT] = { "Gas", "Brake", "Pause" };

static void controls_menu(void)
{
    char it[NACT + 2][44];
    int sel = 0, i, r;
    while (1) {
        for (i = 0; i < NACT; i++) {
            if (sv.btn[i]) rb->snprintf(it[i], 44, "%s: 0x%x", CNAME[i], sv.btn[i]);
            else           rb->snprintf(it[i], 44, "%s: (not set)", CNAME[i]);
        }
        rb->snprintf(it[NACT], 44, "Set all");
        rb->snprintf(it[NACT + 1], 44, "Back");
        r = run_menu("CONTROLS", it, NACT + 2, sel);
        if (r < 0 || r == NACT + 1) break;
        sel = r;
        if (r == NACT) { for (i = 0; i < NACT; i++) sv.btn[i] = learn(CNAME[i]); }
        else sv.btn[r] = learn(CNAME[r]);
        save_cfg();
    }
}

/* ------------------------------------------------------------------ */
/*  Progression : trophees, fin, statistiques                          */
/* ------------------------------------------------------------------ */
static int bestany(void)
{
    int i, b = 0;
    for (i = 0; i < NM; i++) if (sv.best[i] > b) b = sv.best[i];
    return b;
}
static int popcnt(int v) { int n = 0; while (v) { n += v & 1; v >>= 1; } return n; }

static int ach_test(int i)
{
    int j, k;
    switch (i) {
    case 0:  return sv.tot_back >= 1;
    case 1:  return sv.tot_front >= 1;
    case 2:  return sv.best_flips >= 2;
    case 3:  return sv.best_flips >= 3;
    case 4:  return bestany() >= 500;
    case 5:  return bestany() >= 1000;
    case 6:  return bestany() >= 2500;
    case 7:  return sv.tot_dist >= 10000;
    case 8:  return sv.tot_back + sv.tot_front >= 100;
    case 9:  return sv.tot_coins >= 2000;
    case 10: return popcnt(sv.own_veh) >= 3;
    case 11: return popcnt(sv.own_map) >= NM;
    case 12:
        for (j = 0; j < NV; j++) for (k = 0; k < NUP; k++)
            if (sv.up[j][k] >= MAXUP) return 1;
        return 0;
    case 13: return sv.tot_wheel >= 10;
    case 14: return sv.best_air >= 250;
    case 15: return sv.ending;
    }
    return 0;
}

static int goal_maps(void)
{
    int i, n = 0;
    for (i = 0; i < NM; i++) if (sv.best[i] >= GOAL) n++;
    return n;
}

static int completion(void)
{
    int j, k, got, total = (NV - 1) + (NM - 1) + NV * NUP * MAXUP + NA;
    got = (popcnt(sv.own_veh) - 1) + (popcnt(sv.own_map) - 1) + popcnt(sv.ach);
    for (j = 0; j < NV; j++) for (k = 0; k < NUP; k++) got += sv.up[j][k];
    return got * 100 / total;
}

/* verifie les trophees : cree des messages, ajoute les recompenses */
static void check_achievements(void)
{
    int i;
    char b[64];
    for (i = 0; i < NA; i++) {
        if (!(sv.ach & (1 << i)) && ach_test(i)) {
            sv.ach |= 1 << i;
            sv.coins += AC[i].reward;
            rb->snprintf(b, sizeof(b), "Trophy: %s  +%d", AC[i].name, AC[i].reward);
            rb->splash(HZ * 2, b);
        }
    }
}

static void show_ending(void)
{
    static const char *l[] = {
        "CONGRATULATIONS !",
        "",
        "You reached 1500 m on",
        "every single map.",
        "",
        "You are now a",
        "HILL CLIMB LEGEND.",
        "",
        "The hills never end:",
        "keep climbing to raise",
        "your Legend rank,",
        "and chase the last",
        "trophies and upgrades.",
        "",
        "[OK] to continue"
    };
    text_page(l, 15);
}

static void check_ending(void)
{
    if (!sv.ending && goal_maps() >= NM) {
        sv.ending = 1;
        check_achievements();       /* donne la recompense du trophee Legend */
        save_cfg();
        show_ending();
    }
}

static void trophies(void)
{
    char it[NA][44], t[44];
    int i, r, sel = 0;
    while (1) {
        for (i = 0; i < NA; i++)
            rb->snprintf(it[i], 44, "[%c] %s", (sv.ach & (1 << i)) ? 'x' : ' ', AC[i].name);
        rb->snprintf(t, sizeof(t), "TROPHIES %d/%d", popcnt(sv.ach), NA);
        r = run_menu(t, it, NA, sel);
        if (r < 0) return;
        sel = r;
        rb->snprintf(t, sizeof(t), "%s: reward %d", AC[r].name, AC[r].reward);
        rb->splash(HZ * 2, t);
    }
}

static void stats(void)
{
    char it[12][44];
    int n = 0;
    rb->snprintf(it[n++], 44, "Completion: %d%%", completion());
    rb->snprintf(it[n++], 44, "Legend goal: %d/%d maps", goal_maps(), NM);
    rb->snprintf(it[n++], 44, "Runs: %d", sv.runs);
    rb->snprintf(it[n++], 44, "Distance: %d m", sv.tot_dist);
    rb->snprintf(it[n++], 44, "Coins earned: %d", sv.tot_coins);
    rb->snprintf(it[n++], 44, "Backflips: %d", sv.tot_back);
    rb->snprintf(it[n++], 44, "Frontflips: %d", sv.tot_front);
    rb->snprintf(it[n++], 44, "Wheelies: %d", sv.tot_wheel);
    rb->snprintf(it[n++], 44, "Best air: %d.%d s", sv.best_air / 50, (sv.best_air % 50) * 2 / 10);
    rb->snprintf(it[n++], 44, "Best flips in a jump: %d", sv.best_flips);
    rb->snprintf(it[n++], 44, "Back");
    run_menu("STATS", it, n, 0);
}

/* ------------------------------------------------------------------ */
/*  Garage, maps, ameliorations                                        */
/* ------------------------------------------------------------------ */
static void garage(void)
{
    char it[NV][44], t[44];
    int i, r, sel = sv.veh;
    while (1) {
        for (i = 0; i < NV; i++) {
            if (sv.own_veh & (1 << i))
                rb->snprintf(it[i], 44, "[%c] %s", i == sv.veh ? '*' : ' ', VH[i].name);
            else
                rb->snprintf(it[i], 44, "[$] %s  %d", VH[i].name, VH[i].price);
        }
        rb->snprintf(t, sizeof(t), "GARAGE  coins %d", sv.coins);
        r = run_menu(t, it, NV, sel);
        if (r < 0) return;
        sel = r;
        if (sv.own_veh & (1 << r)) sv.veh = r;
        else if (sv.coins >= VH[r].price) {
            sv.coins -= VH[r].price;
            sv.own_veh |= 1 << r;
            sv.veh = r;
            rb->splash(HZ, "Purchased!");
        } else rb->splash(HZ, "Not enough coins");
        save_cfg();
    }
}

static void maps(void)
{
    char it[NM][44], t[44];
    int i, r, sel = sv.map;
    while (1) {
        for (i = 0; i < NM; i++) {
            if (sv.own_map & (1 << i))
                rb->snprintf(it[i], 44, "[%c] %s  best %dm", i == sv.map ? '*' : ' ',
                             MP[i].name, sv.best[i]);
            else
                rb->snprintf(it[i], 44, "[$] %s  %d", MP[i].name, MP[i].price);
        }
        rb->snprintf(t, sizeof(t), "MAPS  coins %d", sv.coins);
        r = run_menu(t, it, NM, sel);
        if (r < 0) return;
        sel = r;
        if (sv.own_map & (1 << r)) sv.map = r;
        else if (sv.coins >= MP[r].price) {
            sv.coins -= MP[r].price;
            sv.own_map |= 1 << r;
            sv.map = r;
            rb->splash(HZ, "Unlocked!");
        } else rb->splash(HZ, "Not enough coins");
        save_cfg();
    }
}

static int up_cost(int veh, int lvl) { return VH[veh].base * (lvl + 1) * (lvl + 1); }

static void upgrades(void)
{
    char it[NUP + 1][44], t[44];
    int i, r, sel = 0, c;
    while (1) {
        for (i = 0; i < NUP; i++) {
            if (sv.up[sv.veh][i] >= MAXUP)
                rb->snprintf(it[i], 44, "%s L%d/%d MAX", UNAME[i], sv.up[sv.veh][i], MAXUP);
            else
                rb->snprintf(it[i], 44, "%s L%d/%d  %d", UNAME[i], sv.up[sv.veh][i], MAXUP,
                             up_cost(sv.veh, sv.up[sv.veh][i]));
        }
        rb->snprintf(it[NUP], 44, "Back");
        rb->snprintf(t, sizeof(t), "%s  coins %d", VH[sv.veh].name, sv.coins);
        r = run_menu(t, it, NUP + 1, sel);
        if (r < 0 || r == NUP) return;
        sel = r;
        if (sv.up[sv.veh][r] >= MAXUP) { rb->splash(HZ, "Already max"); continue; }
        c = up_cost(sv.veh, sv.up[sv.veh][r]);
        if (sv.coins >= c) { sv.coins -= c; sv.up[sv.veh][r]++; save_cfg(); }
        else rb->splash(HZ, "Not enough coins");
    }
}

static void settings(void)
{
    char it[4][44], c[2][44];
    int r, sel = 0;
    while (1) {
        rb->snprintf(it[0], 44, "View: %s", ONAME[sv.orient]);
        rb->snprintf(it[1], 44, "Controls");
        rb->snprintf(it[2], 44, "Erase save");
        rb->snprintf(it[3], 44, "Back");
        r = run_menu("SETTINGS", it, 4, sel);
        if (r < 0 || r == 3) return;
        sel = r;
        if (r == 0) { sv.orient = (sv.orient + 1) % 3; save_cfg(); }
        else if (r == 1) controls_menu();
        else {
            rb->snprintf(c[0], 44, "No");
            rb->snprintf(c[1], 44, "Yes, erase everything");
            if (run_menu("ERASE SAVE ?", c, 2, 0) == 1) { defaults(); save_cfg(); }
        }
    }
}

/* ------------------------------------------------------------------ */
/*  Une partie                                                         */
/* ------------------------------------------------------------------ */
static void wait_key(void)
{
    int ev;
    rb->sleep(HZ);
    while (rb->button_status()) rb->sleep(HZ / 20);
    while (!rb->button_status()) {
        while ((ev = rb->button_get(false)) != BUTTON_NONE) rb->default_event_handler(ev);
        rb->sleep(HZ / 20);
    }
    while (rb->button_status()) rb->sleep(HZ / 20);
}

static void play(void)
{
    int i, held, gas, brake, pz, ev, s, target;
    int pprev = 0, stuck = 0, overt = 0, over = 0, manual = 0, vx;
    int dist, gain, newbest, d;
    long next, now;
    char buf[32];

    set_logical();
    setup_params();
    seedh = (unsigned)*rb->current_tick * 2654435761u + 977u;
    terrain_init(seedh);
    for (i = 0; i < 80; i++) gen_next();
    for (i = 0; i < 32; i++) taken[i] = -1;
    ntaken = 0; runcoins = 0; paused = 0;
    pdx = pdy = airfr = airang = whfr = whdone = 0;
    pend_flips = pend_air = pend_wheelie = 0;
    run_back = run_front = run_wheel = run_maxflip = run_bestair = ms_i = 0;
    nqn = 0; nqt = 0;
    X[0] = 100 << FP; X[1] = (100 + BLv) << FP;
    for (i = 0; i < 2; i++) {
        Y[i] = ground_at(X[i], &s) - (WRv << FP);
        PX[i] = X[i]; PY[i] = Y[i]; CON[i] = 1;
    }
    fuel = fmaxv;
    camx = 100 - LW / 3;
    camy = (Y[0] >> FP) - LH * 55 / 100;

    rb->backlight_ignore_timeout();
    next = *rb->current_tick;

    while (1) {
        while ((ev = rb->button_get(false)) != BUTTON_NONE)
            rb->default_event_handler(ev);
        held = rb->button_status();
        gas   = ISDOWN(held, sv.btn[A_GAS]);
        brake = ISDOWN(held, sv.btn[A_BRAKE]);
        pz    = ISDOWN(held, sv.btn[A_PAUSE]);
        if (pz && !pprev && !over) paused = !paused;
        pprev = pz;
        if (paused && brake) { manual = 1; break; }

        if (!paused && !over) {
            physics(gas, brake);
            tricks_update();
            fuel -= gas ? 10 : 2;
            if (fuel < 0) fuel = 0;
            pickups();
            if (head_crash()) { over = 1; pend_flips = pend_air = pend_wheelie = 0; }
            else commit_tricks();
            d = dist_m();
            while (ms_i < NMS && d >= MS[ms_i]) {
                rb->snprintf(buf, sizeof(buf), "%d M %d", MS[ms_i], MS[ms_i] / 20);
                notify(buf);
                runcoins += MS[ms_i] / 20;
                ms_i++;
            }
            vx = X[0] - PX[0]; if (vx < 0) vx = -vx;
            if (fuel <= 0 && vx < 30) stuck++; else stuck = 0;
            if (stuck > 100) over = 1;
            nq_tick();
        }
        if (over && ++overt > 40) break;

        while (tgen < (camx + LW) / TSTEP + 12) gen_next();
        camx = (X[0] >> FP) - LW / 3;
        if (camx < 0) camx = 0;
        target = ((Y[0] + Y[1]) / 2 >> FP) - LH * 55 / 100;
        camy += (target - camy) / 6;

        draw_frame();
        rb->lcd_update();

        next += 2;
        now = *rb->current_tick;
        if (now < next) rb->sleep(next - now);
        else next = now;
    }

    rb->backlight_use_settings();

    /* bilan de la partie */
    dist = dist_m();
    gain = runcoins + dist / 10;
    newbest = dist > sv.best[sv.map];
    sv.coins += gain;
    sv.tot_coins += gain;
    sv.tot_dist += dist;
    sv.tot_back += run_back; sv.tot_front += run_front; sv.tot_wheel += run_wheel;
    sv.runs++;
    if (newbest) sv.best[sv.map] = dist;
    if (run_bestair > sv.best_air) sv.best_air = run_bestair;
    if (run_maxflip > sv.best_flips) sv.best_flips = run_maxflip;
    save_cfg();

    if (!manual) {
        paused = 0; nqn = 0;
        draw_frame();
        setc(0, 0, 0);
        rect(LW / 2 - 78, LH / 2 - 52, 156, 108);
        setc(255, 255, 255);
        gtext(LW / 2 - 36, LH / 2 - 44, 2, "GAME OVER");
        rb->snprintf(buf, sizeof(buf), "DIST %dM", dist);
        gtext(LW / 2 - 70, LH / 2 - 22, 2, buf);
        rb->snprintf(buf, sizeof(buf), "COINS %d", gain);
        gtext(LW / 2 - 70, LH / 2 - 4, 2, buf);
        rb->snprintf(buf, sizeof(buf), "BEST %dM", sv.best[sv.map]);
        gtext(LW / 2 - 70, LH / 2 + 14, 2, buf);
        if (newbest) { setc(255, 215, 0); gtext(LW / 2 - 70, LH / 2 + 34, 2, "NEW BEST"); }
        rb->lcd_update();
        wait_key();
    }
    check_achievements();
    save_cfg();
    check_ending();
}

/* ------------------------------------------------------------------ */
/*  Menu principal                                                     */
/* ------------------------------------------------------------------ */
static void main_loop(void)
{
    char it[8][44], t[44];
    int sel = 0, r, i;
    while (1) {
        rb->snprintf(it[0], 44, "Play: %s @ %s", VH[sv.veh].name, MP[sv.map].name);
        rb->snprintf(it[1], 44, "Garage");
        rb->snprintf(it[2], 44, "Upgrades (%s)", VH[sv.veh].name);
        rb->snprintf(it[3], 44, "Maps");
        rb->snprintf(it[4], 44, "Trophies %d/%d", popcnt(sv.ach), NA);
        rb->snprintf(it[5], 44, "Stats");
        rb->snprintf(it[6], 44, "Settings");
        rb->snprintf(it[7], 44, "Quit");
        if (sv.ending)
            rb->snprintf(t, sizeof(t), "LEGEND %d  coins %d", 1 + sv.tot_dist / 5000, sv.coins);
        else
            rb->snprintf(t, sizeof(t), "HILL CLIMB  coins %d", sv.coins);
        r = run_menu(t, it, 8, sel);
        if (r < 0 || r == 7) return;
        sel = r;
        switch (r) {
        case 0:
            if (!controls_set()) {
                for (i = 0; i < NACT; i++) if (sv.btn[i] == 0) sv.btn[i] = learn(CNAME[i]);
                save_cfg();
            }
            play();
            break;
        case 1: garage(); check_achievements(); save_cfg(); break;
        case 2: upgrades(); check_achievements(); save_cfg(); break;
        case 3: maps(); check_achievements(); save_cfg(); break;
        case 4: trophies(); break;
        case 5: stats(); break;
        case 6: settings(); break;
        }
    }
}

enum plugin_status plugin_start(const void *parameter)
{
    (void)parameter;
    load_cfg();
    main_loop();
    save_cfg();
    return PLUGIN_OK;
}
/*
 * HILL CLIMB pour Rockbox (cible : FiiO M3K, 240x320)
 *
 *  - 5 voitures, 5 maps, 5 ameliorations par voiture, monnaie unique (pieces)
 *  - tricks avec notifications : backflip, frontflip, double/triple, air time, wheelie
 *  - 16 trophees, statistiques, meilleur score par map, tout sauvegarde
 *  - FIN : atteindre 1500 m sur chaque map => titre "LEGEND"... puis le jeu continue
 *    a l'infini (terrain sans fin, rang Legend qui monte avec la distance)
 *  - orientation reglable (portrait / paysage x2), touches apprises (n'importe quel bouton)
 *
 * Tout en entiers (pas de float) : virgule fixe 8.8
 */
#include "plugin.h"

#define SAVE_FILE ROCKBOX_DIR "/hillclimb.cfg"
#define MAGIC     0x48433033

#define FP     8
#define ONE    (1 << FP)
#define TN     512
#define TMASK  (TN - 1)
#define TSTEP  8

#define NV     5
#define NM     5
#define NUP    5
#define NA     16
#define MAXUP  6
#define NACT   3
#define GOAL   1500          /* metres a atteindre sur chaque map pour finir le jeu */

enum { A_GAS, A_BRAKE, A_PAUSE };
enum { O_PORT, O_LEFT, O_RIGHT };

/* ------------------------------------------------------------------ */
/*  Donnees du jeu                                                     */
/* ------------------------------------------------------------------ */
struct veh {
    const char *name;
    int price, bl, wr, eng, vmax, fuel, air, base;
    int r, g, b;
};
static const struct veh VH[NV] = {
    /* nom      prix  bl wr eng vmax fuel air base   couleur */
    { "Jeep",      0, 30,  8, 30, 6, 100, 5,  40, 220,  40,  40 },
    { "Moto",    800, 26,  7, 34, 7,  90, 8,  60,  40, 120, 220 },
    { "Truck",  2500, 36, 10, 42, 5, 140, 3,  80, 230, 150,  30 },
    { "Buggy",  5000, 30,  9, 38, 7, 110, 7, 100, 250, 200,  40 },
    { "Monster",9000, 40, 13, 48, 7, 160, 4, 130, 160,  40, 200 }
};

struct map {
    const char *name;
    int price, grav, grip, hill;
    int sky[3], top[3], dirt[3];
};
static const struct map MP[NM] = {
    { "Meadow",     0, 40, 100,  6, {135,206,235}, { 60,170, 60}, {120, 80, 40} },
    { "Desert",  1500, 40,  92,  8, {250,210,150}, {230,190, 90}, {190,130, 60} },
    { "Arctic",  4000, 40,  65,  8, {190,220,245}, {245,250,255}, {150,190,220} },
    { "Moon",    8000, 22, 100,  9, { 10, 10, 30}, {170,170,180}, {100,100,110} },
    { "Volcano",15000, 48,  85, 11, { 60, 20, 20}, { 90, 50, 40}, { 40, 25, 25} }
};

static const char *UNAME[NUP] = { "Engine", "Tires", "Fuel tank", "Air control", "Coin magnet" };

struct ach { const char *name; int reward; };
static const struct ach AC[NA] = {
    { "First backflip",      100 }, { "First frontflip",     100 },
    { "Double flip",         200 }, { "Triple flip",         500 },
    { "500 m in one run",    150 }, { "1000 m in one run",   400 },
    { "2500 m in one run",  1500 }, { "Drive 10000 m total", 500 },
    { "100 flips total",     800 }, { "Earn 2000 coins",     300 },
    { "Own 3 vehicles",      600 }, { "Unlock all maps",    3000 },
    { "Max an upgrade",      500 }, { "10 wheelies",         300 },
    { "5 s air time",        400 }, { "Legend (finish game)",5000 }
};

static const int MS[] = { 100, 250, 500, 750, 1000, 1500, 2000, 3000, 4000, 5000, 7500, 10000 };
#define NMS ((int)(sizeof(MS) / sizeof(MS[0])))

static const char *ONAME[3] = { "Portrait", "Land. top left", "Land. top right" };

/* ------------------------------------------------------------------ */
/*  Sauvegarde                                                         */
/* ------------------------------------------------------------------ */
struct save {
    int magic, orient, coins, veh, map, own_veh, own_map, ending, ach;
    int btn[NACT];
    int up[NV][NUP];
    int best[NM];
    int tot_dist, tot_back, tot_front, tot_wheel, tot_coins, runs, best_air, best_flips;
};
static struct save sv;

#define ISDOWN(h, c) ((c) != 0 && ((h) & (c)) == (c))
#define PUTS(x, y, s) rb->lcd_putsxy((x), (y), (const unsigned char *)(s))

static void defaults(void)
{
    int i, j;
    sv.magic = MAGIC; sv.orient = O_PORT; sv.coins = 0;
    sv.veh = 0; sv.map = 0; sv.own_veh = 1; sv.own_map = 1; sv.ending = 0; sv.ach = 0;
    for (i = 0; i < NACT; i++) sv.btn[i] = 0;
    for (i = 0; i < NV; i++) for (j = 0; j < NUP; j++) sv.up[i][j] = 0;
    for (i = 0; i < NM; i++) sv.best[i] = 0;
    sv.tot_dist = sv.tot_back = sv.tot_front = sv.tot_wheel = 0;
    sv.tot_coins = sv.runs = sv.best_air = sv.best_flips = 0;
}

static void save_cfg(void)
{
    int fd = rb->open(SAVE_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd >= 0) { rb->write(fd, &sv, sizeof(sv)); rb->close(fd); }
}

static void load_cfg(void)
{
    int fd;
    defaults();
    fd = rb->open(SAVE_FILE, O_RDONLY);
    if (fd >= 0) {
        if (rb->read(fd, &sv, sizeof(sv)) != (int)sizeof(sv) || sv.magic != MAGIC
            || sv.veh < 0 || sv.veh >= NV || sv.map < 0 || sv.map >= NM
            || sv.orient < 0 || sv.orient > 2)
            defaults();
        rb->close(fd);
    }
    sv.own_veh |= 1; sv.own_map |= 1;
}

/* ------------------------------------------------------------------ */
/*  Dessin avec rotation d'ecran                                       */
/* ------------------------------------------------------------------ */
static int LW, LH;

static void set_logical(void)
{
    if (sv.orient == O_PORT) { LW = LCD_WIDTH;  LH = LCD_HEIGHT; }
    else                     { LW = LCD_HEIGHT; LH = LCD_WIDTH;  }
}

static void setc(int r, int g, int b) { rb->lcd_set_foreground(LCD_RGBPACK(r, g, b)); }

static void rect(int x, int y, int w, int h)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > LW) w = LW - x;
    if (y + h > LH) h = LH - y;
    if (w <= 0 || h <= 0) return;
    switch (sv.orient) {
    case O_PORT: rb->lcd_fillrect(x, y, w, h); break;
    case O_LEFT: rb->lcd_fillrect(LCD_WIDTH - (y + h), x, h, w); break;
    default:     rb->lcd_fillrect(y, LCD_HEIGHT - (x + w), h, w); break;
    }
}

static int isqrt(int n)
{
    int r = 0, b = 1 << 30;
    if (n <= 0) return 0;
    while (b > n) b >>= 2;
    while (b) {
        if (n >= r + b) { n -= r + b; r = (r >> 1) + b; }
        else r >>= 1;
        b >>= 2;
    }
    return r;
}

static void disk(int cx, int cy, int r)
{
    int dy, dx;
    for (dy = -r; dy <= r; dy++) {
        dx = isqrt(r * r - dy * dy);
        rect(cx - dx, cy + dy, 2 * dx + 1, 1);
    }
}

static void thick_line(int x0, int y0, int x1, int y1, int t)
{
    int dx = x1 - x0, dy = y1 - y0, n, i, ay = dy < 0 ? -dy : dy;
    n = dx < 0 ? -dx : dx;
    if (ay > n) n = ay;
    if (n == 0) { rect(x0, y0, t, t); return; }
    for (i = 0; i <= n; i++)
        rect(x0 + dx * i / n - t / 2, y0 + dy * i / n - t / 2, t, t);
}

/* mini police 3x5 : chiffres et lettres (sans Q ni Z) */
static const char CH[] = "0123456789ABCDEFGHIJKLMNOPRSTUVWXY";
static const unsigned char GL[34][5] = {
    {7,5,5,5,7},{2,6,2,2,7},{7,1,7,4,7},{7,1,7,1,7},{5,5,7,1,1},
    {7,4,7,1,7},{7,4,7,5,7},{7,1,1,1,1},{7,5,7,5,7},{7,5,7,1,7},
    {2,5,7,5,5},{6,5,6,5,6},{7,4,4,4,7},{6,5,5,5,6},{7,4,7,4,7},
    {7,4,6,4,4},{7,4,5,5,7},{5,5,7,5,5},{7,2,2,2,7},{1,1,1,5,2},
    {5,5,6,5,5},{4,4,4,4,7},{5,7,7,5,5},{6,5,5,5,5},{7,5,5,5,7},
    {7,5,7,4,4},{6,5,6,5,5},{7,4,7,1,7},{7,2,2,2,2},{5,5,5,5,7},
    {5,5,5,5,2},{5,5,7,7,5},{5,5,2,5,5},{5,5,2,2,2}
};

static void gtext(int x, int y, int s, const char *t)
{
    int i, r, c, k;
    for (; *t; t++) {
        k = -1;
        for (i = 0; CH[i]; i++) if (CH[i] == *t) { k = i; break; }
        if (k >= 0)
            for (r = 0; r < 5; r++)
                for (c = 0; c < 3; c++)
                    if (GL[k][r] & (4 >> c)) rect(x + c * s, y + r * s, s, s);
        x += 4 * s;
    }
}

static int slen(const char *s) { int n = 0; while (s[n]) n++; return n; }

/* ------------------------------------------------------------------ */
/*  Parametres de la partie (voiture + map + ameliorations)            */
/* ------------------------------------------------------------------ */
static int BLv, WRv, GRAVv, ENG, VMAX, GRIP, TQ, MAG, HILL, fmaxv;

static void setup_params(void)
{
    const struct veh *v = &VH[sv.veh];
    const struct map *m = &MP[sv.map];
    int *u = sv.up[sv.veh];
    BLv = v->bl; WRv = v->wr; GRAVv = m->grav; HILL = m->hill;
    ENG = v->eng + 6 * u[0];
    VMAX = (v->vmax << FP) + 64 * u[0];
    GRIP = m->grip + 8 * u[1];
    if (GRIP > 130) GRIP = 130;
    fmaxv = (v->fuel + 25 * u[2]) * 256;
    TQ = v->air * 2 + 3 * u[3];
    MAG = 18 + 5 * u[4];
}

/* ------------------------------------------------------------------ */
/*  Terrain                                                            */
/* ------------------------------------------------------------------ */
static short H[TN];
static int tgen, t_hq, t_sl, t_target, t_seg, t_ramp;
static unsigned t_rng;

static unsigned rnd(void)
{
    t_rng = t_rng * 1664525u + 1013904223u;
    return t_rng >> 8;
}

static unsigned hsh(unsigned i)
{
    i ^= i >> 16; i *= 0x7feb352dU;
    i ^= i >> 15; i *= 0x846ca68bU;
    i ^= i >> 16;
    return i;
}

static void terrain_init(unsigned seed)
{
    t_rng = seed; t_hq = 0; t_sl = 0; t_target = 0; t_seg = 0; t_ramp = 0; tgen = -1;
}

static void gen_next(void)
{
    int i = ++tgen, m;
    if (i < 40) { H[i & TMASK] = 0; t_hq = 0; return; }
    if (t_ramp > 0) {                       /* tremplin : montee puis chute, bosses arrondies */
        t_ramp--;
        t_target = (t_ramp >= 12) ? 12 + 16 * GRIP / 100 : (t_ramp >= 4) ? -14 : 0;
        t_seg = 2;
    } else if (--t_seg <= 0) {
        if (i > 100 && rnd() % 6 == 0) {
            t_ramp = 20; t_seg = 2; t_target = 12 + 16 * GRIP / 100;
        } else {
            m = HILL + i / 120;               /* de plus en plus dur, sans limite de distance */
            if (m > 26) m = 26;
            t_target = (int)(rnd() % (unsigned)(2 * m + 1)) - m;
            t_target -= (t_hq >> 2) / 40;
            t_seg = 8 + (int)(rnd() % 20);
        }
    }
    if (t_sl < t_target) t_sl += 1 + (t_target - t_sl) / 4;
    else if (t_sl > t_target) t_sl -= 1 + (t_sl - t_target) / 4;
    t_hq += t_sl;
    H[i & TMASK] = (short)(t_hq >> 2);
}

static int ground_at(int xfp, int *slope)
{
    int px = xfp >> FP, i, f, h0, h1;
    if (px < 0) px = 0;
    i = px / TSTEP; f = px % TSTEP;
    h0 = H[i & TMASK]; h1 = H[(i + 1) & TMASK];
    if (slope) *slope = (h1 - h0) * 32;
    return (h0 * (TSTEP - f) + h1 * f) * 32;
}

/* ------------------------------------------------------------------ */
/*  Etat de la voiture et de la partie                                 */
/* ------------------------------------------------------------------ */
static int X[2], Y[2], PX[2], PY[2], CON[2];
static int fuel, runcoins, camx, camy, paused;
static unsigned seedh;
static int taken[32], ntaken;

/* tricks */
static int pdx, pdy, airfr, airang, whfr, whdone;
static int pend_flips, pend_air, pend_wheelie;
static int run_back, run_front, run_wheel, run_maxflip, run_bestair, ms_i;

/* notifications */
#define NQ 4
static char nq[NQ][28];
static int nqn, nqt;

static void notify(const char *s)
{
    if (nqn < NQ) { rb->snprintf(nq[nqn], sizeof(nq[0]), "%s", s); nqn++; }
}

static void nq_tick(void)
{
    int i;
    if (!nqn) return;
    if (nqt <= 0) nqt = 70;
    if (--nqt <= 0) {
        for (i = 0; i < nqn - 1; i++) rb->snprintf(nq[i], sizeof(nq[0]), "%s", nq[i + 1]);
        nqn--; nqt = 0;
    }
}

static int is_coin(int i)
{
    return i >= 12 && (hsh((unsigned)(i / 3) ^ seedh) & 15) == 0;
}
static int is_fuel(int i)
{
    return i >= 30 && !is_coin(i) &&
           (hsh((unsigned)i * 7919u ^ seedh ^ 0x9e37u) % 500) == 0;
}
static int was_taken(int key)
{
    int k;
    for (k = 0; k < 32; k++) if (taken[k] == key) return 1;
    return 0;
}
static void take(int key) { taken[ntaken++ & 31] = key; }

static void constrain(void)
{
    int dx = X[1] - X[0], dy = Y[1] - Y[0];
    int d = isqrt((dx >> 4) * (dx >> 4) + (dy >> 4) * (dy >> 4)) << 4;
    int diff, cx, cy;
    if (d <= 0) return;
    diff = d - (BLv << FP);
    cx = dx * diff / (2 * d);
    cy = dy * diff / (2 * d);
    X[0] += cx; Y[0] += cy; X[1] -= cx; Y[1] -= cy;
}

static void collide(void)
{
    int k, s, g, rv, vx;
    for (k = 0; k < 2; k++) {
        g = ground_at(X[k], &s);
        rv = (WRv << FP) + ((WRv << FP) * ((s * s) >> FP)) / 512;
        if (Y[k] + rv >= g) {
            vx = X[k] - PX[k];
            Y[k] = g - rv;
            PY[k] = Y[k] - ((vx * s) >> FP);
            CON[k] = 1;
        } else CON[k] = 0;
    }
}

static void physics(int gas, int brake)
{
    int k, it, s, vx, vy, ax, ay, f, t, mn, sg;
    int cnt = CON[0] + CON[1];
    int rdx = X[1] - X[0], rdy = Y[1] - Y[0];
    int rd = isqrt((rdx >> 4) * (rdx >> 4) + (rdy >> 4) * (rdy >> 4)) << 4;
    int pnx = 0, pny = 0;                      /* normale "vers le haut" de la barre (8.8) */
    if (rd > 0) { pnx = rdy * ONE / rd; pny = -rdx * ONE / rd; }
    for (k = 0; k < 2; k++) {
        vx = X[k] - PX[k];
        vy = Y[k] - PY[k];
        ax = 0; ay = GRAVv;
        vx -= vx >> 7;
        vy -= vy >> 8;
        if (CON[k]) {
            ground_at(X[k], &s);
            ax += GRAVv * s / (ONE + ((s * s) >> FP));
            ax = ax * 100 / GRIP;                      /* glisse sur la glace */
            if (gas && fuel > 0) {
                f = ONE - (vx * ONE) / VMAX;
                if (f < 0) f = 0;
                ax += (ENG * f / ONE) * GRIP / 100;
            }
            if (brake) {
                if (vx > 64) vx -= (vx >> 3) + 4;
                else if (vx > -VMAX / 3) ax -= ENG / 2;
            }
        }
        if (cnt < 2) {      /* rotation : force perpendiculaire a la barre, pleine en l'air */
            t = cnt == 0 ? TQ : TQ / 2;
            sg = (k == 1) ? 1 : -1;               /* avant monte / arriere descend (gaz) */
            if (gas && fuel > 0) { ax += sg * t * pnx / ONE; ay += sg * t * pny / ONE; }
            if (brake)           { ax -= sg * t * pnx / ONE; ay -= sg * t * pny / ONE; }
        }
        PX[k] = X[k]; PY[k] = Y[k];
        X[k] += vx + ax;
        Y[k] += vy + ay;
    }
    for (it = 0; it < 3; it++) { constrain(); collide(); }
    mn = (tgen - TN + 8) * TSTEP;
    if (mn < 40) mn = 40;
    mn <<= FP;
    for (k = 0; k < 2; k++)
        if (X[k] < mn) { X[k] = mn; PX[k] = mn; }
}

static void pickups(void)
{
    int mx = ((X[0] + X[1]) / 2) >> FP, my = ((Y[0] + Y[1]) / 2) >> FP;
    int i0 = mx / TSTEP, i, wx, wy, dx, dy;
    for (i = i0 - 7; i <= i0 + 7; i++) {
        if (i < 0) continue;
        wx = i * TSTEP;
        wy = (ground_at(wx << FP, 0) >> FP) - 22;
        dx = wx - mx; dy = wy - my;
        if (dx * dx + dy * dy > MAG * MAG) continue;
        if (is_coin(i) && !was_taken(i * 2)) { take(i * 2); runcoins += 5; }
        else if (is_fuel(i) && !was_taken(i * 2 + 1)) {
            take(i * 2 + 1);
            fuel += 40 * 256;
            if (fuel > fmaxv) fuel = fmaxv;
        }
    }
}

static int head_crash(void)
{
    int dx = X[1] - X[0], dy = Y[1] - Y[0];
    int d = isqrt((dx >> 4) * (dx >> 4) + (dy >> 4) * (dy >> 4)) << 4;
    int hx, hy;
    if (d <= 0) return 0;
    hx = (X[0] + X[1]) / 2 + (dy * (16 << FP)) / d;
    hy = (Y[0] + Y[1]) / 2 - (dx * (16 << FP)) / d;
    return hy + (3 << FP) > ground_at(hx, 0);
}

static int dist_m(void)
{
    int d = ((X[0] >> FP) - 100) / 20;
    return d < 0 ? 0 : d;
}

/* ------------------------------------------------------------------ */
/*  Tricks : rotation cumulee en l'air (backflip / frontflip)          */
/* ------------------------------------------------------------------ */
static void tricks_update(void)
{
    int dx = X[1] - X[0], dy = Y[1] - Y[0], cr, dt, inc = 0, fl, a;
    int air = (!CON[0] && !CON[1]);
    if (pdx || pdy) {
        cr = (pdx >> 5) * (dy >> 5) - (pdy >> 5) * (dx >> 5);
        dt = (pdx >> 5) * (dx >> 5) + (pdy >> 5) * (dy >> 5);
        if (dt > 0) inc = cr * 256 / dt;      /* angle en 1/256 rad, <0 = nez en haut */
    }
    pdx = dx; pdy = dy;
    if (air) { airfr++; airang += inc; }
    else {
        if (airfr >= 12) {
            a = airang < 0 ? -airang : airang;
            fl = (a + 400) / 1608;            /* 1608 = un tour complet */
            if (fl >= 1) pend_flips = airang < 0 ? -fl : fl;
            if (airfr >= 100) pend_air = airfr;
        }
        airfr = 0; airang = 0;
    }
    if (CON[0] && !CON[1]) {
        if (++whfr >= 75 && !whdone) { whdone = 1; pend_wheelie = 1; }
    } else { whfr = 0; whdone = 0; }
}

static void commit_tricks(void)
{
    char b[28];
    int n, reward, secs;
    if (pend_flips) {
        n = pend_flips < 0 ? -pend_flips : pend_flips;
        reward = n * 25 + (n - 1) * 25;
        rb->snprintf(b, sizeof(b), "%s%s %d",
                     n == 1 ? "" : n == 2 ? "DOUBLE " : n == 3 ? "TRIPLE " : "MEGA ",
                     pend_flips < 0 ? "BACKFLIP" : "FRONTFLIP", reward);
        notify(b);
        runcoins += reward;
        if (pend_flips < 0) run_back += n; else run_front += n;
        if (n > run_maxflip) run_maxflip = n;
    }
    if (pend_air) {
        secs = pend_air / 50; reward = secs * 5;
        rb->snprintf(b, sizeof(b), "AIR %dS %d", secs, reward);
        notify(b);
        runcoins += reward;
        if (pend_air > run_bestair) run_bestair = pend_air;
    }
    if (pend_wheelie) {
        notify("WHEELIE 10");
        runcoins += 10; run_wheel++;
    }
    pend_flips = pend_air = pend_wheelie = 0;
}

/* ------------------------------------------------------------------ */
/*  Affichage                                                          */
/* ------------------------------------------------------------------ */
static void draw_frame(void)
{
    const struct veh *v = &VH[sv.veh];
    const struct map *m = &MP[sv.map];
    int sx, g, i, i0, i1, wx, wy, w, s, len;
    int rx, ry, fx, fy, ox, oy, mx, my, hx, hy;
    char buf[28];

    setc(m->sky[0], m->sky[1], m->sky[2]);
    rect(0, 0, LW, LH);

    for (sx = 0; sx < LW; sx += 2) {
        g = (ground_at((camx + sx) << FP, 0) >> FP) - camy;
        if (g >= LH) continue;
        if (g < 0) g = 0;
        setc(m->dirt[0], m->dirt[1], m->dirt[2]);
        rect(sx, g + 3, 2, LH - g - 3);
        setc(m->top[0], m->top[1], m->top[2]);
        rect(sx, g, 2, 3);
    }

    i0 = camx / TSTEP - 1; if (i0 < 0) i0 = 0;
    i1 = (camx + LW) / TSTEP + 1;
    for (i = i0; i <= i1; i++) {
        if (is_coin(i) && !was_taken(i * 2)) {
            wx = i * TSTEP; wy = (ground_at(wx << FP, 0) >> FP) - 22;
            setc(255, 215, 0);
            disk(wx - camx, wy - camy, 5);
        } else if (is_fuel(i) && !was_taken(i * 2 + 1)) {
            wx = i * TSTEP; wy = (ground_at(wx << FP, 0) >> FP) - 22;
            setc(200, 30, 30);
            rect(wx - camx - 5, wy - camy - 6, 10, 12);
            setc(255, 255, 255);
            rect(wx - camx - 2, wy - camy - 3, 4, 4);
        }
    }

    rx = (X[0] >> FP) - camx; ry = (Y[0] >> FP) - camy;
    fx = (X[1] >> FP) - camx; fy = (Y[1] >> FP) - camy;
    ox = ((fy - ry) * 6) / BLv;
    oy = (-(fx - rx) * 6) / BLv;
    setc(v->r, v->g, v->b);
    thick_line(rx + ox, ry + oy, fx + ox, fy + oy, 6);
    mx = (rx + fx) / 2; my = (ry + fy) / 2;
    hx = mx + ((fy - ry) * 16) / BLv;
    hy = my - ((fx - rx) * 16) / BLv;
    setc(40, 60, 200);
    thick_line(mx + ox, my + oy, hx, hy, 3);
    setc(240, 200, 160);
    disk(hx, hy, 4);
    setc(20, 20, 20);
    disk(rx, ry, WRv);
    disk(fx, fy, WRv);
    setc(150, 150, 150);
    disk(rx, ry, WRv / 2);
    disk(fx, fy, WRv / 2);

    /* HUD */
    w = LW / 3;
    setc(255, 255, 255);
    rect(4, 4, w + 4, 10);
    setc(60, 60, 60);
    rect(6, 6, w, 6);
    setc(fuel < 20 * 256 ? 230 : 60, fuel < 20 * 256 ? 50 : 200, 50);
    rect(6, 6, (int)((long)fuel * w / fmaxv), 6);
    setc(255, 255, 255);
    rb->snprintf(buf, sizeof(buf), "%dM", dist_m());
    gtext(4, 18, 2, buf);
    setc(255, 215, 0);
    disk(LW - 60, 11, 5);
    setc(255, 255, 255);
    rb->snprintf(buf, sizeof(buf), "%d", runcoins);
    gtext(LW - 50, 6, 2, buf);

    /* notification (trick, jalon...) */
    if (nqn > 0) {
        len = slen(nq[0]);
        s = (len * 8 <= LW - 8) ? 2 : 1;
        w = len * 4 * s;
        setc(0, 0, 0);
        rect(LW / 2 - w / 2 - 4, 44, w + 8, 5 * s + 8);
        setc(255, 215, 0);
        gtext(LW / 2 - w / 2, 48, s, nq[0]);
    }

    if (paused) {
        setc(0, 0, 0);
        rect(LW / 2 - 50, LH / 2 - 20, 100, 40);
        setc(255, 255, 255);
        gtext(LW / 2 - 30, LH / 2 - 8, 3, "PAUSE");
    }
}

/* ------------------------------------------------------------------ */
/*  Menus (portrait, touches standard Rockbox)                         */
/* ------------------------------------------------------------------ */
static void ui_clear(void)
{
    rb->lcd_set_background(LCD_RGBPACK(255, 255, 255));
    rb->lcd_set_foreground(LCD_RGBPACK(0, 0, 0));
    rb->lcd_set_drawmode(DRMODE_SOLID);
    rb->lcd_clear_display();
}

static int run_menu(const char *title, char it[][44], int n, int sel)
{
    int fh = 8, fw, i, act;
    char line[52];
    rb->lcd_getstringsize((const unsigned char *)"A", &fw, &fh);
    fh += 3;
    if (sel < 0 || sel >= n) sel = 0;
    while (1) {
        ui_clear();
        PUTS(2, 2, title);
        for (i = 0; i < n; i++) {
            rb->snprintf(line, sizeof(line), "%s%s", i == sel ? "> " : "  ", it[i]);
            PUTS(2, 2 + fh * (i + 2), line);
        }
        rb->lcd_update();
        act = rb->get_action(CONTEXT_STD, TIMEOUT_BLOCK);
        switch (act) {
        case ACTION_STD_PREV:
        case ACTION_STD_PREVREPEAT: sel = (sel + n - 1) % n; break;
        case ACTION_STD_NEXT:
        case ACTION_STD_NEXTREPEAT: sel = (sel + 1) % n; break;
        case ACTION_STD_OK:         return sel;
        case ACTION_STD_CANCEL:
        case ACTION_STD_MENU:       return -1;
        default: break;
        }
    }
}

static void text_page(const char **lines, int n)
{
    int fh = 8, fw, i, act;
    rb->lcd_getstringsize((const unsigned char *)"A", &fw, &fh);
    fh += 4;
    ui_clear();
    for (i = 0; i < n; i++) PUTS(4, 6 + fh * i, lines[i]);
    rb->lcd_update();
    do act = rb->get_action(CONTEXT_STD, TIMEOUT_BLOCK);
    while (act != ACTION_STD_OK && act != ACTION_STD_CANCEL && act != ACTION_STD_MENU);
}

static int learn(const char *name)
{
    char b[48];
    int ev, code, t = 0;
    ui_clear();
    PUTS(4, 6, "Press the button");
    rb->snprintf(b, sizeof(b), "for:  %s", name);
    PUTS(4, 24, b);
    rb->lcd_update();
    while (rb->button_status() && t++ < 100) rb->sleep(HZ / 20);
    while (1) {
        ev = rb->button_get(true);
        if (ev == BUTTON_NONE || (ev & BUTTON_REL)) continue;
        code = ev & ~(BUTTON_REPEAT | BUTTON_REL);
        if (code == 0) continue;
        t = 0;
        while (rb->button_status() && t++ < 100) rb->sleep(HZ / 20);
        return code;
    }
}

static int controls_set(void)
{
    int i;
    for (i = 0; i < NACT; i++) if (sv.btn[i] == 0) return 0;
    return 1;
}

static const char *CNAME[NACT] = { "Gas", "Brake", "Pause" };

static void controls_menu(void)
{
    char it[NACT + 2][44];
    int sel = 0, i, r;
    while (1) {
        for (i = 0; i < NACT; i++) {
            if (sv.btn[i]) rb->snprintf(it[i], 44, "%s: 0x%x", CNAME[i], sv.btn[i]);
            else           rb->snprintf(it[i], 44, "%s: (not set)", CNAME[i]);
        }
        rb->snprintf(it[NACT], 44, "Set all");
        rb->snprintf(it[NACT + 1], 44, "Back");
        r = run_menu("CONTROLS", it, NACT + 2, sel);
        if (r < 0 || r == NACT + 1) break;
        sel = r;
        if (r == NACT) { for (i = 0; i < NACT; i++) sv.btn[i] = learn(CNAME[i]); }
        else sv.btn[r] = learn(CNAME[r]);
        save_cfg();
    }
}

/* ------------------------------------------------------------------ */
/*  Progression : trophees, fin, statistiques                          */
/* ------------------------------------------------------------------ */
static int bestany(void)
{
    int i, b = 0;
    for (i = 0; i < NM; i++) if (sv.best[i] > b) b = sv.best[i];
    return b;
}
static int popcnt(int v) { int n = 0; while (v) { n += v & 1; v >>= 1; } return n; }

static int ach_test(int i)
{
    int j, k;
    switch (i) {
    case 0:  return sv.tot_back >= 1;
    case 1:  return sv.tot_front >= 1;
    case 2:  return sv.best_flips >= 2;
    case 3:  return sv.best_flips >= 3;
    case 4:  return bestany() >= 500;
    case 5:  return bestany() >= 1000;
    case 6:  return bestany() >= 2500;
    case 7:  return sv.tot_dist >= 10000;
    case 8:  return sv.tot_back + sv.tot_front >= 100;
    case 9:  return sv.tot_coins >= 2000;
    case 10: return popcnt(sv.own_veh) >= 3;
    case 11: return popcnt(sv.own_map) >= NM;
    case 12:
        for (j = 0; j < NV; j++) for (k = 0; k < NUP; k++)
            if (sv.up[j][k] >= MAXUP) return 1;
        return 0;
    case 13: return sv.tot_wheel >= 10;
    case 14: return sv.best_air >= 250;
    case 15: return sv.ending;
    }
    return 0;
}

static int goal_maps(void)
{
    int i, n = 0;
    for (i = 0; i < NM; i++) if (sv.best[i] >= GOAL) n++;
    return n;
}

static int completion(void)
{
    int j, k, got, total = (NV - 1) + (NM - 1) + NV * NUP * MAXUP + NA;
    got = (popcnt(sv.own_veh) - 1) + (popcnt(sv.own_map) - 1) + popcnt(sv.ach);
    for (j = 0; j < NV; j++) for (k = 0; k < NUP; k++) got += sv.up[j][k];
    return got * 100 / total;
}

/* verifie les trophees : cree des messages, ajoute les recompenses */
static void check_achievements(void)
{
    int i;
    char b[64];
    for (i = 0; i < NA; i++) {
        if (!(sv.ach & (1 << i)) && ach_test(i)) {
            sv.ach |= 1 << i;
            sv.coins += AC[i].reward;
            rb->snprintf(b, sizeof(b), "Trophy: %s  +%d", AC[i].name, AC[i].reward);
            rb->splash(HZ * 2, b);
        }
    }
}

static void show_ending(void)
{
    static const char *l[] = {
        "CONGRATULATIONS !",
        "",
        "You reached 1500 m on",
        "every single map.",
        "",
        "You are now a",
        "HILL CLIMB LEGEND.",
        "",
        "The hills never end:",
        "keep climbing to raise",
        "your Legend rank,",
        "and chase the last",
        "trophies and upgrades.",
        "",
        "[OK] to continue"
    };
    text_page(l, 15);
}

static void check_ending(void)
{
    if (!sv.ending && goal_maps() >= NM) {
        sv.ending = 1;
        check_achievements();       /* donne la recompense du trophee Legend */
        save_cfg();
        show_ending();
    }
}

static void trophies(void)
{
    char it[NA][44], t[44];
    int i, r, sel = 0;
    while (1) {
        for (i = 0; i < NA; i++)
            rb->snprintf(it[i], 44, "[%c] %s", (sv.ach & (1 << i)) ? 'x' : ' ', AC[i].name);
        rb->snprintf(t, sizeof(t), "TROPHIES %d/%d", popcnt(sv.ach), NA);
        r = run_menu(t, it, NA, sel);
        if (r < 0) return;
        sel = r;
        rb->snprintf(t, sizeof(t), "%s: reward %d", AC[r].name, AC[r].reward);
        rb->splash(HZ * 2, t);
    }
}

static void stats(void)
{
    char it[12][44];
    int n = 0;
    rb->snprintf(it[n++], 44, "Completion: %d%%", completion());
    rb->snprintf(it[n++], 44, "Legend goal: %d/%d maps", goal_maps(), NM);
    rb->snprintf(it[n++], 44, "Runs: %d", sv.runs);
    rb->snprintf(it[n++], 44, "Distance: %d m", sv.tot_dist);
    rb->snprintf(it[n++], 44, "Coins earned: %d", sv.tot_coins);
    rb->snprintf(it[n++], 44, "Backflips: %d", sv.tot_back);
    rb->snprintf(it[n++], 44, "Frontflips: %d", sv.tot_front);
    rb->snprintf(it[n++], 44, "Wheelies: %d", sv.tot_wheel);
    rb->snprintf(it[n++], 44, "Best air: %d.%d s", sv.best_air / 50, (sv.best_air % 50) * 2 / 10);
    rb->snprintf(it[n++], 44, "Best flips in a jump: %d", sv.best_flips);
    rb->snprintf(it[n++], 44, "Back");
    run_menu("STATS", it, n, 0);
}

/* ------------------------------------------------------------------ */
/*  Garage, maps, ameliorations                                        */
/* ------------------------------------------------------------------ */
static void garage(void)
{
    char it[NV][44], t[44];
    int i, r, sel = sv.veh;
    while (1) {
        for (i = 0; i < NV; i++) {
            if (sv.own_veh & (1 << i))
                rb->snprintf(it[i], 44, "[%c] %s", i == sv.veh ? '*' : ' ', VH[i].name);
            else
                rb->snprintf(it[i], 44, "[$] %s  %d", VH[i].name, VH[i].price);
        }
        rb->snprintf(t, sizeof(t), "GARAGE  coins %d", sv.coins);
        r = run_menu(t, it, NV, sel);
        if (r < 0) return;
        sel = r;
        if (sv.own_veh & (1 << r)) sv.veh = r;
        else if (sv.coins >= VH[r].price) {
            sv.coins -= VH[r].price;
            sv.own_veh |= 1 << r;
            sv.veh = r;
            rb->splash(HZ, "Purchased!");
        } else rb->splash(HZ, "Not enough coins");
        save_cfg();
    }
}

static void maps(void)
{
    char it[NM][44], t[44];
    int i, r, sel = sv.map;
    while (1) {
        for (i = 0; i < NM; i++) {
            if (sv.own_map & (1 << i))
                rb->snprintf(it[i], 44, "[%c] %s  best %dm", i == sv.map ? '*' : ' ',
                             MP[i].name, sv.best[i]);
            else
                rb->snprintf(it[i], 44, "[$] %s  %d", MP[i].name, MP[i].price);
        }
        rb->snprintf(t, sizeof(t), "MAPS  coins %d", sv.coins);
        r = run_menu(t, it, NM, sel);
        if (r < 0) return;
        sel = r;
        if (sv.own_map & (1 << r)) sv.map = r;
        else if (sv.coins >= MP[r].price) {
            sv.coins -= MP[r].price;
            sv.own_map |= 1 << r;
            sv.map = r;
            rb->splash(HZ, "Unlocked!");
        } else rb->splash(HZ, "Not enough coins");
        save_cfg();
    }
}

static int up_cost(int veh, int lvl) { return VH[veh].base * (lvl + 1) * (lvl + 1); }

static void upgrades(void)
{
    char it[NUP + 1][44], t[44];
    int i, r, sel = 0, c;
    while (1) {
        for (i = 0; i < NUP; i++) {
            if (sv.up[sv.veh][i] >= MAXUP)
                rb->snprintf(it[i], 44, "%s L%d/%d MAX", UNAME[i], sv.up[sv.veh][i], MAXUP);
            else
                rb->snprintf(it[i], 44, "%s L%d/%d  %d", UNAME[i], sv.up[sv.veh][i], MAXUP,
                             up_cost(sv.veh, sv.up[sv.veh][i]));
        }
        rb->snprintf(it[NUP], 44, "Back");
        rb->snprintf(t, sizeof(t), "%s  coins %d", VH[sv.veh].name, sv.coins);
        r = run_menu(t, it, NUP + 1, sel);
        if (r < 0 || r == NUP) return;
        sel = r;
        if (sv.up[sv.veh][r] >= MAXUP) { rb->splash(HZ, "Already max"); continue; }
        c = up_cost(sv.veh, sv.up[sv.veh][r]);
        if (sv.coins >= c) { sv.coins -= c; sv.up[sv.veh][r]++; save_cfg(); }
        else rb->splash(HZ, "Not enough coins");
    }
}

static void settings(void)
{
    char it[4][44], c[2][44];
    int r, sel = 0;
    while (1) {
        rb->snprintf(it[0], 44, "View: %s", ONAME[sv.orient]);
        rb->snprintf(it[1], 44, "Controls");
        rb->snprintf(it[2], 44, "Erase save");
        rb->snprintf(it[3], 44, "Back");
        r = run_menu("SETTINGS", it, 4, sel);
        if (r < 0 || r == 3) return;
        sel = r;
        if (r == 0) { sv.orient = (sv.orient + 1) % 3; save_cfg(); }
        else if (r == 1) controls_menu();
        else {
            rb->snprintf(c[0], 44, "No");
            rb->snprintf(c[1], 44, "Yes, erase everything");
            if (run_menu("ERASE SAVE ?", c, 2, 0) == 1) { defaults(); save_cfg(); }
        }
    }
}

/* ------------------------------------------------------------------ */
/*  Une partie                                                         */
/* ------------------------------------------------------------------ */
static void wait_key(void)
{
    int ev;
    rb->sleep(HZ);
    while (rb->button_status()) rb->sleep(HZ / 20);
    while (!rb->button_status()) {
        while ((ev = rb->button_get(false)) != BUTTON_NONE) rb->default_event_handler(ev);
        rb->sleep(HZ / 20);
    }
    while (rb->button_status()) rb->sleep(HZ / 20);
}

static void play(void)
{
    int i, held, gas, brake, pz, ev, s, target;
    int pprev = 0, stuck = 0, overt = 0, over = 0, manual = 0, vx;
    int dist, gain, newbest, d;
    long next, now;
    char buf[32];

    set_logical();
    setup_params();
    seedh = (unsigned)*rb->current_tick * 2654435761u + 977u;
    terrain_init(seedh);
    for (i = 0; i < 80; i++) gen_next();
    for (i = 0; i < 32; i++) taken[i] = -1;
    ntaken = 0; runcoins = 0; paused = 0;
    pdx = pdy = airfr = airang = whfr = whdone = 0;
    pend_flips = pend_air = pend_wheelie = 0;
    run_back = run_front = run_wheel = run_maxflip = run_bestair = ms_i = 0;
    nqn = 0; nqt = 0;
    X[0] = 100 << FP; X[1] = (100 + BLv) << FP;
    for (i = 0; i < 2; i++) {
        Y[i] = ground_at(X[i], &s) - (WRv << FP);
        PX[i] = X[i]; PY[i] = Y[i]; CON[i] = 1;
    }
    fuel = fmaxv;
    camx = 100 - LW / 3;
    camy = (Y[0] >> FP) - LH * 55 / 100;

    rb->backlight_ignore_timeout();
    next = *rb->current_tick;

    while (1) {
        while ((ev = rb->button_get(false)) != BUTTON_NONE)
            rb->default_event_handler(ev);
        held = rb->button_status();
        gas   = ISDOWN(held, sv.btn[A_GAS]);
        brake = ISDOWN(held, sv.btn[A_BRAKE]);
        pz    = ISDOWN(held, sv.btn[A_PAUSE]);
        if (pz && !pprev && !over) paused = !paused;
        pprev = pz;
        if (paused && brake) { manual = 1; break; }

        if (!paused && !over) {
            physics(gas, brake);
            tricks_update();
            fuel -= gas ? 10 : 2;
            if (fuel < 0) fuel = 0;
            pickups();
            if (head_crash()) { over = 1; pend_flips = pend_air = pend_wheelie = 0; }
            else commit_tricks();
            d = dist_m();
            while (ms_i < NMS && d >= MS[ms_i]) {
                rb->snprintf(buf, sizeof(buf), "%d M %d", MS[ms_i], MS[ms_i] / 20);
                notify(buf);
                runcoins += MS[ms_i] / 20;
                ms_i++;
            }
            vx = X[0] - PX[0]; if (vx < 0) vx = -vx;
            if (fuel <= 0 && vx < 30) stuck++; else stuck = 0;
            if (stuck > 100) over = 1;
            nq_tick();
        }
        if (over && ++overt > 40) break;

        while (tgen < (camx + LW) / TSTEP + 12) gen_next();
        camx = (X[0] >> FP) - LW / 3;
        if (camx < 0) camx = 0;
        target = ((Y[0] + Y[1]) / 2 >> FP) - LH * 55 / 100;
        camy += (target - camy) / 6;

        draw_frame();
        rb->lcd_update();

        next += 2;
        now = *rb->current_tick;
        if (now < next) rb->sleep(next - now);
        else next = now;
    }

    rb->backlight_use_settings();

    /* bilan de la partie */
    dist = dist_m();
    gain = runcoins + dist / 10;
    newbest = dist > sv.best[sv.map];
    sv.coins += gain;
    sv.tot_coins += gain;
    sv.tot_dist += dist;
    sv.tot_back += run_back; sv.tot_front += run_front; sv.tot_wheel += run_wheel;
    sv.runs++;
    if (newbest) sv.best[sv.map] = dist;
    if (run_bestair > sv.best_air) sv.best_air = run_bestair;
    if (run_maxflip > sv.best_flips) sv.best_flips = run_maxflip;
    save_cfg();

    if (!manual) {
        paused = 0; nqn = 0;
        draw_frame();
        setc(0, 0, 0);
        rect(LW / 2 - 78, LH / 2 - 52, 156, 108);
        setc(255, 255, 255);
        gtext(LW / 2 - 36, LH / 2 - 44, 2, "GAME OVER");
        rb->snprintf(buf, sizeof(buf), "DIST %dM", dist);
        gtext(LW / 2 - 70, LH / 2 - 22, 2, buf);
        rb->snprintf(buf, sizeof(buf), "COINS %d", gain);
        gtext(LW / 2 - 70, LH / 2 - 4, 2, buf);
        rb->snprintf(buf, sizeof(buf), "BEST %dM", sv.best[sv.map]);
        gtext(LW / 2 - 70, LH / 2 + 14, 2, buf);
        if (newbest) { setc(255, 215, 0); gtext(LW / 2 - 70, LH / 2 + 34, 2, "NEW BEST"); }
        rb->lcd_update();
        wait_key();
    }
    check_achievements();
    save_cfg();
    check_ending();
}

/* ------------------------------------------------------------------ */
/*  Menu principal                                                     */
/* ------------------------------------------------------------------ */
static void main_loop(void)
{
    char it[8][44], t[44];
    int sel = 0, r, i;
    while (1) {
        rb->snprintf(it[0], 44, "Play: %s @ %s", VH[sv.veh].name, MP[sv.map].name);
        rb->snprintf(it[1], 44, "Garage");
        rb->snprintf(it[2], 44, "Upgrades (%s)", VH[sv.veh].name);
        rb->snprintf(it[3], 44, "Maps");
        rb->snprintf(it[4], 44, "Trophies %d/%d", popcnt(sv.ach), NA);
        rb->snprintf(it[5], 44, "Stats");
        rb->snprintf(it[6], 44, "Settings");
        rb->snprintf(it[7], 44, "Quit");
        if (sv.ending)
            rb->snprintf(t, sizeof(t), "LEGEND %d  coins %d", 1 + sv.tot_dist / 5000, sv.coins);
        else
            rb->snprintf(t, sizeof(t), "HILL CLIMB  coins %d", sv.coins);
        r = run_menu(t, it, 8, sel);
        if (r < 0 || r == 7) return;
        sel = r;
        switch (r) {
        case 0:
            if (!controls_set()) {
                for (i = 0; i < NACT; i++) if (sv.btn[i] == 0) sv.btn[i] = learn(CNAME[i]);
                save_cfg();
            }
            play();
            break;
        case 1: garage(); check_achievements(); save_cfg(); break;
        case 2: upgrades(); check_achievements(); save_cfg(); break;
        case 3: maps(); check_achievements(); save_cfg(); break;
        case 4: trophies(); break;
        case 5: stats(); break;
        case 6: settings(); break;
        }
    }
}

enum plugin_status plugin_start(const void *parameter)
{
    (void)parameter;
    load_cfg();
    main_loop();
    save_cfg();
    return PLUGIN_OK;
}
*
 * HILL CLIMB - petit jeu de course 2D pour Rockbox (cible : FiiO M3K, 240x320)
 *  - orientation reglable : portrait / paysage (haut a gauche) / paysage (haut a droite)
 *  - touches 100% reglables : le jeu "apprend" n'importe quel bouton (volume, tactile...)
 *  - boutique d'ameliorations + sauvegarde dans /.rockbox/hillclimb.cfg
 * Tout est en entiers (pas de float) : virgule fixe 8.8
 */
#include "plugin.h"

#define SAVE_FILE RO/*
 * HILL CLIMB pour Rockbox (cible : FiiO M3K, 240x320)
 *
 *  - 5 voitures, 5 maps, 5 ameliorations par voiture, monnaie unique (pieces)
 *  - tricks avec notifications : backflip, frontflip, double/triple, air time, wheelie
 *  - 16 trophees, statistiques, meilleur score par map, tout sauvegarde
 *  - FIN : atteindre 1500 m sur chaque map => titre "LEGEND"... puis le jeu continue
 *    a l'infini (terrain sans fin, rang Legend qui monte avec la distance)
 *  - orientation reglable (portrait / paysage x2), touches apprises (n'importe quel bouton)
 *
 * Tout en entiers (pas de float) : virgule fixe 8.8
 */
#include "plugin.h"

#define SAVE_FILE ROCKBOX_DIR "/hillclimb.cfg"
#define MAGIC     0x48433033

#define FP     8
#define ONE    (1 << FP)
#define TN     512
#define TMASK  (TN - 1)
#define TSTEP  8

#define NV     5
#define NM     5
#define NUP    5
#define NA     16
#define MAXUP  6
#define NACT   3
#define GOAL   1500          /* metres a atteindre sur chaque map pour finir le jeu */

enum { A_GAS, A_BRAKE, A_PAUSE };
enum { O_PORT, O_LEFT, O_RIGHT };

/* ------------------------------------------------------------------ */
/*  Donnees du jeu                                                     */
/* ------------------------------------------------------------------ */
struct veh {
    const char *name;
    int price, bl, wr, eng, vmax, fuel, air, base;
    int r, g, b;
};
static const struct veh VH[NV] = {
    /* nom      prix  bl wr eng vmax fuel air base   couleur */
    { "Jeep",      0, 30,  8, 30, 6, 100, 5,  40, 220,  40,  40 },
    { "Moto",    800, 26,  7, 34, 7,  90, 8,  60,  40, 120, 220 },
    { "Truck",  2500, 36, 10, 42, 5, 140, 3,  80, 230, 150,  30 },
    { "Buggy",  5000, 30,  9, 38, 7, 110, 7, 100, 250, 200,  40 },
    { "Monster",9000, 40, 13, 48, 7, 160, 4, 130, 160,  40, 200 }
};

struct map {
    const char *name;
    int price, grav, grip, hill;
    int sky[3], top[3], dirt[3];
};
static const struct map MP[NM] = {
    { "Meadow",     0, 40, 100,  6, {135,206,235}, { 60,170, 60}, {120, 80, 40} },
    { "Desert",  1500, 40,  92,  8, {250,210,150}, {230,190, 90}, {190,130, 60} },
    { "Arctic",  4000, 40,  65,  8, {190,220,245}, {245,250,255}, {150,190,220} },
    { "Moon",    8000, 22, 100,  9, { 10, 10, 30}, {170,170,180}, {100,100,110} },
    { "Volcano",15000, 48,  85, 11, { 60, 20, 20}, { 90, 50, 40}, { 40, 25, 25} }
};

static const char *UNAME[NUP] = { "Engine", "Tires", "Fuel tank", "Air control", "Coin magnet" };

struct ach { const char *name; int reward; };
static const struct ach AC[NA] = {
    { "First backflip",      100 }, { "First frontflip",     100 },
    { "Double flip",         200 }, { "Triple flip",         500 },
    { "500 m in one run",    150 }, { "1000 m in one run",   400 },
    { "2500 m in one run",  1500 }, { "Drive 10000 m total", 500 },
    { "100 flips total",     800 }, { "Earn 2000 coins",     300 },
    { "Own 3 vehicles",      600 }, { "Unlock all maps",    3000 },
    { "Max an upgrade",      500 }, { "10 wheelies",         300 },
    { "5 s air time",        400 }, { "Legend (finish game)",5000 }
};

static const int MS[] = { 100, 250, 500, 750, 1000, 1500, 2000, 3000, 4000, 5000, 7500, 10000 };
#define NMS ((int)(sizeof(MS) / sizeof(MS[0])))

static const char *ONAME[3] = { "Portrait", "Land. top left", "Land. top right" };

/* ------------------------------------------------------------------ */
/*  Sauvegarde                                                         */
/* ------------------------------------------------------------------ */
struct save {
    int magic, orient, coins, veh, map, own_veh, own_map, ending, ach;
    int btn[NACT];
    int up[NV][NUP];
    int best[NM];
    int tot_dist, tot_back, tot_front, tot_wheel, tot_coins, runs, best_air, best_flips;
};
static struct save sv;

#define ISDOWN(h, c) ((c) != 0 && ((h) & (c)) == (c))
#define PUTS(x, y, s) rb->lcd_putsxy((x), (y), (const unsigned char *)(s))

static void defaults(void)
{
    int i, j;
    sv.magic = MAGIC; sv.orient = O_PORT; sv.coins = 0;
    sv.veh = 0; sv.map = 0; sv.own_veh = 1; sv.own_map = 1; sv.ending = 0; sv.ach = 0;
    for (i = 0; i < NACT; i++) sv.btn[i] = 0;
    for (i = 0; i < NV; i++) for (j = 0; j < NUP; j++) sv.up[i][j] = 0;
    for (i = 0; i < NM; i++) sv.best[i] = 0;
    sv.tot_dist = sv.tot_back = sv.tot_front = sv.tot_wheel = 0;
    sv.tot_coins = sv.runs = sv.best_air = sv.best_flips = 0;
}

static void save_cfg(void)
{
    int fd = rb->open(SAVE_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd >= 0) { rb->write(fd, &sv, sizeof(sv)); rb->close(fd); }
}

static void load_cfg(void)
{
    int fd;
    defaults();
    fd = rb->open(SAVE_FILE, O_RDONLY);
    if (fd >= 0) {
        if (rb->read(fd, &sv, sizeof(sv)) != (int)sizeof(sv) || sv.magic != MAGIC
            || sv.veh < 0 || sv.veh >= NV || sv.map < 0 || sv.map >= NM
            || sv.orient < 0 || sv.orient > 2)
            defaults();
        rb->close(fd);
    }
    sv.own_veh |= 1; sv.own_map |= 1;
}

/* ------------------------------------------------------------------ */
/*  Dessin avec rotation d'ecran                                       */
/* ------------------------------------------------------------------ */
static int LW, LH;

static void set_logical(void)
{
    if (sv.orient == O_PORT) { LW = LCD_WIDTH;  LH = LCD_HEIGHT; }
    else                     { LW = LCD_HEIGHT; LH = LCD_WIDTH;  }
}

static void setc(int r, int g, int b) { rb->lcd_set_foreground(LCD_RGBPACK(r, g, b)); }

static void rect(int x, int y, int w, int h)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > LW) w = LW - x;
    if (y + h > LH) h = LH - y;
    if (w <= 0 || h <= 0) return;
    switch (sv.orient) {
    case O_PORT: rb->lcd_fillrect(x, y, w, h); break;
    case O_LEFT: rb->lcd_fillrect(LCD_WIDTH - (y + h), x, h, w); break;
    default:     rb->lcd_fillrect(y, LCD_HEIGHT - (x + w), h, w); break;
    }
}

static int isqrt(int n)
{
    int r = 0, b = 1 << 30;
    if (n <= 0) return 0;
    while (b > n) b >>= 2;
    while (b) {
        if (n >= r + b) { n -= r + b; r = (r >> 1) + b; }
        else r >>= 1;
        b >>= 2;
    }
    return r;
}

static void disk(int cx, int cy, int r)
{
    int dy, dx;
    for (dy = -r; dy <= r; dy++) {
        dx = isqrt(r * r - dy * dy);
        rect(cx - dx, cy + dy, 2 * dx + 1, 1);
    }
}

static void thick_line(int x0, int y0, int x1, int y1, int t)
{
    int dx = x1 - x0, dy = y1 - y0, n, i, ay = dy < 0 ? -dy : dy;
    n = dx < 0 ? -dx : dx;
    if (ay > n) n = ay;
    if (n == 0) { rect(x0, y0, t, t); return; }
    for (i = 0; i <= n; i++)
        rect(x0 + dx * i / n - t / 2, y0 + dy * i / n - t / 2, t, t);
}

/* mini police 3x5 : chiffres et lettres (sans Q ni Z) */
static const char CH[] = "0123456789ABCDEFGHIJKLMNOPRSTUVWXY";
static const unsigned char GL[34][5] = {
    {7,5,5,5,7},{2,6,2,2,7},{7,1,7,4,7},{7,1,7,1,7},{5,5,7,1,1},
    {7,4,7,1,7},{7,4,7,5,7},{7,1,1,1,1},{7,5,7,5,7},{7,5,7,1,7},
    {2,5,7,5,5},{6,5,6,5,6},{7,4,4,4,7},{6,5,5,5,6},{7,4,7,4,7},
    {7,4,6,4,4},{7,4,5,5,7},{5,5,7,5,5},{7,2,2,2,7},{1,1,1,5,2},
    {5,5,6,5,5},{4,4,4,4,7},{5,7,7,5,5},{6,5,5,5,5},{7,5,5,5,7},
    {7,5,7,4,4},{6,5,6,5,5},{7,4,7,1,7},{7,2,2,2,2},{5,5,5,5,7},
    {5,5,5,5,2},{5,5,7,7,5},{5,5,2,5,5},{5,5,2,2,2}
};

static void gtext(int x, int y, int s, const char *t)
{
    int i, r, c, k;
    for (; *t; t++) {
        k = -1;
        for (i = 0; CH[i]; i++) if (CH[i] == *t) { k = i; break; }
        if (k >= 0)
            for (r = 0; r < 5; r++)
                for (c = 0; c < 3; c++)
                    if (GL[k][r] & (4 >> c)) rect(x + c * s, y + r * s, s, s);
        x += 4 * s;
    }
}

static int slen(const char *s) { int n = 0; while (s[n]) n++; return n; }

/* ------------------------------------------------------------------ */
/*  Parametres de la partie (voiture + map + ameliorations)            */
/* ------------------------------------------------------------------ */
static int BLv, WRv, GRAVv, ENG, VMAX, GRIP, TQ, MAG, HILL, fmaxv;

static void setup_params(void)
{
    const struct veh *v = &VH[sv.veh];
    const struct map *m = &MP[sv.map];
    int *u = sv.up[sv.veh];
    BLv = v->bl; WRv = v->wr; GRAVv = m->grav; HILL = m->hill;
    ENG = v->eng + 6 * u[0];
    VMAX = (v->vmax << FP) + 64 * u[0];
    GRIP = m->grip + 8 * u[1];
    if (GRIP > 130) GRIP = 130;
    fmaxv = (v->fuel + 25 * u[2]) * 256;
    TQ = v->air * 2 + 3 * u[3];
    MAG = 18 + 5 * u[4];
}

/* ------------------------------------------------------------------ */
/*  Terrain                                                            */
/* ------------------------------------------------------------------ */
static short H[TN];
static int tgen, t_hq, t_sl, t_target, t_seg, t_ramp;
static unsigned t_rng;

static unsigned rnd(void)
{
    t_rng = t_rng * 1664525u + 1013904223u;
    return t_rng >> 8;
}

static unsigned hsh(unsigned i)
{
    i ^= i >> 16; i *= 0x7feb352dU;
    i ^= i >> 15; i *= 0x846ca68bU;
    i ^= i >> 16;
    return i;
}

static void terrain_init(unsigned seed)
{
    t_rng = seed; t_hq = 0; t_sl = 0; t_target = 0; t_seg = 0; t_ramp = 0; tgen = -1;
}

static void gen_next(void)
{
    int i = ++tgen, m;
    if (i < 40) { H[i & TMASK] = 0; t_hq = 0; return; }
    if (t_ramp > 0) {                       /* tremplin : montee puis chute, bosses arrondies */
        t_ramp--;
        t_target = (t_ramp >= 12) ? 12 + 16 * GRIP / 100 : (t_ramp >= 4) ? -14 : 0;
        t_seg = 2;
    } else if (--t_seg <= 0) {
        if (i > 100 && rnd() % 6 == 0) {
            t_ramp = 20; t_seg = 2; t_target = 12 + 16 * GRIP / 100;
        } else {
            m = HILL + i / 120;               /* de plus en plus dur, sans limite de distance */
            if (m > 26) m = 26;
            t_target = (int)(rnd() % (unsigned)(2 * m + 1)) - m;
            t_target -= (t_hq >> 2) / 40;
            t_seg = 8 + (int)(rnd() % 20);
        }
    }
    if (t_sl < t_target) t_sl += 1 + (t_target - t_sl) / 4;
    else if (t_sl > t_target) t_sl -= 1 + (t_sl - t_target) / 4;
    t_hq += t_sl;
    H[i & TMASK] = (short)(t_hq >> 2);
}

static int ground_at(int xfp, int *slope)
{
    int px = xfp >> FP, i, f, h0, h1;
    if (px < 0) px = 0;
    i = px / TSTEP; f = px % TSTEP;
    h0 = H[i & TMASK]; h1 = H[(i + 1) & TMASK];
    if (slope) *slope = (h1 - h0) * 32;
    return (h0 * (TSTEP - f) + h1 * f) * 32;
}

/* ------------------------------------------------------------------ */
/*  Etat de la voiture et de la partie                                 */
/* ------------------------------------------------------------------ */
static int X[2], Y[2], PX[2], PY[2], CON[2];
static int fuel, runcoins, camx, camy, paused;
static unsigned seedh;
static int taken[32], ntaken;

/* tricks */
static int pdx, pdy, airfr, airang, whfr, whdone;
static int pend_flips, pend_air, pend_wheelie;
static int run_back, run_front, run_wheel, run_maxflip, run_bestair, ms_i;

/* notifications */
#define NQ 4
static char nq[NQ][28];
static int nqn, nqt;

static void notify(const char *s)
{
    if (nqn < NQ) { rb->snprintf(nq[nqn], sizeof(nq[0]), "%s", s); nqn++; }
}

static void nq_tick(void)
{
    int i;
    if (!nqn) return;
    if (nqt <= 0) nqt = 70;
    if (--nqt <= 0) {
        for (i = 0; i < nqn - 1; i++) rb->snprintf(nq[i], sizeof(nq[0]), "%s", nq[i + 1]);
        nqn--; nqt = 0;
    }
}

static int is_coin(int i)
{
    return i >= 12 && (hsh((unsigned)(i / 3) ^ seedh) & 15) == 0;
}
static int is_fuel(int i)
{
    return i >= 30 && !is_coin(i) &&
           (hsh((unsigned)i * 7919u ^ seedh ^ 0x9e37u) % 500) == 0;
}
static int was_taken(int key)
{
    int k;
    for (k = 0; k < 32; k++) if (taken[k] == key) return 1;
    return 0;
}
static void take(int key) { taken[ntaken++ & 31] = key; }

static void constrain(void)
{
    int dx = X[1] - X[0], dy = Y[1] - Y[0];
    int d = isqrt((dx >> 4) * (dx >> 4) + (dy >> 4) * (dy >> 4)) << 4;
    int diff, cx, cy;
    if (d <= 0) return;
    diff = d - (BLv << FP);
    cx = dx * diff / (2 * d);
    cy = dy * diff / (2 * d);
    X[0] += cx; Y[0] += cy; X[1] -= cx; Y[1] -= cy;
}

static void collide(void)
{
    int k, s, g, rv, vx;
    for (k = 0; k < 2; k++) {
        g = ground_at(X[k], &s);
        rv = (WRv << FP) + ((WRv << FP) * ((s * s) >> FP)) / 512;
        if (Y[k] + rv >= g) {
            vx = X[k] - PX[k];
            Y[k] = g - rv;
            PY[k] = Y[k] - ((vx * s) >> FP);
            CON[k] = 1;
        } else CON[k] = 0;
    }
}

static void physics(int gas, int brake)
{
    int k, it, s, vx, vy, ax, ay, f, t, mn, sg;
    int cnt = CON[0] + CON[1];
    int rdx = X[1] - X[0], rdy = Y[1] - Y[0];
    int rd = isqrt((rdx >> 4) * (rdx >> 4) + (rdy >> 4) * (rdy >> 4)) << 4;
    int pnx = 0, pny = 0;                      /* normale "vers le haut" de la barre (8.8) */
    if (rd > 0) { pnx = rdy * ONE / rd; pny = -rdx * ONE / rd; }
    for (k = 0; k < 2; k++) {
        vx = X[k] - PX[k];
        vy = Y[k] - PY[k];
        ax = 0; ay = GRAVv;
        vx -= vx >> 7;
        vy -= vy >> 8;
        if (CON[k]) {
            ground_at(X[k], &s);
            ax += GRAVv * s / (ONE + ((s * s) >> FP));
            ax = ax * 100 / GRIP;                      /* glisse sur la glace */
            if (gas && fuel > 0) {
                f = ONE - (vx * ONE) / VMAX;
                if (f < 0) f = 0;
                ax += (ENG * f / ONE) * GRIP / 100;
            }
            if (brake) {
                if (vx > 64) vx -= (vx >> 3) + 4;
                else if (vx > -VMAX / 3) ax -= ENG / 2;
            }
        }
        if (cnt < 2) {      /* rotation : force perpendiculaire a la barre, pleine en l'air */
            t = cnt == 0 ? TQ : TQ / 2;
            sg = (k == 1) ? 1 : -1;               /* avant monte / arriere descend (gaz) */
            if (gas && fuel > 0) { ax += sg * t * pnx / ONE; ay += sg * t * pny / ONE; }
            if (brake)           { ax -= sg * t * pnx / ONE; ay -= sg * t * pny / ONE; }
        }
        PX[k] = X[k]; PY[k] = Y[k];
        X[k] += vx + ax;
        Y[k] += vy + ay;
    }
    for (it = 0; it < 3; it++) { constrain(); collide(); }
    mn = (tgen - TN + 8) * TSTEP;
    if (mn < 40) mn = 40;
    mn <<= FP;
    for (k = 0; k < 2; k++)
        if (X[k] < mn) { X[k] = mn; PX[k] = mn; }
}

static void pickups(void)
{
    int mx = ((X[0] + X[1]) / 2) >> FP, my = ((Y[0] + Y[1]) / 2) >> FP;
    int i0 = mx / TSTEP, i, wx, wy, dx, dy;
    for (i = i0 - 7; i <= i0 + 7; i++) {
        if (i < 0) continue;
        wx = i * TSTEP;
        wy = (ground_at(wx << FP, 0) >> FP) - 22;
        dx = wx - mx; dy = wy - my;
        if (dx * dx + dy * dy > MAG * MAG) continue;
        if (is_coin(i) && !was_taken(i * 2)) { take(i * 2); runcoins += 5; }
        else if (is_fuel(i) && !was_taken(i * 2 + 1)) {
            take(i * 2 + 1);
            fuel += 40 * 256;
            if (fuel > fmaxv) fuel = fmaxv;
        }
    }
}

static int head_crash(void)
{
    int dx = X[1] - X[0], dy = Y[1] - Y[0];
    int d = isqrt((dx >> 4) * (dx >> 4) + (dy >> 4) * (dy >> 4)) << 4;
    int hx, hy;
    if (d <= 0) return 0;
    hx = (X[0] + X[1]) / 2 + (dy * (16 << FP)) / d;
    hy = (Y[0] + Y[1]) / 2 - (dx * (16 << FP)) / d;
    return hy + (3 << FP) > ground_at(hx, 0);
}

static int dist_m(void)
{
    int d = ((X[0] >> FP) - 100) / 20;
    return d < 0 ? 0 : d;
}

/* ------------------------------------------------------------------ */
/*  Tricks : rotation cumulee en l'air (backflip / frontflip)          */
/* ------------------------------------------------------------------ */
static void tricks_update(void)
{
    int dx = X[1] - X[0], dy = Y[1] - Y[0], cr, dt, inc = 0, fl, a;
    int air = (!CON[0] && !CON[1]);
    if (pdx || pdy) {
        cr = (pdx >> 5) * (dy >> 5) - (pdy >> 5) * (dx >> 5);
        dt = (pdx >> 5) * (dx >> 5) + (pdy >> 5) * (dy >> 5);
        if (dt > 0) inc = cr * 256 / dt;      /* angle en 1/256 rad, <0 = nez en haut */
    }
    pdx = dx; pdy = dy;
    if (air) { airfr++; airang += inc; }
    else {
        if (airfr >= 12) {
            a = airang < 0 ? -airang : airang;
            fl = (a + 400) / 1608;            /* 1608 = un tour complet */
            if (fl >= 1) pend_flips = airang < 0 ? -fl : fl;
            if (airfr >= 100) pend_air = airfr;
        }
        airfr = 0; airang = 0;
    }
    if (CON[0] && !CON[1]) {
        if (++whfr >= 75 && !whdone) { whdone = 1; pend_wheelie = 1; }
    } else { whfr = 0; whdone = 0; }
}

static void commit_tricks(void)
{
    char b[28];
    int n, reward, secs;
    if (pend_flips) {
        n = pend_flips < 0 ? -pend_flips : pend_flips;
        reward = n * 25 + (n - 1) * 25;
        rb->snprintf(b, sizeof(b), "%s%s %d",
                     n == 1 ? "" : n == 2 ? "DOUBLE " : n == 3 ? "TRIPLE " : "MEGA ",
                     pend_flips < 0 ? "BACKFLIP" : "FRONTFLIP", reward);
        notify(b);
        runcoins += reward;
        if (pend_flips < 0) run_back += n; else run_front += n;
        if (n > run_maxflip) run_maxflip = n;
    }
    if (pend_air) {
        secs = pend_air / 50; reward = secs * 5;
        rb->snprintf(b, sizeof(b), "AIR %dS %d", secs, reward);
        notify(b);
        runcoins += reward;
        if (pend_air > run_bestair) run_bestair = pend_air;
    }
    if (pend_wheelie) {
        notify("WHEELIE 10");
        runcoins += 10; run_wheel++;
    }
    pend_flips = pend_air = pend_wheelie = 0;
}

/* ------------------------------------------------------------------ */
/*  Affichage                                                          */
/* ------------------------------------------------------------------ */
static void draw_frame(void)
{
    const struct veh *v = &VH[sv.veh];
    const struct map *m = &MP[sv.map];
    int sx, g, i, i0, i1, wx, wy, w, s, len;
    int rx, ry, fx, fy, ox, oy, mx, my, hx, hy;
    char buf[28];

    setc(m->sky[0], m->sky[1], m->sky[2]);
    rect(0, 0, LW, LH);

    for (sx = 0; sx < LW; sx += 2) {
        g = (ground_at((camx + sx) << FP, 0) >> FP) - camy;
        if (g >= LH) continue;
        if (g < 0) g = 0;
        setc(m->dirt[0], m->dirt[1], m->dirt[2]);
        rect(sx, g + 3, 2, LH - g - 3);
        setc(m->top[0], m->top[1], m->top[2]);
        rect(sx, g, 2, 3);
    }

    i0 = camx / TSTEP - 1; if (i0 < 0) i0 = 0;
    i1 = (camx + LW) / TSTEP + 1;
    for (i = i0; i <= i1; i++) {
        if (is_coin(i) && !was_taken(i * 2)) {
            wx = i * TSTEP; wy = (ground_at(wx << FP, 0) >> FP) - 22;
            setc(255, 215, 0);
            disk(wx - camx, wy - camy, 5);
        } else if (is_fuel(i) && !was_taken(i * 2 + 1)) {
            wx = i * TSTEP; wy = (ground_at(wx << FP, 0) >> FP) - 22;
            setc(200, 30, 30);
            rect(wx - camx - 5, wy - camy - 6, 10, 12);
            setc(255, 255, 255);
            rect(wx - camx - 2, wy - camy - 3, 4, 4);
        }
    }

    rx = (X[0] >> FP) - camx; ry = (Y[0] >> FP) - camy;
    fx = (X[1] >> FP) - camx; fy = (Y[1] >> FP) - camy;
    ox = ((fy - ry) * 6) / BLv;
    oy = (-(fx - rx) * 6) / BLv;
    setc(v->r, v->g, v->b);
    thick_line(rx + ox, ry + oy, fx + ox, fy + oy, 6);
    mx = (rx + fx) / 2; my = (ry + fy) / 2;
    hx = mx + ((fy - ry) * 16) / BLv;
    hy = my - ((fx - rx) * 16) / BLv;
    setc(40, 60, 200);
    thick_line(mx + ox, my + oy, hx, hy, 3);
    setc(240, 200, 160);
    disk(hx, hy, 4);
    setc(20, 20, 20);
    disk(rx, ry, WRv);
    disk(fx, fy, WRv);
    setc(150, 150, 150);
    disk(rx, ry, WRv / 2);
    disk(fx, fy, WRv / 2);

    /* HUD */
    w = LW / 3;
    setc(255, 255, 255);
    rect(4, 4, w + 4, 10);
    setc(60, 60, 60);
    rect(6, 6, w, 6);
    setc(fuel < 20 * 256 ? 230 : 60, fuel < 20 * 256 ? 50 : 200, 50);
    rect(6, 6, (int)((long)fuel * w / fmaxv), 6);
    setc(255, 255, 255);
    rb->snprintf(buf, sizeof(buf), "%dM", dist_m());
    gtext(4, 18, 2, buf);
    setc(255, 215, 0);
    disk(LW - 60, 11, 5);
    setc(255, 255, 255);
    rb->snprintf(buf, sizeof(buf), "%d", runcoins);
    gtext(LW - 50, 6, 2, buf);

    /* notification (trick, jalon...) */
    if (nqn > 0) {
        len = slen(nq[0]);
        s = (len * 8 <= LW - 8) ? 2 : 1;
        w = len * 4 * s;
        setc(0, 0, 0);
        rect(LW / 2 - w / 2 - 4, 44, w + 8, 5 * s + 8);
        setc(255, 215, 0);
        gtext(LW / 2 - w / 2, 48, s, nq[0]);
    }

    if (paused) {
        setc(0, 0, 0);
        rect(LW / 2 - 50, LH / 2 - 20, 100, 40);
        setc(255, 255, 255);
        gtext(LW / 2 - 30, LH / 2 - 8, 3, "PAUSE");
    }
}

/* ------------------------------------------------------------------ */
/*  Menus (portrait, touches standard Rockbox)                         */
/* ------------------------------------------------------------------ */
static void ui_clear(void)
{
    rb->lcd_set_background(LCD_RGBPACK(255, 255, 255));
    rb->lcd_set_foreground(LCD_RGBPACK(0, 0, 0));
    rb->lcd_set_drawmode(DRMODE_SOLID);
    rb->lcd_clear_display();
}

static int run_menu(const char *title, char it[][44], int n, int sel)
{
    int fh = 8, fw, i, act;
    char line[52];
    rb->lcd_getstringsize((const unsigned char *)"A", &fw, &fh);
    fh += 3;
    if (sel < 0 || sel >= n) sel = 0;
    while (1) {
        ui_clear();
        PUTS(2, 2, title);
        for (i = 0; i < n; i++) {
            rb->snprintf(line, sizeof(line), "%s%s", i == sel ? "> " : "  ", it[i]);
            PUTS(2, 2 + fh * (i + 2), line);
        }
        rb->lcd_update();
        act = rb->get_action(CONTEXT_STD, TIMEOUT_BLOCK);
        switch (act) {
        case ACTION_STD_PREV:
        case ACTION_STD_PREVREPEAT: sel = (sel + n - 1) % n; break;
        case ACTION_STD_NEXT:
        case ACTION_STD_NEXTREPEAT: sel = (sel + 1) % n; break;
        case ACTION_STD_OK:         return sel;
        case ACTION_STD_CANCEL:
        case ACTION_STD_MENU:       return -1;
        default: break;
        }
    }
}

static void text_page(const char **lines, int n)
{
    int fh = 8, fw, i, act;
    rb->lcd_getstringsize((const unsigned char *)"A", &fw, &fh);
    fh += 4;
    ui_clear();
    for (i = 0; i < n; i++) PUTS(4, 6 + fh * i, lines[i]);
    rb->lcd_update();
    do act = rb->get_action(CONTEXT_STD, TIMEOUT_BLOCK);
    while (act != ACTION_STD_OK && act != ACTION_STD_CANCEL && act != ACTION_STD_MENU);
}

static int learn(const char *name)
{
    char b[48];
    int ev, code, t = 0;
    ui_clear();
    PUTS(4, 6, "Press the button");
    rb->snprintf(b, sizeof(b), "for:  %s", name);
    PUTS(4, 24, b);
    rb->lcd_update();
    while (rb->button_status() && t++ < 100) rb->sleep(HZ / 20);
    while (1) {
        ev = rb->button_get(true);
        if (ev == BUTTON_NONE || (ev & BUTTON_REL)) continue;
        code = ev & ~(BUTTON_REPEAT | BUTTON_REL);
        if (code == 0) continue;
        t = 0;
        while (rb->button_status() && t++ < 100) rb->sleep(HZ / 20);
        return code;
    }
}

static int controls_set(void)
{
    int i;
    for (i = 0; i < NACT; i++) if (sv.btn[i] == 0) return 0;
    return 1;
}

static const char *CNAME[NACT] = { "Gas", "Brake", "Pause" };

static void controls_menu(void)
{
    char it[NACT + 2][44];
    int sel = 0, i, r;
    while (1) {
        for (i = 0; i < NACT; i++) {
            if (sv.btn[i]) rb->snprintf(it[i], 44, "%s: 0x%x", CNAME[i], sv.btn[i]);
            else           rb->snprintf(it[i], 44, "%s: (not set)", CNAME[i]);
        }
        rb->snprintf(it[NACT], 44, "Set all");
        rb->snprintf(it[NACT + 1], 44, "Back");
        r = run_menu("CONTROLS", it, NACT + 2, sel);
        if (r < 0 || r == NACT + 1) break;
        sel = r;
        if (r == NACT) { for (i = 0; i < NACT; i++) sv.btn[i] = learn(CNAME[i]); }
        else sv.btn[r] = learn(CNAME[r]);
        save_cfg();
    }
}

/* ------------------------------------------------------------------ */
/*  Progression : trophees, fin, statistiques                          */
/* ------------------------------------------------------------------ */
static int bestany(void)
{
    int i, b = 0;
    for (i = 0; i < NM; i++) if (sv.best[i] > b) b = sv.best[i];
    return b;
}
static int popcnt(int v) { int n = 0; while (v) { n += v & 1; v >>= 1; } return n; }

static int ach_test(int i)
{
    int j, k;
    switch (i) {
    case 0:  return sv.tot_back >= 1;
    case 1:  return sv.tot_front >= 1;
    case 2:  return sv.best_flips >= 2;
    case 3:  return sv.best_flips >= 3;
    case 4:  return bestany() >= 500;
    case 5:  return bestany() >= 1000;
    case 6:  return bestany() >= 2500;
    case 7:  return sv.tot_dist >= 10000;
    case 8:  return sv.tot_back + sv.tot_front >= 100;
    case 9:  return sv.tot_coins >= 2000;
    case 10: return popcnt(sv.own_veh) >= 3;
    case 11: return popcnt(sv.own_map) >= NM;
    case 12:
        for (j = 0; j < NV; j++) for (k = 0; k < NUP; k++)
            if (sv.up[j][k] >= MAXUP) return 1;
        return 0;
    case 13: return sv.tot_wheel >= 10;
    case 14: return sv.best_air >= 250;
    case 15: return sv.ending;
    }
    return 0;
}

static int goal_maps(void)
{
    int i, n = 0;
    for (i = 0; i < NM; i++) if (sv.best[i] >= GOAL) n++;
    return n;
}

static int completion(void)
{
    int j, k, got, total = (NV - 1) + (NM - 1) + NV * NUP * MAXUP + NA;
    got = (popcnt(sv.own_veh) - 1) + (popcnt(sv.own_map) - 1) + popcnt(sv.ach);
    for (j = 0; j < NV; j++) for (k = 0; k < NUP; k++) got += sv.up[j][k];
    return got * 100 / total;
}

/* verifie les trophees : cree des messages, ajoute les recompenses */
static void check_achievements(void)
{
    int i;
    char b[64];
    for (i = 0; i < NA; i++) {
        if (!(sv.ach & (1 << i)) && ach_test(i)) {
            sv.ach |= 1 << i;
            sv.coins += AC[i].reward;
            rb->snprintf(b, sizeof(b), "Trophy: %s  +%d", AC[i].name, AC[i].reward);
            rb->splash(HZ * 2, b);
        }
    }
}

static void show_ending(void)
{
    static const char *l[] = {
        "CONGRATULATIONS !",
        "",
        "You reached 1500 m on",
        "every single map.",
        "",
        "You are now a",
        "HILL CLIMB LEGEND.",
        "",
        "The hills never end:",
        "keep climbing to raise",
        "your Legend rank,",
        "and chase the last",
        "trophies and upgrades.",
        "",
        "[OK] to continue"
    };
    text_page(l, 15);
}

static void check_ending(void)
{
    if (!sv.ending && goal_maps() >= NM) {
        sv.ending = 1;
        check_achievements();       /* donne la recompense du trophee Legend */
        save_cfg();
        show_ending();
    }
}

static void trophies(void)
{
    char it[NA][44], t[44];
    int i, r, sel = 0;
    while (1) {
        for (i = 0; i < NA; i++)
            rb->snprintf(it[i], 44, "[%c] %s", (sv.ach & (1 << i)) ? 'x' : ' ', AC[i].name);
        rb->snprintf(t, sizeof(t), "TROPHIES %d/%d", popcnt(sv.ach), NA);
        r = run_menu(t, it, NA, sel);
        if (r < 0) return;
        sel = r;
        rb->snprintf(t, sizeof(t), "%s: reward %d", AC[r].name, AC[r].reward);
        rb->splash(HZ * 2, t);
    }
}

static void stats(void)
{
    char it[12][44];
    int n = 0;
    rb->snprintf(it[n++], 44, "Completion: %d%%", completion());
    rb->snprintf(it[n++], 44, "Legend goal: %d/%d maps", goal_maps(), NM);
    rb->snprintf(it[n++], 44, "Runs: %d", sv.runs);
    rb->snprintf(it[n++], 44, "Distance: %d m", sv.tot_dist);
    rb->snprintf(it[n++], 44, "Coins earned: %d", sv.tot_coins);
    rb->snprintf(it[n++], 44, "Backflips: %d", sv.tot_back);
    rb->snprintf(it[n++], 44, "Frontflips: %d", sv.tot_front);
    rb->snprintf(it[n++], 44, "Wheelies: %d", sv.tot_wheel);
    rb->snprintf(it[n++], 44, "Best air: %d.%d s", sv.best_air / 50, (sv.best_air % 50) * 2 / 10);
    rb->snprintf(it[n++], 44, "Best flips in a jump: %d", sv.best_flips);
    rb->snprintf(it[n++], 44, "Back");
    run_menu("STATS", it, n, 0);
}

/* ------------------------------------------------------------------ */
/*  Garage, maps, ameliorations                                        */
/* ------------------------------------------------------------------ */
static void garage(void)
{
    char it[NV][44], t[44];
    int i, r, sel = sv.veh;
    while (1) {
        for (i = 0; i < NV; i++) {
            if (sv.own_veh & (1 << i))
                rb->snprintf(it[i], 44, "[%c] %s", i == sv.veh ? '*' : ' ', VH[i].name);
            else
                rb->snprintf(it[i], 44, "[$] %s  %d", VH[i].name, VH[i].price);
        }
        rb->snprintf(t, sizeof(t), "GARAGE  coins %d", sv.coins);
        r = run_menu(t, it, NV, sel);
        if (r < 0) return;
        sel = r;
        if (sv.own_veh & (1 << r)) sv.veh = r;
        else if (sv.coins >= VH[r].price) {
            sv.coins -= VH[r].price;
            sv.own_veh |= 1 << r;
            sv.veh = r;
            rb->splash(HZ, "Purchased!");
        } else rb->splash(HZ, "Not enough coins");
        save_cfg();
    }
}

static void maps(void)
{
    char it[NM][44], t[44];
    int i, r, sel = sv.map;
    while (1) {
        for (i = 0; i < NM; i++) {
            if (sv.own_map & (1 << i))
                rb->snprintf(it[i], 44, "[%c] %s  best %dm", i == sv.map ? '*' : ' ',
                             MP[i].name, sv.best[i]);
            else
                rb->snprintf(it[i], 44, "[$] %s  %d", MP[i].name, MP[i].price);
        }
        rb->snprintf(t, sizeof(t), "MAPS  coins %d", sv.coins);
        r = run_menu(t, it, NM, sel);
        if (r < 0) return;
        sel = r;
        if (sv.own_map & (1 << r)) sv.map = r;
        else if (sv.coins >= MP[r].price) {
            sv.coins -= MP[r].price;
            sv.own_map |= 1 << r;
            sv.map = r;
            rb->splash(HZ, "Unlocked!");
        } else rb->splash(HZ, "Not enough coins");
        save_cfg();
    }
}

static int up_cost(int veh, int lvl) { return VH[veh].base * (lvl + 1) * (lvl + 1); }

static void upgrades(void)
{
    char it[NUP + 1][44], t[44];
    int i, r, sel = 0, c;
    while (1) {
        for (i = 0; i < NUP; i++) {
            if (sv.up[sv.veh][i] >= MAXUP)
                rb->snprintf(it[i], 44, "%s L%d/%d MAX", UNAME[i], sv.up[sv.veh][i], MAXUP);
            else
                rb->snprintf(it[i], 44, "%s L%d/%d  %d", UNAME[i], sv.up[sv.veh][i], MAXUP,
                             up_cost(sv.veh, sv.up[sv.veh][i]));
        }
        rb->snprintf(it[NUP], 44, "Back");
        rb->snprintf(t, sizeof(t), "%s  coins %d", VH[sv.veh].name, sv.coins);
        r = run_menu(t, it, NUP + 1, sel);
        if (r < 0 || r == NUP) return;
        sel = r;
        if (sv.up[sv.veh][r] >= MAXUP) { rb->splash(HZ, "Already max"); continue; }
        c = up_cost(sv.veh, sv.up[sv.veh][r]);
        if (sv.coins >= c) { sv.coins -= c; sv.up[sv.veh][r]++; save_cfg(); }
        else rb->splash(HZ, "Not enough coins");
    }
}

static void settings(void)
{
    char it[4][44], c[2][44];
    int r, sel = 0;
    while (1) {
        rb->snprintf(it[0], 44, "View: %s", ONAME[sv.orient]);
        rb->snprintf(it[1], 44, "Controls");
        rb->snprintf(it[2], 44, "Erase save");
        rb->snprintf(it[3], 44, "Back");
        r = run_menu("SETTINGS", it, 4, sel);
        if (r < 0 || r == 3) return;
        sel = r;
        if (r == 0) { sv.orient = (sv.orient + 1) % 3; save_cfg(); }
        else if (r == 1) controls_menu();
        else {
            rb->snprintf(c[0], 44, "No");
            rb->snprintf(c[1], 44, "Yes, erase everything");
            if (run_menu("ERASE SAVE ?", c, 2, 0) == 1) { defaults(); save_cfg(); }
        }
    }
}

/* ------------------------------------------------------------------ */
/*  Une partie                                                         */
/* ------------------------------------------------------------------ */
static void wait_key(void)
{
    int ev;
    rb->sleep(HZ);
    while (rb->button_status()) rb->sleep(HZ / 20);
    while (!rb->button_status()) {
        while ((ev = rb->button_get(false)) != BUTTON_NONE) rb->default_event_handler(ev);
        rb->sleep(HZ / 20);
    }
    while (rb->button_status()) rb->sleep(HZ / 20);
}

static void play(void)
{
    int i, held, gas, brake, pz, ev, s, target;
    int pprev = 0, stuck = 0, overt = 0, over = 0, manual = 0, vx;
    int dist, gain, newbest, d;
    long next, now;
    char buf[32];

    set_logical();
    setup_params();
    seedh = (unsigned)*rb->current_tick * 2654435761u + 977u;
    terrain_init(seedh);
    for (i = 0; i < 80; i++) gen_next();
    for (i = 0; i < 32; i++) taken[i] = -1;
    ntaken = 0; runcoins = 0; paused = 0;
    pdx = pdy = airfr = airang = whfr = whdone = 0;
    pend_flips = pend_air = pend_wheelie = 0;
    run_back = run_front = run_wheel = run_maxflip = run_bestair = ms_i = 0;
    nqn = 0; nqt = 0;
    X[0] = 100 << FP; X[1] = (100 + BLv) << FP;
    for (i = 0; i < 2; i++) {
        Y[i] = ground_at(X[i], &s) - (WRv << FP);
        PX[i] = X[i]; PY[i] = Y[i]; CON[i] = 1;
    }
    fuel = fmaxv;
    camx = 100 - LW / 3;
    camy = (Y[0] >> FP) - LH * 55 / 100;

    rb->backlight_ignore_timeout();
    next = *rb->current_tick;

    while (1) {
        while ((ev = rb->button_get(false)) != BUTTON_NONE)
            rb->default_event_handler(ev);
        held = rb->button_status();
        gas   = ISDOWN(held, sv.btn[A_GAS]);
        brake = ISDOWN(held, sv.btn[A_BRAKE]);
        pz    = ISDOWN(held, sv.btn[A_PAUSE]);
        if (pz && !pprev && !over) paused = !paused;
        pprev = pz;
        if (paused && brake) { manual = 1; break; }

        if (!paused && !over) {
            physics(gas, brake);
            tricks_update();
            fuel -= gas ? 10 : 2;
            if (fuel < 0) fuel = 0;
            pickups();
            if (head_crash()) { over = 1; pend_flips = pend_air = pend_wheelie = 0; }
            else commit_tricks();
            d = dist_m();
            while (ms_i < NMS && d >= MS[ms_i]) {
                rb->snprintf(buf, sizeof(buf), "%d M %d", MS[ms_i], MS[ms_i] / 20);
                notify(buf);
                runcoins += MS[ms_i] / 20;
                ms_i++;
            }
            vx = X[0] - PX[0]; if (vx < 0) vx = -vx;
            if (fuel <= 0 && vx < 30) stuck++; else stuck = 0;
            if (stuck > 100) over = 1;
            nq_tick();
        }
        if (over && ++overt > 40) break;

        while (tgen < (camx + LW) / TSTEP + 12) gen_next();
        camx = (X[0] >> FP) - LW / 3;
        if (camx < 0) camx = 0;
        target = ((Y[0] + Y[1]) / 2 >> FP) - LH * 55 / 100;
        camy += (target - camy) / 6;

        draw_frame();
        rb->lcd_update();

        next += 2;
        now = *rb->current_tick;
        if (now < next) rb->sleep(next - now);
        else next = now;
    }

    rb->backlight_use_settings();

    /* bilan de la partie */
    dist = dist_m();
    gain = runcoins + dist / 10;
    newbest = dist > sv.best[sv.map];
    sv.coins += gain;
    sv.tot_coins += gain;
    sv.tot_dist += dist;
    sv.tot_back += run_back; sv.tot_front += run_front; sv.tot_wheel += run_wheel;
    sv.runs++;
    if (newbest) sv.best[sv.map] = dist;
    if (run_bestair > sv.best_air) sv.best_air = run_bestair;
    if (run_maxflip > sv.best_flips) sv.best_flips = run_maxflip;
    save_cfg();

    if (!manual) {
        paused = 0; nqn = 0;
        draw_frame();
        setc(0, 0, 0);
        rect(LW / 2 - 78, LH / 2 - 52, 156, 108);
        setc(255, 255, 255);
        gtext(LW / 2 - 36, LH / 2 - 44, 2, "GAME OVER");
        rb->snprintf(buf, sizeof(buf), "DIST %dM", dist);
        gtext(LW / 2 - 70, LH / 2 - 22, 2, buf);
        rb->snprintf(buf, sizeof(buf), "COINS %d", gain);
        gtext(LW / 2 - 70, LH / 2 - 4, 2, buf);
        rb->snprintf(buf, sizeof(buf), "BEST %dM", sv.best[sv.map]);
        gtext(LW / 2 - 70, LH / 2 + 14, 2, buf);
        if (newbest) { setc(255, 215, 0); gtext(LW / 2 - 70, LH / 2 + 34, 2, "NEW BEST"); }
        rb->lcd_update();
        wait_key();
    }
    check_achievements();
    save_cfg();
    check_ending();
}

/* ------------------------------------------------------------------ */
/*  Menu principal                                                     */
/* ------------------------------------------------------------------ */
static void main_loop(void)
{
    char it[8][44], t[44];
    int sel = 0, r, i;
    while (1) {
        rb->snprintf(it[0], 44, "Play: %s @ %s", VH[sv.veh].name, MP[sv.map].name);
        rb->snprintf(it[1], 44, "Garage");
        rb->snprintf(it[2], 44, "Upgrades (%s)", VH[sv.veh].name);
        rb->snprintf(it[3], 44, "Maps");
        rb->snprintf(it[4], 44, "Trophies %d/%d", popcnt(sv.ach), NA);
        rb->snprintf(it[5], 44, "Stats");
        rb->snprintf(it[6], 44, "Settings");
        rb->snprintf(it[7], 44, "Quit");
        if (sv.ending)
            rb->snprintf(t, sizeof(t), "LEGEND %d  coins %d", 1 + sv.tot_dist / 5000, sv.coins);
        else
            rb->snprintf(t, sizeof(t), "HILL CLIMB  coins %d", sv.coins);
        r = run_menu(t, it, 8, sel);
        if (r < 0 || r == 7) return;
        sel = r;
        switch (r) {
        case 0:
            if (!controls_set()) {
                for (i = 0; i < NACT; i++) if (sv.btn[i] == 0) sv.btn[i] = learn(CNAME[i]);
                save_cfg();
            }
            play();
            break;
        case 1: garage(); check_achievements(); save_cfg(); break;
        case 2: upgrades(); check_achievements(); save_cfg(); break;
        case 3: maps(); check_achievements(); save_cfg(); break;
        case 4: trophies(); break;
        case 5: stats(); break;
        case 6: settings(); break;
        }
    }
}

enum plugin_status plugin_start(const void *parameter)
{
    (void)parameter;
    load_cfg();
    main_loop();
    save_cfg();
    return PLUGIN_OK;
}
CKBOX_DIR "/hillclimb.cfg"
#define MAGIC     0x48433032

#define FP     8
#define ONE    (1 << FP)
#define TN     512            /* points de terrain gardes en memoire */
#define TMASK  (TN - 1)
#define TSTEP  8              /* ecart entre 2 points (pixels) */
#define WR     8              /* rayon des roues */
#define BL     30             /* ecart entre les roues */
#define GRAV   40             /* gravite (1/256 px par pas^2) */
#define MAXUP  6
#define NACT   3

enum { A_GAS, A_BRAKE, A_PAUSE };
enum { O_PORT, O_LEFT, O_RIGHT };

struct save {
    int magic, orient, coins, best;
    int btn[NACT];
    int up[3];
};
static struct save sv;

static const char *ONAME[3] = { "Portrait", "Land. top left", "Land. top right" };
static const char *UNAME[3] = { "Engine", "Fuel tank", "Air control" };

#define ISDOWN(h, c) ((c) != 0 && ((h) & (c)) == (c))
#define PUTS(x, y, s) rb->lcd_putsxy((x), (y), (const unsigned char *)(s))

/* ------------------------------------------------------------------ */
/*  Sauvegarde                                                         */
/* ------------------------------------------------------------------ */
static void defaults(void)
{
    int i;
    sv.magic = MAGIC;
    sv.orient = O_PORT;
    sv.coins = 0;
    sv.best = 0;
    for (i = 0; i < NACT; i++) sv.btn[i] = 0;
    for (i = 0; i < 3; i++) sv.up[i] = 0;
}

static void save_cfg(void)
{
    int fd = rb->open(SAVE_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd >= 0) {
        rb->write(fd, &sv, sizeof(sv));
        rb->close(fd);
    }
}

static void load_cfg(void)
{
    int fd;
    defaults();
    fd = rb->open(SAVE_FILE, O_RDONLY);
    if (fd >= 0) {
        if (rb->read(fd, &sv, sizeof(sv)) != (int)sizeof(sv) || sv.magic != MAGIC)
            defaults();
        rb->close(fd);
    }
}

/* ------------------------------------------------------------------ */
/*  Dessin avec rotation d'ecran                                       */
/* ------------------------------------------------------------------ */
static int LW, LH;   /* taille de l'ecran "logique" */

static void set_logical(void)
{
    if (sv.orient == O_PORT) { LW = LCD_WIDTH;  LH = LCD_HEIGHT; }
    else                     { LW = LCD_HEIGHT; LH = LCD_WIDTH;  }
}

static void setc(int r, int g, int b)
{
    rb->lcd_set_foreground(LCD_RGBPACK(r, g, b));
}

static void rect(int x, int y, int w, int h)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > LW) w = LW - x;
    if (y + h > LH) h = LH - y;
    if (w <= 0 || h <= 0) return;
    switch (sv.orient) {
    case O_PORT:  rb->lcd_fillrect(x, y, w, h); break;
    case O_LEFT:  rb->lcd_fillrect(LCD_WIDTH - (y + h), x, h, w); break;
    default:      rb->lcd_fillrect(y, LCD_HEIGHT - (x + w), h, w); break;
    }
}

static int isqrt(int n)
{
    int r = 0, b = 1 << 30;
    if (n <= 0) return 0;
    while (b > n) b >>= 2;
    while (b) {
        if (n >= r + b) { n -= r + b; r = (r >> 1) + b; }
        else r >>= 1;
        b >>= 2;
    }
    return r;
}

static void disk(int cx, int cy, int r)
{
    int dy;
    for (dy = -r; dy <= r; dy++) {
        int dx = isqrt(r * r - dy * dy);
        rect(cx - dx, cy + dy, 2 * dx + 1, 1);
    }
}

static void thick_line(int x0, int y0, int x1, int y1, int t)
{
    int dx = x1 - x0, dy = y1 - y0, n, i;
    n = (dx < 0 ? -dx : dx);
    if ((dy < 0 ? -dy : dy) > n) n = (dy < 0 ? -dy : dy);
    if (n == 0) { rect(x0, y0, t, t); return; }
    for (i = 0; i <= n; i++)
        rect(x0 + dx * i / n - t / 2, y0 + dy * i / n - t / 2, t, t);
}

/* mini police 3x5 : chiffres et quelques lettres */
static const char CH[] = "0123456789ABCDEFGILMNOPRSTUV";
static const unsigned char GL[28][5] = {
    {7,5,5,5,7},{2,6,2,2,7},{7,1,7,4,7},{7,1,7,1,7},{5,5,7,1,1},
    {7,4,7,1,7},{7,4,7,5,7},{7,1,1,1,1},{7,5,7,5,7},{7,5,7,1,7},
    {2,5,7,5,5},{6,5,6,5,6},{7,4,4,4,7},{6,5,5,5,6},{7,4,7,4,7},
    {7,4,6,4,4},{7,4,5,5,7},{7,2,2,2,7},{4,4,4,4,7},{5,7,7,5,5},
    {6,5,5,5,5},{7,5,5,5,7},{7,5,7,4,4},{6,5,6,5,5},{7,4,7,1,7},
    {7,2,2,2,2},{5,5,5,5,7},{5,5,5,5,2}
};

static void gtext(int x, int y, int s, const char *t)
{
    int i, r, c, k;
    for (; *t; t++) {
        k = -1;
        for (i = 0; CH[i]; i++) if (CH[i] == *t) { k = i; break; }
        if (k >= 0)
            for (r = 0; r < 5; r++)
                for (c = 0; c < 3; c++)
                    if (GL[k][r] & (4 >> c))
                        rect(x + c * s, y + r * s, s, s);
        x += 4 * s;
    }
}

/* ------------------------------------------------------------------ */
/*  Terrain                                                            */
/* ------------------------------------------------------------------ */
static short H[TN];
static int tgen, t_hq, t_sl, t_target, t_seg;
static unsigned t_rng;

static unsigned rnd(void)
{
    t_rng = t_rng * 1664525u + 1013904223u;
    return t_rng >> 8;
}

static unsigned hsh(unsigned i)
{
    i ^= i >> 16; i *= 0x7feb352dU;
    i ^= i >> 15; i *= 0x846ca68bU;
    i ^= i >> 16;
    return i;
}

static void terrain_init(unsigned seed)
{
    t_rng = seed; t_hq = 0; t_sl = 0; t_target = 0; t_seg = 0; tgen = -1;
}

static void gen_next(void)
{
    int i = ++tgen, m;
    if (i < 40) { H[i & TMASK] = 0; t_hq = 0; return; }
    if (--t_seg <= 0) {
        m = 6 + i / 120;
        if (m > 24) m = 24;
        t_target = (int)(rnd() % (unsigned)(2 * m + 1)) - m;
        t_target -= (t_hq >> 2) / 40;          /* rappel vers la hauteur de base */
        t_seg = 8 + (int)(rnd() % 20);
    }
    if (t_sl < t_target) t_sl += 1 + (t_target - t_sl) / 4;
    else if (t_sl > t_target) t_sl -= 1 + (t_sl - t_target) / 4;
    t_hq += t_sl;
    H[i & TMASK] = (short)(t_hq >> 2);
}

/* hauteur du sol (virgule fixe) et pente (fixe) a la position x (fixe) */
static int ground_at(int xfp, int *slope)
{
    int px = xfp >> FP, i, f, h0, h1;
    if (px < 0) px = 0;
    i = px / TSTEP; f = px % TSTEP;
    h0 = H[i & TMASK]; h1 = H[(i + 1) & TMASK];
    if (slope) *slope = (h1 - h0) * 32;
    return (h0 * (TSTEP - f) + h1 * f) * 32;
}

/* ------------------------------------------------------------------ */
/*  Voiture : 2 roues reliees par une barre rigide (integration Verlet) */
/* ------------------------------------------------------------------ */
static int X[2], Y[2], PX[2], PY[2], CON[2];
static int fuel, fmaxv, runcoins, camx, camy, paused;
static unsigned seedh;
static int taken[32], ntaken;

static int eng(void)      { return 30 + 8 * sv.up[0]; }
static int vmax(void)     { return (6 << FP) + 96 * sv.up[0]; }
static int fuelmax(void)  { return 100 + 30 * sv.up[1]; }
static int torque(void)   { return 5 + 2 * sv.up[2]; }

static int is_coin(int i)
{
    return i >= 12 && (hsh((unsigned)(i / 3) ^ seedh) & 7) == 0;
}
static int is_fuel(int i)
{
    return i >= 30 && !is_coin(i) &&
           (hsh((unsigned)i * 7919u ^ seedh ^ 0x9e37u) % 70) == 0;
}
static int was_taken(int key)
{
    int k;
    for (k = 0; k < 32; k++) if (taken[k] == key) return 1;
    return 0;
}
static void take(int key) { taken[ntaken++ & 31] = key; }

static void constrain(void)
{
    int dx = X[1] - X[0], dy = Y[1] - Y[0];
    int d = isqrt((dx >> 4) * (dx >> 4) + (dy >> 4) * (dy >> 4)) << 4;
    int diff, cx, cy;
    if (d <= 0) return;
    diff = d - (BL << FP);
    cx = dx * diff / (2 * d);
    cy = dy * diff / (2 * d);
    X[0] += cx; Y[0] += cy; X[1] -= cx; Y[1] -= cy;
}

static void collide(void)
{
    int k, s, g, rv, vx;
    for (k = 0; k < 2; k++) {
        g = ground_at(X[k], &s);
        rv = (WR << FP) + ((WR << FP) * ((s * s) >> FP)) / 512;
        if (Y[k] + rv >= g) {
            vx = X[k] - PX[k];
            Y[k] = g - rv;
            PY[k] = Y[k] - ((vx * s) >> FP);
            CON[k] = 1;
        } else CON[k] = 0;
    }
}

static void physics(int gas, int brake)
{
    int k, it, s, vx, vy, ax, ay, f, t, mn;
    int cnt = CON[0] + CON[1];
    for (k = 0; k < 2; k++) {
        vx = X[k] - PX[k];
        vy = Y[k] - PY[k];
        ax = 0; ay = GRAV;
        vx -= vx >> 7;
        vy -= vy >> 8;
        if (CON[k]) {
            ground_at(X[k], &s);
            ax += GRAV * s / (ONE + ((s * s) >> FP));       /* pente */
            if (gas && fuel > 0) {                          /* moteur */
                f = ONE - (vx * ONE) / vmax();
                if (f < 0) f = 0;
                ax += eng() * f / ONE;
            }
            if (brake) {                                    /* frein / marche arriere */
                if (vx > 64) vx -= (vx >> 3) + 4;
                else if (vx > -vmax() / 3) ax -= eng() / 2;
            }
        }
        if (cnt < 2) {                                      /* rotation en l'air */
            t = torque();
            if (gas && fuel > 0) ay += (k == 0) ? t : -t;
            if (brake)           ay += (k == 0) ? -t : t;
        }
        PX[k] = X[k]; PY[k] = Y[k];
        X[k] += vx + ax;
        Y[k] += vy + ay;
    }
    for (it = 0; it < 3; it++) { constrain(); collide(); }
    mn = (tgen - TN + 8) * TSTEP;
    if (mn < 40) mn = 40;
    mn <<= FP;
    for (k = 0; k < 2; k++)
        if (X[k] < mn) { X[k] = mn; PX[k] = mn; }
}

static void pickups(void)
{
    int mx = ((X[0] + X[1]) / 2) >> FP, my = ((Y[0] + Y[1]) / 2) >> FP;
    int i0 = mx / TSTEP, i, wx, wy, dx, dy;
    for (i = i0 - 3; i <= i0 + 3; i++) {
        if (i < 0) continue;
        wx = i * TSTEP;
        wy = (ground_at(wx << FP, 0) >> FP) - 22;
        dx = wx - mx; dy = wy - my;
        if (dx * dx + dy * dy > 18 * 18) continue;
        if (is_coin(i) && !was_taken(i * 2)) { take(i * 2); runcoins += 10; }
        else if (is_fuel(i) && !was_taken(i * 2 + 1)) {
            take(i * 2 + 1);
            fuel += 35 * 256;
            if (fuel > fmaxv) fuel = fmaxv;
        }
    }
}

static int head_crash(void)
{
    int dx = X[1] - X[0], dy = Y[1] - Y[0];
    int d = isqrt((dx >> 4) * (dx >> 4) + (dy >> 4) * (dy >> 4)) << 4;
    int hx, hy;
    if (d <= 0) return 0;
    hx = (X[0] + X[1]) / 2 + (dy * (16 << FP)) / d;
    hy = (Y[0] + Y[1]) / 2 - (dx * (16 << FP)) / d;
    return hy + (3 << FP) > ground_at(hx, 0);
}

/* ------------------------------------------------------------------ */
/*  Affichage d'une image du jeu                                       */
/* ------------------------------------------------------------------ */
static int dist_m(void)
{
    int d = ((X[0] >> FP) - 100) / 20;
    return d < 0 ? 0 : d;
}

static void draw_frame(void)
{
    int sx, g, i, i0, i1, wx, wy;
    int rx, ry, fx, fy, ox, oy, mx, my, hx, hy, w;
    char buf[24];

    setc(135, 206, 235);
    rect(0, 0, LW, LH);

    for (sx = 0; sx < LW; sx += 2) {
        g = (ground_at((camx + sx) << FP, 0) >> FP) - camy;
        if (g >= LH) continue;
        if (g < 0) g = 0;
        setc(120, 80, 40);
        rect(sx, g + 3, 2, LH - g - 3);
        setc(60, 170, 60);
        rect(sx, g, 2, 3);
    }

    i0 = camx / TSTEP - 1; if (i0 < 0) i0 = 0;
    i1 = (camx + LW) / TSTEP + 1;
    for (i = i0; i <= i1; i++) {
        if (is_coin(i) && !was_taken(i * 2)) {
            wx = i * TSTEP; wy = (ground_at(wx << FP, 0) >> FP) - 22;
            setc(255, 215, 0);
            disk(wx - camx, wy - camy, 5);
        } else if (is_fuel(i) && !was_taken(i * 2 + 1)) {
            wx = i * TSTEP; wy = (ground_at(wx << FP, 0) >> FP) - 22;
            setc(200, 30, 30);
            rect(wx - camx - 5, wy - camy - 6, 10, 12);
            setc(255, 255, 255);
            rect(wx - camx - 2, wy - camy - 3, 4, 4);
        }
    }

    rx = (X[0] >> FP) - camx; ry = (Y[0] >> FP) - camy;
    fx = (X[1] >> FP) - camx; fy = (Y[1] >> FP) - camy;
    ox = ((fy - ry) * 6) / BL;
    oy = (-(fx - rx) * 6) / BL;
    setc(220, 40, 40);
    thick_line(rx + ox, ry + oy, fx + ox, fy + oy, 6);
    mx = (rx + fx) / 2; my = (ry + fy) / 2;
    hx = mx + ((fy - ry) * 16) / BL;
    hy = my - ((fx - rx) * 16) / BL;
    setc(40, 60, 200);
    thick_line(mx + ox, my + oy, hx, hy, 3);
    setc(240, 200, 160);
    disk(hx, hy, 4);
    setc(20, 20, 20);
    disk(rx, ry, WR);
    disk(fx, fy, WR);
    setc(150, 150, 150);
    disk(rx, ry, 4);
    disk(fx, fy, 4);

    /* HUD */
    w = LW / 3;
    setc(255, 255, 255);
    rect(4, 4, w + 4, 10);
    setc(60, 60, 60);
    rect(6, 6, w, 6);
    setc(fuel < 20 * 256 ? 230 : 60, fuel < 20 * 256 ? 50 : 200, 50);
    rect(6, 6, (int)((long)fuel * w / fmaxv), 6);
    setc(255, 255, 255);
    rb->snprintf(buf, sizeof(buf), "%dM", dist_m());
    gtext(4, 18, 2, buf);
    setc(255, 215, 0);
    disk(LW - 60, 11, 5);
    setc(255, 255, 255);
    rb->snprintf(buf, sizeof(buf), "%d", runcoins);
    gtext(LW - 50, 6, 2, buf);

    if (paused) {
        setc(0, 0, 0);
        rect(LW / 2 - 50, LH / 2 - 20, 100, 40);
        setc(255, 255, 255);
        gtext(LW / 2 - 30, LH / 2 - 8, 3, "PAUSE");
    }
}

/* ------------------------------------------------------------------ */
/*  Une partie                                                         */
/* ------------------------------------------------------------------ */
static void play(void)
{
    int i, held, gas, brake, pz, ev, s, target;
    int pprev = 0, stuck = 0, overt = 0, over = 0, manual = 0, vx;
    int dist, gain;
    long next, now;
    char buf[32];

    set_logical();
    seedh = (unsigned)*rb->current_tick * 2654435761u + 977u;
    terrain_init(seedh);
    for (i = 0; i < 80; i++) gen_next();
    for (i = 0; i < 32; i++) taken[i] = -1;
    ntaken = 0; runcoins = 0; paused = 0;
    X[0] = 100 << FP; X[1] = (100 + BL) << FP;
    for (i = 0; i < 2; i++) {
        Y[i] = ground_at(X[i], &s) - (WR << FP);
        PX[i] = X[i]; PY[i] = Y[i]; CON[i] = 0;
    }
    fmaxv = fuelmax() * 256;
    fuel = fmaxv;
    camx = 100 - LW / 3;
    camy = (Y[0] >> FP) - LH * 55 / 100;

    rb->backlight_ignore_timeout();
    next = *rb->current_tick;

    while (1) {
        while ((ev = rb->button_get(false)) != BUTTON_NONE)
            rb->default_event_handler(ev);
        held = rb->button_status();
        gas   = ISDOWN(held, sv.btn[A_GAS]);
        brake = ISDOWN(held, sv.btn[A_BRAKE]);
        pz    = ISDOWN(held, sv.btn[A_PAUSE]);
        if (pz && !pprev && !over) paused = !paused;
        pprev = pz;
        if (paused && brake) { manual = 1; break; }

        if (!paused && !over) {
            physics(gas, brake);
            fuel -= gas ? 10 : 2;
            if (fuel < 0) fuel = 0;
            pickups();
            vx = X[0] - PX[0]; if (vx < 0) vx = -vx;
            if (fuel <= 0 && vx < 30) stuck++; else stuck = 0;
            if (head_crash() || stuck > 100) over = 1;
        }
        if (over && ++overt > 40) break;

        while (tgen < (camx + LW) / TSTEP + 12) gen_next();
        camx = (X[0] >> FP) - LW / 3;
        if (camx < 0) camx = 0;
        target = ((Y[0] + Y[1]) / 2 >> FP) - LH * 55 / 100;
        camy += (target - camy) / 6;

        draw_frame();
        rb->lcd_update();

        next += 2;
        now = *rb->current_tick;
        if (now < next) rb->sleep(next - now);
        else next = now;
    }

    rb->backlight_use_settings();

    dist = dist_m();
    gain = runcoins + dist / 10;
    sv.coins += gain;
    if (dist > sv.best) sv.best = dist;
    save_cfg();

    if (!manual) {
        paused = 0;
        draw_frame();
        setc(0, 0, 0);
        rect(LW / 2 - 75, LH / 2 - 45, 150, 90);
        setc(255, 255, 255);
        gtext(LW / 2 - 36, LH / 2 - 38, 2, "GAME OVER");
        rb->snprintf(buf, sizeof(buf), "DIST %dM", dist);
        gtext(LW / 2 - 66, LH / 2 - 16, 2, buf);
        rb->snprintf(buf, sizeof(buf), "COINS %d", gain);
        gtext(LW / 2 - 66, LH / 2 + 2, 2, buf);
        rb->snprintf(buf, sizeof(buf), "BEST %dM", sv.best);
        gtext(LW / 2 - 66, LH / 2 + 20, 2, buf);
        rb->lcd_update();
        rb->sleep(HZ);
        while (rb->button_status()) rb->sleep(HZ / 20);
        while (!rb->button_status()) {
            while ((ev = rb->button_get(false)) != BUTTON_NONE)
                rb->default_event_handler(ev);
            rb->sleep(HZ / 20);
        }
        while (rb->button_status()) rb->sleep(HZ / 20);
    }
}

/* ------------------------------------------------------------------ */
/*  Menus (toujours en portrait, avec les touches standard Rockbox)    */
/* ------------------------------------------------------------------ */
static void ui_clear(void)
{
    rb->lcd_set_background(LCD_RGBPACK(255, 255, 255));
    rb->lcd_set_foreground(LCD_RGBPACK(0, 0, 0));
    rb->lcd_set_drawmode(DRMODE_SOLID);
    rb->lcd_clear_display();
}

static int run_menu(const char *title, char it[][44], int n, int sel)
{
    int fh = 8, fw, i, act;
    char line[48];
    rb->lcd_getstringsize((const unsigned char *)"A", &fw, &fh);
    fh += 3;
    while (1) {
        ui_clear();
        PUTS(2, 2, title);
        for (i = 0; i < n; i++) {
            rb->snprintf(line, sizeof(line), "%s%s", i == sel ? "> " : "  ", it[i]);
            PUTS(2, 2 + fh * (i + 2), line);
        }
        rb->lcd_update();
        act = rb->get_action(CONTEXT_STD, TIMEOUT_BLOCK);
        switch (act) {
        case ACTION_STD_PREV:
        case ACTION_STD_PREVREPEAT: sel = (sel + n - 1) % n; break;
        case ACTION_STD_NEXT:
        case ACTION_STD_NEXTREPEAT: sel = (sel + 1) % n; break;
        case ACTION_STD_OK:         return sel;
        case ACTION_STD_CANCEL:
        case ACTION_STD_MENU:       return -1;
        default: break;
        }
    }
}

/* attend l'appui sur un bouton et renvoie son code brut */
static int learn(const char *name)
{
    char b[48];
    int ev, code, t = 0;
    ui_clear();
    PUTS(4, 6, "Press the button");
    rb->snprintf(b, sizeof(b), "for:  %s", name);
    PUTS(4, 24, b);
    rb->lcd_update();
    while (rb->button_status() && t++ < 100) rb->sleep(HZ / 20);
    while (1) {
        ev = rb->button_get(true);
        if (ev == BUTTON_NONE || (ev & BUTTON_REL)) continue;
        code = ev & ~(BUTTON_REPEAT | BUTTON_REL);
        if (code == 0) continue;
        t = 0;
        while (rb->button_status() && t++ < 100) rb->sleep(HZ / 20);
        return code;
    }
}

static int controls_set(void)
{
    int i;
    for (i = 0; i < NACT; i++) if (sv.btn[i] == 0) return 0;
    return 1;
}

static void controls_menu(void)
{
    static const char *nm[NACT] = { "Gas", "Brake", "Pause" };
    char it[NACT + 2][44];
    int sel = 0, i, r;
    while (1) {
        for (i = 0; i < NACT; i++) {
            if (sv.btn[i]) rb->snprintf(it[i], 44, "%s: 0x%x", nm[i], sv.btn[i]);
            else           rb->snprintf(it[i], 44, "%s: (not set)", nm[i]);
        }
        rb->snprintf(it[NACT], 44, "Set all");
        rb->snprintf(it[NACT + 1], 44, "Back");
        r = run_menu("CONTROLS", it, NACT + 2, sel);
        if (r < 0 || r == NACT + 1) break;
        sel = r;
        if (r == NACT) { for (i = 0; i < NACT; i++) sv.btn[i] = learn(nm[i]); }
        else sv.btn[r] = learn(nm[r]);
        save_cfg();
    }
}

static void shop(void)
{
    char it[4][44], t[44];
    int sel = 0, i, r, cost;
    while (1) {
        for (i = 0; i < 3; i++) {
            if (sv.up[i] >= MAXUP) rb->snprintf(it[i], 44, "%s L%d MAX", UNAME[i], sv.up[i]);
            else rb->snprintf(it[i], 44, "%s L%d  cost %d", UNAME[i], sv.up[i],
                              40 * (sv.up[i] + 1) * (sv.up[i] + 1));
        }
        rb->snprintf(it[3], 44, "Back");
        rb->snprintf(t, sizeof(t), "SHOP  coins: %d", sv.coins);
        r = run_menu(t, it, 4, sel);
        if (r < 0 || r == 3) break;
        sel = r;
        if (sv.up[r] >= MAXUP) { rb->splash(HZ, "Already max"); continue; }
        cost = 40 * (sv.up[r] + 1) * (sv.up[r] + 1);
        if (sv.coins >= cost) {
            sv.coins -= cost;
            sv.up[r]++;
            save_cfg();
        } else rb->splash(HZ, "Not enough coins");
    }
}

static void main_loop(void)
{
    char it[6][44], t[44], c[2][44];
    int sel = 0, r, i;
    while (1) {
        rb->snprintf(it[0], 44, "Play");
        rb->snprintf(it[1], 44, "Shop (coins: %d)", sv.coins);
        rb->snprintf(it[2], 44, "View: %s", ONAME[sv.orient]);
        rb->snprintf(it[3], 44, "Controls");
        rb->snprintf(it[4], 44, "Erase save");
        rb->snprintf(it[5], 44, "Quit");
        rb->snprintf(t, sizeof(t), "HILL CLIMB  best %dm", sv.best);
        r = run_menu(t, it, 6, sel);
        if (r < 0 || r == 5) return;
        sel = r;
        switch (r) {
        case 0:
            if (!controls_set()) {
                static const char *nm[NACT] = { "Gas", "Brake", "Pause" };
                for (i = 0; i < NACT; i++) if (sv.btn[i] == 0) sv.btn[i] = learn(nm[i]);
                save_cfg();
            }
            play();
            break;
        case 1: shop(); break;
        case 2: sv.orient = (sv.orient + 1) % 3; save_cfg(); break;
        case 3: controls_menu(); break;
        case 4:
            rb->snprintf(c[0], 44, "No");
            rb->snprintf(c[1], 44, "Yes, erase everything");
            if (run_menu("ERASE SAVE ?", c, 2, 0) == 1) { defaults(); save_cfg(); }
            break;
        }
    }
}

enum plugin_status plugin_start(const void *parameter)
{
    (void)parameter;
    load_cfg();
    main_loop();
    save_cfg();
    return PLUGIN_OK;
}
