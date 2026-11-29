/*
 * HILL CLIMB - petit jeu de course 2D pour Rockbox (cible : FiiO M3K, 240x320)
 *  - orientation reglable : portrait / paysage (haut a gauche) / paysage (haut a droite)
 *  - touches 100% reglables : le jeu "apprend" n'importe quel bouton (volume, tactile...)
 *  - boutique d'ameliorations + sauvegarde dans /.rockbox/hillclimb.cfg
 * Tout est en entiers (pas de float) : virgule fixe 8.8
 */
#include "plugin.h"

#define SAVE_FILE ROCKBOX_DIR "/hillclimb.cfg"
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
