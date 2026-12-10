/*
 * HILL CLIMB - OZ EDITION   pour Rockbox (cible : FiiO M3K, 240x320)
 * Cree par Otniel Zeitoun - OZ Studio
 *
 *  - 5 voitures, 5 maps, 5 ameliorations par voiture, une monnaie, 3 etoiles par map
 *  - tricks comptes en l'air (backflip / frontflip / double / triple...), air time, wheelie
 *  - 16 trophees, statistiques, tout est sauvegarde
 *  - FIN : 3 etoiles (1500 m) sur chaque map => titre LEGEND, puis le jeu continue a l'infini
 *  - toute l'interface est dessinee par le jeu : elle tourne avec l'orientation choisie
 *  - touches 100% reglables (le jeu "apprend" n'importe quel bouton)
 *
 * Tout en entiers (pas de float) : virgule fixe 8.8
 */
#include "plugin.h"

#define SAVE_FILE ROCKBOX_DIR "/hillclimb.cfg"
#define MAGIC     0x48433036

#define FP     8
#define ONE    (1 << FP)
#define TN     512
#define TMASK  (TN - 1)
#define TSTEP  8

#define NV     10
#define NM     10
#define NUP    5
#define NA     20
#define MAXUP  6
#define NACT   6
#define GOAL   1500

enum { A_GAS, A_BRAKE, A_LBACK, A_LFWD, A_PAUSE, A_RESTART };
enum { O_PORT, O_LEFT, O_RIGHT };
enum { K_MEADOW, K_DESERT, K_ARCTIC, K_MOON, K_VOLCANO, K_JUNGLE, K_CITY, K_CANDY, K_BEACH, K_MARS };

/* ------------------------------------------------------------------ */
/*  Donnees                                                            */
/* ------------------------------------------------------------------ */
struct veh {
    const char *name;
    int price, bl, wr, eng, vmax, fuel, air, base, headv, spr;
    int c1[3], c2[3];
};
static const struct veh VH[NV] = {
    /* nom        prix  bl wr eng vm fuel air base head spr   couleur 1         couleur 2 */
    { "JEEP",        0, 30,  8, 30, 6, 100, 5,  40, 16, 40, {222, 48, 40}, {250,200, 60} },
    { "MOTO",      800, 26,  7, 34, 7,  90, 8,  60, 17, 30, { 40,130,230}, {240,240,240} },
    { "TRUCK",    2500, 36, 10, 42, 5, 140, 3,  80, 19, 25, { 50,150, 70}, {230,230,230} },
    { "BUGGY",    5000, 30,  9, 38, 7, 110, 7, 100, 17, 60, {250,190, 30}, { 40, 40, 40} },
    { "MONSTER",  9000, 40, 13, 48, 7, 160, 4, 130, 22, 75, {140, 50,200}, {250,120, 30} },
    { "HOTROD",  14000, 32,  9, 44, 8, 105, 5, 150, 15, 35, {230, 60, 20}, {255,210, 60} },
    { "RALLY",   20000, 30,  8, 46, 8, 120, 6, 170, 16, 50, { 30, 90,200}, {245,245,250} },
    { "TANK",    28000, 38, 11, 54, 5, 200, 2, 200, 20, 10, { 80,110, 64}, { 50, 64, 44} },
    { "ROVER",   40000, 34, 10, 40, 6, 160, 8, 230, 18, 80, {236,236,244}, {240,190, 60} },
    { "SUPERCAR",60000, 34,  8, 60, 9, 120, 6, 260, 14, 30, { 20,210,230}, {240, 50,180} }
};

struct map {
    const char *name;
    int price, grav, grip, hill, kind;
    int sk1[3], sk2[3], top[3], dirt[3], dirt2[3], far[3], near[3];
};
static const struct map MP[NM] = {
    { "MEADOW",     0, 30, 100,  6, K_MEADOW,  { 70,150,230}, {190,230,255}, { 84,190, 70}, {130, 86, 48}, { 96, 62, 34}, {150,185,220}, {110,160,130} },
    { "BEACH",   1500, 30,  92,  6, K_BEACH,   { 50,170,240}, {200,240,255}, {246,224,150}, {226,192,112}, {190,152, 84}, {120,190,230}, {236,210,140} },
    { "DESERT",  3500, 30,  92,  8, K_DESERT,  {240,150, 80}, {255,225,160}, {236,200,110}, {205,140, 70}, {160,100, 50}, {225,160,110}, {200,120, 80} },
    { "JUNGLE",  6000, 30,  80,  8, K_JUNGLE,  { 30,110,100}, {140,205,165}, { 70,170, 55}, {112, 72, 42}, { 72, 46, 28}, { 30,100, 80}, { 24, 78, 52} },
    { "ARCTIC",  9000, 30,  65,  8, K_ARCTIC,  {120,170,220}, {225,240,255}, {250,252,255}, {150,190,225}, {110,150,195}, {170,200,230}, {210,225,245} },
    { "CITY",   13000, 30, 100,  7, K_CITY,    { 18,  8, 48}, {130, 44,120}, {120,120,140}, { 58, 58, 72}, { 36, 36, 50}, { 40, 24, 80}, { 26, 16, 56} },
    { "MARS",   18000, 22,  90,  9, K_MARS,    {120, 48, 36}, {232,150,104}, {200,104, 66}, {156, 74, 46}, {104, 48, 30}, {176, 80, 52}, {132, 56, 38} },
    { "MOON",   24000, 17, 100,  9, K_MOON,    {  5,  5, 20}, { 30, 30, 60}, {190,190,200}, {120,120,130}, { 80, 80, 92}, { 60, 60, 85}, { 90, 90,110} },
    { "CANDY",  32000, 26,  72,  8, K_CANDY,   {255,150,205}, {200,235,255}, {255,240,250}, {236,128,176}, {196, 86,146}, {255,175,215}, {170,232,212} },
    { "VOLCANO",45000, 36,  85, 11, K_VOLCANO, { 50, 10, 10}, {200, 70, 30}, { 70, 55, 50}, { 50, 38, 36}, { 30, 22, 22}, {110, 40, 30}, { 70, 28, 24} }
};

static const char *UNAME[NUP] = { "ENGINE", "TIRES", "FUEL TANK", "AIR CONTROL", "MAGNET" };

struct ach { const char *name, *desc; int reward; };
static const struct ach AC[NA] = {
    { "FIRST BACKFLIP",  "DO A BACKFLIP",                100 },
    { "FIRST FRONTFLIP", "DO A FRONTFLIP",               100 },
    { "DOUBLE FLIP",     "2 FLIPS IN ONE JUMP",          200 },
    { "TRIPLE FLIP",     "3 FLIPS IN ONE JUMP",          500 },
    { "500 M RUN",       "REACH 500 M IN ONE RUN",       150 },
    { "1000 M RUN",      "REACH 1000 M IN ONE RUN",      400 },
    { "2500 M RUN",      "REACH 2500 M IN ONE RUN",     1500 },
    { "10 KM TOTAL",     "DRIVE 10000 M IN TOTAL",       500 },
    { "100 FLIPS",       "100 FLIPS IN TOTAL",           800 },
    { "EARN 2000",       "EARN 2000 COINS IN TOTAL",     300 },
    { "OWN 3 CARS",      "BUY 3 VEHICLES",               600 },
    { "ALL MAPS",        "UNLOCK EVERY MAP",            3000 },
    { "MAX UPGRADE",     "MAX OUT ONE UPGRADE",          500 },
    { "10 WHEELIES",     "10 WHEELIES IN TOTAL",         300 },
    { "5 S AIR",         "5 SECONDS IN THE AIR",         400 },
    { "LEGEND",          "3 STARS ON EVERY MAP",        8000 },
    { "COLLECTOR",       "OWN 6 VEHICLES",              1500 },
    { "WORLD TOUR",      "500 M ON 5 DIFFERENT MAPS",   2500 },
    { "BOUNCY",          "5 BIG BOUNCES IN ONE RUN",     300 },
    { "QUAD FLIP",       "4 FLIPS IN ONE JUMP",         1500 }
};

static const int MSTONE[] = { 100, 250, 500, 750, 1000, 1500, 2000, 3000, 4000, 5000, 7500, 10000 };
#define NMSTONE ((int)(sizeof(MSTONE) / sizeof(MSTONE[0])))
static const int STAR_D[3] = { 500, 1000, 1500 };
static const int STAR_R[3] = { 200, 500, 1000 };

static const char *ONAME[3] = { "PORTRAIT", "LAND LEFT", "LAND RIGHT" };
static const char *GNAME[3] = { "LOW", "MEDIUM", "HIGH" };
static const char *ANAME[3] = { "OFF", "LOW", "HIGH" };
static const char *CNAME[NACT] = { "GAS", "BRAKE", "LEAN BACK", "LEAN FWD", "PAUSE", "RESTART" };

/* ------------------------------------------------------------------ */
/*  Sauvegarde                                                         */
/* ------------------------------------------------------------------ */
struct save {
    int magic, orient, coins, veh, map, own_veh, own_map, ending, ach;
    int gfx, assist, popups, seen;
    int btn[NACT];
    int up[NV][NUP];
    int best[NM];
    int stars[NM];
    int tot_dist, tot_back, tot_front, tot_wheel, tot_coins, runs, best_air, best_flips, best_bounce;
    int showfps, autogfx;                 /* ajoutes apres coup : toujours a la fin */
};
#define SAVE_OLD_SIZE 392              /* taille de la version precedente (compatibilite) */
static struct save sv;

#define ISDOWN(h, c) ((c) != 0 && ((h) & (c)) == (c))

static void defaults(void)
{
    int i, j;
    sv.magic = MAGIC; sv.orient = O_PORT; sv.coins = 0;
    sv.veh = 0; sv.map = 0; sv.own_veh = 1; sv.own_map = 1; sv.ending = 0; sv.ach = 0;
    sv.gfx = 2; sv.assist = 1; sv.popups = 1; sv.seen = 0;
    for (i = 0; i < NACT; i++) sv.btn[i] = 0;
    for (i = 0; i < NV; i++) for (j = 0; j < NUP; j++) sv.up[i][j] = 0;
    for (i = 0; i < NM; i++) { sv.best[i] = 0; sv.stars[i] = 0; }
    sv.tot_dist = sv.tot_back = sv.tot_front = sv.tot_wheel = 0;
    sv.tot_coins = sv.runs = sv.best_air = sv.best_flips = sv.best_bounce = 0;
    sv.showfps = 0; sv.autogfx = 1;
}

/* Sauvegarde robuste : on ecrit, on RELIT et on compare ; si ca echoue on essaie la racine. */
#define SAVE_FILE2 "/hillclimb.sav"
enum { SV_NEW, SV_LOADED, SV_BADFILE };
static int save_state;       /* ce qui s'est passe au chargement */
static int save_ok;          /* 1 si la derniere ecriture a ete verifiee */
static int save_where;       /* 0 aucun, 1 /.rockbox, 2 racine */
static int save_err;         /* dernier code d'erreur (0 = aucune) */
static struct save sv_tmp;

static void bzero_(void *dst, int n)
{
    volatile unsigned char *d = (volatile unsigned char *)dst;
    while (n-- > 0) *d++ = 0;
}
static void bcopy_(void *dst, const void *src, int n)
{
    volatile unsigned char *d = (volatile unsigned char *)dst;
    const volatile unsigned char *s = (const volatile unsigned char *)src;
    while (n-- > 0) *d++ = *s++;
}

static int same_bytes(const void *a, const void *b, int n)
{
    const unsigned char *x = (const unsigned char *)a, *y = (const unsigned char *)b;
    int i;
    for (i = 0; i < n; i++) if (x[i] != y[i]) return 0;
    return 1;
}

static int write_file(const char *path)
{
    int fd, n;
    fd = rb->open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0) return -1;
    n = (int)rb->write(fd, &sv, sizeof(sv));
    rb->close(fd);
    if (n != (int)sizeof(sv)) return -2;
    fd = rb->open(path, O_RDONLY);                       /* verification : on relit */
    if (fd < 0) return -3;
    n = (int)rb->read(fd, &sv_tmp, sizeof(sv_tmp));
    rb->close(fd);
    if (n != (int)sizeof(sv_tmp)) return -4;
    if (!same_bytes(&sv, &sv_tmp, (int)sizeof(sv))) return -5;
    return 0;
}

static void save_cfg(void)
{
    int r = write_file(SAVE_FILE);
    if (r == 0) { save_ok = 1; save_where = 1; save_err = 0; return; }
    save_err = -r;
    r = write_file(SAVE_FILE2);
    if (r == 0) { save_ok = 1; save_where = 2; return; }
    save_ok = 0; save_where = 0; save_err = save_err * 10 - r;
}

static int valid_save(const struct save *t)
{
    return t->magic == MAGIC && t->veh >= 0 && t->veh < NV && t->map >= 0 && t->map < NM
        && t->orient >= 0 && t->orient <= 2 && t->gfx >= 0 && t->gfx <= 2
        && t->assist >= 0 && t->assist <= 2;
}

static int read_file(const char *path)
{
    int fd, n;
    fd = rb->open(path, O_RDONLY);
    if (fd < 0) return 0;                                /* pas de fichier */
    bzero_(&sv_tmp, (int)sizeof(sv_tmp));
    n = (int)rb->read(fd, &sv_tmp, sizeof(sv_tmp));
    rb->close(fd);
    if (n < SAVE_OLD_SIZE || n > (int)sizeof(sv_tmp) || !valid_save(&sv_tmp)) return -1;
    if (n < (int)sizeof(sv_tmp)) { sv_tmp.showfps = 0; sv_tmp.autogfx = 1; }    /* ancienne sauvegarde : valeurs par defaut */
    bcopy_(&sv, &sv_tmp, (int)sizeof(sv));
    return 1;
}

static void load_cfg(void)
{
    int r;
    defaults();
    save_state = SV_NEW; save_ok = 1; save_where = 0; save_err = 0;
    r = read_file(SAVE_FILE);
    if (r != 1) {
        int r2 = read_file(SAVE_FILE2);
        if (r2 == 1) r = 1; else if (r2 < 0 || r < 0) r = -1; else r = 0;
    }
    if (r == 1) save_state = SV_LOADED;
    else if (r < 0) { save_state = SV_BADFILE; defaults(); }
    sv.own_veh |= 1; sv.own_map |= 1;
}

static int map_of_kind(int kind)
{
    int i;
    for (i = 0; i < NM; i++) if (MP[i].kind == kind) return i;
    return 0;
}

/* ------------------------------------------------------------------ */
/*  Primitives de dessin (ecran "logique" avec rotation)               */
/* ------------------------------------------------------------------ */
static int LW, LH;           /* taille logique */
static int CLY0, CLY1;       /* fenetre de clipping verticale */
static int gt;               /* compteur d'images global (animations) */

/* ---- generated: font 5x7 + sin table ---- */
static const char GCH[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.:,-+/%!?><*()'";
static const unsigned char GLYPHS[52][7] = {
    {0,0,0,0,0,0,0}, /*   */
    {14,17,17,31,17,17,17}, /* A */
    {30,17,17,30,17,17,30}, /* B */
    {14,17,16,16,16,17,14}, /* C */
    {28,18,17,17,17,18,28}, /* D */
    {31,16,16,30,16,16,31}, /* E */
    {31,16,16,30,16,16,16}, /* F */
    {14,17,16,23,17,17,15}, /* G */
    {17,17,17,31,17,17,17}, /* H */
    {14,4,4,4,4,4,14}, /* I */
    {7,2,2,2,2,18,12}, /* J */
    {17,18,20,24,20,18,17}, /* K */
    {16,16,16,16,16,16,31}, /* L */
    {17,27,21,21,17,17,17}, /* M */
    {17,25,21,19,17,17,17}, /* N */
    {14,17,17,17,17,17,14}, /* O */
    {30,17,17,30,16,16,16}, /* P */
    {14,17,17,17,21,18,13}, /* Q */
    {30,17,17,30,20,18,17}, /* R */
    {15,16,16,14,1,1,30}, /* S */
    {31,4,4,4,4,4,4}, /* T */
    {17,17,17,17,17,17,14}, /* U */
    {17,17,17,17,17,10,4}, /* V */
    {17,17,17,21,21,21,10}, /* W */
    {17,17,10,4,10,17,17}, /* X */
    {17,17,10,4,4,4,4}, /* Y */
    {31,1,2,4,8,16,31}, /* Z */
    {14,17,19,21,25,17,14}, /* 0 */
    {4,12,4,4,4,4,14}, /* 1 */
    {14,17,1,2,4,8,31}, /* 2 */
    {30,1,1,14,1,1,30}, /* 3 */
    {2,6,10,18,31,2,2}, /* 4 */
    {31,16,30,1,1,17,14}, /* 5 */
    {6,8,16,30,17,17,14}, /* 6 */
    {31,1,2,4,8,8,8}, /* 7 */
    {14,17,17,14,17,17,14}, /* 8 */
    {14,17,17,15,1,2,12}, /* 9 */
    {0,0,0,0,0,12,12}, /* . */
    {0,4,4,0,4,4,0}, /* : */
    {0,0,0,0,12,4,8}, /* , */
    {0,0,0,31,0,0,0}, /* - */
    {0,4,4,31,4,4,0}, /* + */
    {1,1,2,4,8,16,16}, /* / */
    {25,25,2,4,8,19,19}, /* % */
    {4,4,4,4,4,0,4}, /* ! */
    {14,17,1,2,4,0,4}, /* ? */
    {16,8,4,2,4,8,16}, /* > */
    {1,2,4,8,4,2,1}, /* < */
    {0,21,14,31,14,21,0}, /* * */
    {2,4,8,8,8,4,2}, /* ( */
    {8,4,2,2,2,4,8}, /* ) */
    {4,4,8,0,0,0,0}, /* ' */
};
static const short SIN64[64] = {
    0, 25, 50, 74, 98, 121, 142, 162, 181, 198, 213, 226, 237, 245, 251, 255,
    256, 255, 251, 245, 237, 226, 213, 198, 181, 162, 142, 121, 98, 74, 50, 25,
    0, -25, -50, -74, -98, -121, -142, -162, -181, -198, -213, -226, -237, -245, -251, -255,
    -256, -255, -251, -245, -237, -226, -213, -198, -181, -162, -142, -121, -98, -74, -50, -25,
};


static void set_logical(void)
{
    if (sv.orient == O_PORT) { LW = LCD_WIDTH;  LH = LCD_HEIGHT; }
    else                     { LW = LCD_HEIGHT; LH = LCD_WIDTH;  }
    CLY0 = 0; CLY1 = LH;
}

static int clampi_(int v) { return v < 0 ? 0 : (v > 255 ? 255 : v); }

static void setc(int r, int g, int b)
{
    r = clampi_(r); g = clampi_(g); b = clampi_(b);
    rb->lcd_set_foreground(LCD_RGBPACK(r, g, b));
}
static void setcv(const int *c) { setc(c[0], c[1], c[2]); }

static int ZS = 256, ZX, ZY;       /* zoom de camera (8.8) autour du pivot (ZX,ZY) : 256 = pas de zoom */

static void rect(int x, int y, int w, int h)
{
    if (ZS != 256) {
        int x0 = ZX + (((x - ZX) * ZS) >> 8), x1 = ZX + (((x + w - ZX) * ZS) >> 8);
        int y0 = ZY + (((y - ZY) * ZS) >> 8), y1 = ZY + (((y + h - ZY) * ZS) >> 8);
        if (x1 <= x0) x1 = x0 + 1;
        if (y1 <= y0) y1 = y0 + 1;
        x = x0; y = y0; w = x1 - x0; h = y1 - y0;
    }
    if (x < 0) { w += x; x = 0; }
    if (y < CLY0) { h -= CLY0 - y; y = CLY0; }
    if (x + w > LW) w = LW - x;
    if (y + h > CLY1) h = CLY1 - y;
    if (w <= 0 || h <= 0) return;
    switch (sv.orient) {
    case O_PORT: rb->lcd_fillrect(x, y, w, h); break;
    case O_LEFT: rb->lcd_fillrect(LCD_WIDTH - (y + h), x, h, w); break;
    default:     rb->lcd_fillrect(y, LCD_HEIGHT - (x + w), h, w); break;
    }
}

static int iabs(int v) { return v < 0 ? -v : v; }
static int imin(int a, int b) { return a < b ? a : b; }
static int imax(int a, int b) { return a > b ? a : b; }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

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

static unsigned hsh(unsigned i)
{
    i ^= i >> 16; i *= 0x7feb352dU;
    i ^= i >> 15; i *= 0x846ca68bU;
    i ^= i >> 16;
    return i;
}

static int mixv(int a, int b, int t, int n) { return a + (b - a) * t / n; }

/* disque plein */
static void disk(int cx, int cy, int r)
{
    int dy, dx;
    if (r <= 0) { rect(cx, cy, 1, 1); return; }
    for (dy = -r; dy <= r; dy++) {
        dx = isqrt(r * r - dy * dy);
        rect(cx - dx, cy + dy, 2 * dx + 1, 1);
    }
}

/* ellipse pleine (rayons rx, ry) */
static void ellipse(int cx, int cy, int rx, int ry)
{
    int dy, dx;
    if (ry <= 0 || rx <= 0) return;
    for (dy = -ry; dy <= ry; dy++) {
        dx = isqrt(ry * ry - dy * dy) * rx / ry;
        rect(cx - dx, cy + dy, 2 * dx + 1, 1);
    }
}

static void thick_line(int x0, int y0, int x1, int y1, int t)
{
    int dx = x1 - x0, dy = y1 - y0, n, i;
    n = imax(iabs(dx), iabs(dy));
    if (n == 0) { rect(x0 - t / 2, y0 - t / 2, t, t); return; }
    for (i = 0; i <= n; i++)
        rect(x0 + dx * i / n - t / 2, y0 + dy * i / n - t / 2, t, t);
}

/* rectangle arrondi */
static void rrect(int x, int y, int w, int h, int r)
{
    int i, ins;
    if (w <= 0 || h <= 0) return;
    if (r * 2 > h) r = h / 2;
    if (r * 2 > w) r = w / 2;
    if (r <= 0) { rect(x, y, w, h); return; }
    for (i = 0; i < r; i++) {
        ins = r - isqrt(r * r - (r - i) * (r - i));
        rect(x + ins, y + i, w - 2 * ins, 1);
        rect(x + ins, y + h - 1 - i, w - 2 * ins, 1);
    }
    rect(x, y + r, w, h - 2 * r);
}

/* degrade vertical */
static void vgrad(int x, int y, int w, int h, const int *c1, const int *c2, int bands)
{
    int k, y0, y1;
    if (bands > h) bands = h;
    if (bands < 1) bands = 1;
    for (k = 0; k < bands; k++) {
        y0 = y + h * k / bands;
        y1 = y + h * (k + 1) / bands;
        setc(mixv(c1[0], c2[0], k, bands), mixv(c1[1], c2[1], k, bands), mixv(c1[2], c2[2], k, bands));
        rect(x, y0, w, y1 - y0);
    }
}

/* polygone (pair-impair) rempli, jusqu'a 12 sommets */
static void fpoly(const int *px, const int *py, int n)
{
    int miny = 100000, maxy = -100000, y, i, j, nx, t, y0, y1;
    int xs[12];
    if (n < 3 || n > 12) return;
    for (i = 0; i < n; i++) { miny = imin(miny, py[i]); maxy = imax(maxy, py[i]); }
    miny = imax(miny, -500); maxy = imin(maxy, LH + 500);    /* le vrai decoupage se fait dans rect() (zoom) */
    for (y = miny; y <= maxy; y++) {
        nx = 0;
        for (i = 0; i < n; i++) {
            j = (i + 1) % n;
            y0 = py[i]; y1 = py[j];
            if ((y0 <= y && y1 > y) || (y1 <= y && y0 > y)) {
                if (nx < 12) xs[nx++] = px[i] + (y - y0) * (px[j] - px[i]) / (y1 - y0);
            }
        }
        for (i = 1; i < nx; i++) {              /* tri par insertion */
            t = xs[i];
            for (j = i - 1; j >= 0 && xs[j] > t; j--) xs[j + 1] = xs[j];
            xs[j + 1] = t;
        }
        for (i = 0; i + 1 < nx; i += 2)
            rect(xs[i], y, xs[i + 1] - xs[i] + 1, 1);
    }
}

static void tri3(int x0, int y0, int x1, int y1, int x2, int y2)
{
    int px[3], py[3];
    px[0] = x0; py[0] = y0; px[1] = x1; py[1] = y1; px[2] = x2; py[2] = y2;
    fpoly(px, py, 3);
}

/* etoile a 5 branches */
static void star5(int cx, int cy, int R)
{
    int px[10], py[10], k, a, r;
    for (k = 0; k < 10; k++) {
        a = (k * 64 + 5) / 10 - 16;            /* -90 degres : pointe en haut */
        r = (k & 1) ? R * 45 / 100 : R;
        px[k] = cx + SIN64[(a + 16) & 63] * r / 256;
        py[k] = cy + SIN64[a & 63] * r / 256;
    }
    fpoly(px, py, 10);
}

/* ------------------------------------------------------------------ */
/*  Texte                                                              */
/* ------------------------------------------------------------------ */
static int slen(const char *s) { int n = 0; while (s[n]) n++; return n; }
static int tw(const char *s, int sc) { int n = slen(s); return n ? n * 6 * sc - sc : 0; }

static void gt_text(int x, int y, int sc, const char *s)
{
    int i, r, c, c2, k, ch;
    for (; *s; s++) {
        ch = *s; if (ch >= 'a' && ch <= 'z') ch -= 32;
        k = -1;
        for (i = 0; GCH[i]; i++) if (GCH[i] == ch) { k = i; break; }
        if (k > 0)
            for (r = 0; r < 7; r++) {
                c = 0;
                while (c < 5) {
                    if (GLYPHS[k][r] & (16 >> c)) {
                        c2 = c;
                        while (c2 < 5 && (GLYPHS[k][r] & (16 >> c2))) c2++;
                        rect(x + c * sc, y + r * sc, (c2 - c) * sc, sc);
                        c = c2;
                    } else c++;
                }
            }
        x += 6 * sc;
    }
}

/* texte avec ombre : couleur (r,g,b) */
static void gts(int x, int y, int sc, const char *s, int r, int g, int b)
{
    setc(10, 10, 25);
    gt_text(x + (sc > 1 ? sc / 2 + 1 : 1), y + (sc > 1 ? sc / 2 + 1 : 1), sc, s);
    setc(r, g, b);
    gt_text(x, y, sc, s);
}
/* texte centre / aligne a droite */
static void gts_c(int cx, int y, int sc, const char *s, int r, int g, int b)
{ gts(cx - tw(s, sc) / 2, y, sc, s, r, g, b); }
static void gts_r(int rx, int y, int sc, const char *s, int r, int g, int b)
{ gts(rx - tw(s, sc), y, sc, s, r, g, b); }

/* nom lisible d'un bouton */
static void btn_name(int code, char *buf, int n)
{
    int i, bits = 0, last = 0;
    if (!code) { rb->snprintf(buf, n, "NOT SET"); return; }
    for (i = 0; i < 31; i++) if (code & (1 << i)) { bits++; last = i; }
    if (bits == 1) rb->snprintf(buf, n, "KEY %d", last);
    else           rb->snprintf(buf, n, "COMBO %x", code);
}

/* ------------------------------------------------------------------ */
/*  Parametres d'une partie (voiture + map + ameliorations)            */
/* ------------------------------------------------------------------ */
static int BLv, WRv, GRAVv, ENG, VMAX, GRIP, TQ, MAG, HILL, HEADV, fmaxv;
static int BOUNCE, SPK, SPD, SPT;      /* rebond (8.8), raideur, amortissement, debattement du ressort */

static void setup_params(void)
{
    const struct veh *v = &VH[sv.veh];
    const struct map *m = &MP[sv.map];
    int *u = sv.up[sv.veh];
    BLv = v->bl; WRv = v->wr; GRAVv = m->grav; HILL = m->hill; HEADV = v->headv;
    ENG = v->eng + 6 * u[0];
    VMAX = (v->vmax << FP) + 64 * u[0];
    GRIP = m->grip + 8 * u[1];
    if (GRIP > 130) GRIP = 130;
    fmaxv = (v->fuel + 25 * u[2]) * 256;
    TQ = v->air * 4 + 4 * u[3];
    MAG = 18 + 5 * u[4];
    BOUNCE = v->spr * 256 / 170;                 /* restitution a l'atterrissage : 0 = sec, ~0.47 = tres rebondissant */
    BOUNCE = BOUNCE * imin(GRAVv, 30) / 30;      /* en faible gravite un rebond monte tres haut : on l'adoucit */
    SPK = 30;                                    /* ressort de caisse : raideur */
    SPD = 6 + (100 - v->spr) / 8;                /* amortissement (voiture souple = oscille plus) */
    SPT = 3 + v->wr / 4;                         /* debattement max en pixels (vers le haut) */
}

/* ------------------------------------------------------------------ */
/*  Terrain : collines + tremplins, sans fin                           */
/* ------------------------------------------------------------------ */
struct fstep { signed char tgt, n; };
static const struct fstep F_KICK[] = { {100, 6}, {-14, 6}, {0, 4}, {0, 0} };
static const struct fstep F_JUMP[] = { {100, 6}, {-34,26}, {0, 3}, {8,14}, {0, 0} };
static const struct fstep F_BIG[]  = { {101, 8}, {-38,40}, {0, 3}, {8,24}, {0, 0} };
static const struct fstep F_ROLL[] = { { 14, 3}, {-14, 3}, { 14, 3}, {-14, 3}, {0, 2}, {0, 0} };
static const struct fstep F_HUMP[] = { { 16, 6}, {-16, 6}, {0, 3}, {0, 0} };
static const struct fstep *const FEATS[5] = { F_KICK, F_JUMP, F_BIG, F_ROLL, F_HUMP };

static short H[TN];
static int tgen, t_hq, t_sl, t_target, t_seg, t_fi, t_fn;
static const struct fstep *t_feat;
static unsigned t_rng;

static unsigned rnd(void)
{
    t_rng = t_rng * 1664525u + 1013904223u;
    return t_rng >> 8;
}

static void terrain_init(unsigned seed)
{
    t_rng = seed; t_hq = 0; t_sl = 0; t_target = 0; t_seg = 0; tgen = -1;
    t_feat = 0; t_fi = 0; t_fn = 0;
}

/* les tables ci-dessus sont ecrites "positif = monte" ; a l'ecran y augmente vers le bas : on inverse */
static int step_target(int code)
{
    int v = code, gr = imin(GRIP, 100), f = gr * gr / 100;     /* pentes tres douces sur la glace */
    if (code == 100) v = 22 * f / 100;
    else if (code == 101) v = 28 * f / 100;
    else v = code * (40 + 60 * f / 100) / 100;
    return -v;
}

static void gen_next(void)
{
    int i = ++tgen, m, k;
    if (i < 40) { H[i & TMASK] = 0; t_hq = 0; return; }
    if (t_feat) {
        if (t_fn <= 0) {
            t_fi++;
            if (t_feat[t_fi].n == 0) { t_feat = 0; t_seg = 3; t_target = 0; }
            else { t_fn = t_feat[t_fi].n; t_target = step_target(t_feat[t_fi].tgt); }
        }
        if (t_feat) t_fn--;
    } else if (--t_seg <= 0) {
        if (i > 70 && (rnd() % 100) < 45) {                 /* tremplin / saut */
            k = (int)(rnd() % 20);                          /* choix du type de saut */
            k = k < 6 ? 1 : (k < 9 ? (i > 120 ? 2 : 1) : (k < 13 ? 0 : (k < 16 ? 3 : 4)));
            t_feat = FEATS[k]; t_fi = 0;
            t_fn = t_feat[0].n - 1;
            t_target = step_target(t_feat[0].tgt);
        } else {
            m = HILL + i / 120;                             /* de plus en plus dur, sans fin */
            if (m > 26) m = 26;
            m = imax(3, m * (30 + 70 * (imin(GRIP, 100) * imin(GRIP, 100) / 100) / 100) / 100);   /* collines plus douces sur la glace */
            t_target = (int)(rnd() % (unsigned)(2 * m + 1)) - m;
            t_target -= (t_hq >> 2) / (iabs(t_hq >> 2) > 120 ? 12 : 40);   /* rappel vers la hauteur de base */
            m = imin(GRIP, 100);                              /* pente max selon l'adherence */
            m = 6 + 14 * (m * m / 100) / 100;
            t_target = clampi(t_target, -m, m);
            t_seg = 6 + (int)(rnd() % 14);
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
/*  Particules                                                         */
/* ------------------------------------------------------------------ */
#define NPART 48
struct part { int x, y, vx, vy, life, max, r, g, b, size; };
static struct part PT[NPART];

static void spawn(int wx, int wy, int vx, int vy, int life, int r, int g, int b, int size)
{
    int i;
    for (i = 0; i < NPART; i++)
        if (PT[i].life <= 0) {
            PT[i].x = wx * 8; PT[i].y = wy * 8; PT[i].vx = vx; PT[i].vy = vy;
            PT[i].life = PT[i].max = life; PT[i].r = r; PT[i].g = g; PT[i].b = b; PT[i].size = size;
            return;
        }
}

static void parts_update(void)
{
    int i;
    for (i = 0; i < NPART; i++)
        if (PT[i].life > 0) {
            PT[i].x += PT[i].vx; PT[i].y += PT[i].vy;
            PT[i].vy += 1;
            PT[i].life--;
        }
}

static void parts_clear(void)
{
    int i;
    for (i = 0; i < NPART; i++) PT[i].life = 0;
}

/* ------------------------------------------------------------------ */
/*  Etat de la partie                                                  */
/* ------------------------------------------------------------------ */
static int X[2], Y[2], PX[2], PY[2], CON[2];
static int WANG[2], WSPIN[2];
static int SPZ[2], SPV[2], PVX[2], PVY[2];       /* ressorts de caisse (1/256 px) et vitesses precedentes */
static int run_bounces;
static int fuel, maxpx, camx, camy, paused;
static int camz = 256, camlead, shake;           /* zoom de camera (8.8), avance de camera, tremblement */
static unsigned seedh;
static int taken[32], ntaken;

static int pdx, pdy, airfr, airang, flipc, whfr, whdone;
static int run_back, run_front, run_wheel, run_maxflip, run_bestair, ms_i;
static int run_pick, run_trick, run_ms;

/* notifications */
#define NNQ 4
static char nq[NNQ][32];
static int nqk[NNQ];
static int nqn, nqt;

static void notify(const char *s, int kind)
{
    if (!sv.popups) return;
    if (nqn < NNQ) { rb->snprintf(nq[nqn], sizeof(nq[0]), "%s", s); nqk[nqn] = kind; nqn++; }
}

static void nq_tick(void)
{
    int i;
    if (!nqn) return;
    if (nqt <= 0) nqt = 80;
    if (--nqt <= 0) {
        for (i = 0; i < nqn - 1; i++) {
            rb->snprintf(nq[i], sizeof(nq[0]), "%s", nq[i + 1]);
            nqk[i] = nqk[i + 1];
        }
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

static int run_coins(void) { return run_pick + run_trick + run_ms; }

static int dist_m(void)
{
    int d = (maxpx - 100) / 20;
    return d < 0 ? 0 : d;
}

/* ------------------------------------------------------------------ */
/*  Physique : 2 roues reliees par une barre rigide (Verlet)           */
/* ------------------------------------------------------------------ */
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
    int k, s, g, rv, vx, vy, vt, vn, nv;
    for (k = 0; k < 2; k++) {
        g = ground_at(X[k], &s);
        rv = (WRv << FP) + ((WRv << FP) * ((s * s) >> FP)) / 512;
        if (Y[k] + rv >= g) {
            vx = X[k] - PX[k]; vy = Y[k] - PY[k];
            vt = (vx * s) >> FP;                 /* vitesse verticale qui suit la pente */
            vn = vy - vt;                        /* > 0 : on s'enfonce dans le sol */
            Y[k] = g - rv;
            if (vn > (ONE * 3 / 4) && BOUNCE > 0) {            /* RESSORT : on rebondit */
                nv = vt - vn * BOUNCE / ONE;
                PY[k] = Y[k] - nv;
                if (vn > 2 * ONE) {
                    run_bounces++;
                    shake = clampi(vn / ONE, 2, 6);          /* l'ecran tremble aux gros impacts */
                    if (sv.gfx) spawn(X[k] >> FP, (Y[k] >> FP) + WRv, -(vx >> 6), -2, 10, 210, 205, 190, 3);
                }
            } else if (vn > 0) PY[k] = Y[k] - vt;               /* pose sans rebond */
            CON[k] = 1;
        } else if (Y[k] + rv + ONE >= g) CON[k] = 1;       /* pose a moins d'un pixel : au sol */
        else CON[k] = 0;
    }
}

/* tilt : +1 nez en haut (backflip), -1 nez en bas (frontflip), 0 rien */
static void physics(int gas, int brake, int tilt)
{
    int k, it, s, mn, f, t, sg, d, vperp, want, ddy, tq = TQ;
    int vx[2], vy[2], ax, ay;
    int cnt = CON[0] + CON[1];
    int rdx = X[1] - X[0], rdy = Y[1] - Y[0];
    int rd = isqrt((rdx >> 4) * (rdx >> 4) + (rdy >> 4) * (rdy >> 4)) << 4;
    int pnx = 0, pny = 0;                        /* normale "vers le haut" de la barre (8.8) */
    if (rd > 0) { pnx = rdy * ONE / rd; pny = -rdx * ONE / rd; }
    for (k = 0; k < 2; k++) {
        vx[k] = X[k] - PX[k]; vy[k] = Y[k] - PY[k];
        vx[k] -= vx[k] >> 7;  vy[k] -= vy[k] >> 8;
    }
    if (cnt == 0 && tilt == 0 && sv.assist) {    /* aide : amortit / redresse en l'air */
        vperp = ((vx[1] - vx[0]) * pnx + (vy[1] - vy[0]) * pny) / ONE;
        d = vperp >> (sv.assist == 2 ? 3 : 4);
        vx[1] -= (d * pnx / ONE) / 2; vy[1] -= (d * pny / ONE) / 2;
        vx[0] += (d * pnx / ONE) / 2; vy[0] += (d * pny / ONE) / 2;
        if (sv.assist == 2) {
            ground_at(X[1], &s);
            want = (BLv * s) >> FP;
            ddy = rdy >> FP;
            tilt = ddy < want - 3 ? -1 : (ddy > want + 3 ? 1 : 0);
            tq = TQ / 3;
        }
    }
    for (k = 0; k < 2; k++) {
        ax = 0; ay = GRAVv;
        if (CON[k]) {
            ground_at(X[k], &s);
            ax += GRAVv * s / (ONE + ((s * s) >> FP));
            ax = ax * 100 / GRIP;                         /* glisse sur la glace */
            if (gas && fuel > 0) {
                f = ONE - (vx[k] * ONE) / VMAX;
                if (f < 0) f = 0;
                ax += (ENG * f / ONE) * GRIP / 100;
            }
            if (brake) {
                if (vx[k] > 64) vx[k] -= (vx[k] >> 3) + 4;
                else if (vx[k] > -VMAX / 3) ax -= ENG / 2;
            }
        }
        if (cnt < 2 && tilt) {                            /* rotation : force perpendiculaire */
            t = cnt == 0 ? tq : tq / 2;
            sg = (k == 1) ? 1 : -1;
            ax += sg * tilt * t * pnx / ONE;
            ay += sg * tilt * t * pny / ONE;
        }
        PX[k] = X[k]; PY[k] = Y[k];
        X[k] += vx[k] + ax;
        Y[k] += vy[k] + ay;
    }
    for (it = 0; it < 3; it++) { constrain(); collide(); }
    mn = (tgen - TN + 8) * TSTEP;
    if (mn < 40) mn = 40;
    mn <<= FP;
    for (k = 0; k < 2; k++)
        if (X[k] < mn) { X[k] = mn; PX[k] = mn; }
    for (k = 0; k < 2; k++) {                             /* rotation des roues */
        d = X[k] - PX[k];
        if (CON[k]) WSPIN[k] = d * 41 / WRv;
        else {
            WSPIN[k] -= WSPIN[k] >> 6;
            if (gas && fuel > 0) WSPIN[k] += 40;
            if (brake) WSPIN[k] -= WSPIN[k] >> 4;
        }
        WSPIN[k] = clampi(WSPIN[k], -12000, 12000);
        WANG[k] = (WANG[k] + WSPIN[k]) & 0xFFFF;
    }
    for (k = 0; k < 2; k++) {                             /* ressort de caisse (la caisse a de l'inertie) */
        int dvx = (X[k] - PX[k]) - PVX[k], dvy = (Y[k] - PY[k]) - PVY[k], an;
        an = (dvx * pnx + dvy * pny) / ONE;                /* acceleration de la roue le long de la normale */
        an = clampi(an, -1800, 1800);
        SPV[k] += -(an * 5) / 2 - ((SPK * SPZ[k]) >> 8) - ((SPD * SPV[k]) >> 6);
        SPZ[k] += SPV[k] / 4;
        if (SPZ[k] > (SPT << FP)) { SPZ[k] = SPT << FP; if (SPV[k] > 0) SPV[k] = 0; }
        if (SPZ[k] < -(SPT << FP) * 2 / 3) { SPZ[k] = -(SPT << FP) * 2 / 3; if (SPV[k] < 0) SPV[k] = 0; }   /* la caisse s'enfonce moins qu'elle ne monte */
        PVX[k] = X[k] - PX[k]; PVY[k] = Y[k] - PY[k];
    }
    if ((X[0] >> FP) > maxpx) maxpx = X[0] >> FP;
}

static void pickups(void)
{
    int mx = ((X[0] + X[1]) / 2) >> FP, my = ((Y[0] + Y[1]) / 2) >> FP;
    int i0 = mx / TSTEP, i, wx, wy, dx, dy, k;
    for (i = i0 - 7; i <= i0 + 7; i++) {
        if (i < 0) continue;
        wx = i * TSTEP;
        wy = (ground_at(wx << FP, 0) >> FP) - 22;
        dx = wx - mx; dy = wy - my;
        if (dx * dx + dy * dy > MAG * MAG) continue;
        if (is_coin(i) && !was_taken(i * 2)) {
            take(i * 2); run_pick += 5;
            if (sv.gfx) for (k = 0; k < 7; k++)
                spawn(wx, wy, (int)(rnd() % 17) - 8, -(int)(rnd() % 10) - 2, 14, 255, 215, 60, 2);
        } else if (is_fuel(i) && !was_taken(i * 2 + 1)) {
            take(i * 2 + 1);
            fuel += 40 * 256;
            if (fuel > fmaxv) fuel = fmaxv;
            notify("FUEL +40", 1);
            if (sv.gfx) for (k = 0; k < 8; k++)
                spawn(wx, wy, (int)(rnd() % 17) - 8, -(int)(rnd() % 10) - 2, 16, 230, 60, 50, 2);
        }
    }
}

static int head_crash(void)
{
    int dx = X[1] - X[0], dy = Y[1] - Y[0];
    int d = isqrt((dx >> 4) * (dx >> 4) + (dy >> 4) * (dy >> 4)) << 4;
    int hx, hy;
    if (d <= 0) return 0;
    hx = (X[0] + X[1]) / 2 + (dy * (HEADV << FP)) / d;
    hy = (Y[0] + Y[1]) / 2 - (dx * (HEADV << FP)) / d;
    return hy + (1 << FP) > ground_at(hx, 0);
}

/* ------------------------------------------------------------------ */
/*  Tricks : comptes EN L'AIR des qu'un tour complet est fait          */
/*  Le tour est mesure PAR RAPPORT A LA PENTE DU SOL : si tu decolles  */
/*  nez en l'air et atterris sur une descente, ~280 degres suffisent.  */
/* ------------------------------------------------------------------ */
static int air_th0;                       /* angle de la voiture au decollage */

/* angle (1/256 rad) d'une pente s en 8.8 : atan approchee, bonne jusqu'a ~60 degres */
static int ang_of(int s)
{
    int a = iabs(s), r;
    r = a * 256 / (256 + (a * a >> 8) * 28 / 100);
    return s < 0 ? -r : r;
}

static int rod_angle(int dx, int dy)
{
    if (dx > 32) return ang_of(dy * 256 / dx);
    return dy > 0 ? 402 : -402;
}

static void tricks_update(void)
{
    int dx = X[1] - X[0], dy = Y[1] - Y[0], cr, dt, inc = 0, n, rw, secs, k, sl, ex;
    int air = (!CON[0] && !CON[1]);
    char b[32];
    const char *pre;
    if (pdx || pdy) {
        cr = (pdx >> 5) * (dy >> 5) - (pdy >> 5) * (dx >> 5);
        dt = (pdx >> 5) * (dx >> 5) + (pdy >> 5) * (dy >> 5);
        if (dt > 0) inc = cr * 256 / dt;        /* angle en 1/256 rad, <0 = nez en haut */
    }
    pdx = dx; pdy = dy;
    if (air) {
        if (airfr == 0) air_th0 = rod_angle(dx, dy);
        airfr++; airang += inc;
        ground_at((X[0] + X[1]) / 2, &sl);
        ex = airang - (ang_of(sl) - air_th0);   /* rotation en plus de celle qu'il faut pour se poser */
        n = (iabs(ex) + 350) / 1608;            /* 1608 = un tour ; compte des ~78 % */
        while (flipc < n) {
            flipc++;
            rw = 25 * flipc;
            run_trick += rw;
            if (ex < 0) run_back++; else run_front++;
            if (flipc > run_maxflip) run_maxflip = flipc;
            pre = flipc == 1 ? "" : flipc == 2 ? "DOUBLE " : flipc == 3 ? "TRIPLE " : "MEGA ";
            rb->snprintf(b, sizeof(b), "%s%s +%d", pre, ex < 0 ? "BACKFLIP" : "FRONTFLIP", rw);
            notify(b, 0);
            if (sv.gfx) for (k = 0; k < 10; k++)
                spawn((X[0] + X[1]) / 2 >> FP, (Y[0] + Y[1]) / 2 >> FP,
                      (int)(rnd() % 33) - 16, -(int)(rnd() % 14) - 2, 22,
                      80 + (int)(rnd() % 175), 80 + (int)(rnd() % 175), 80 + (int)(rnd() % 175), 2);
        }
    } else {
        if (airfr >= 100) {
            secs = airfr / 50; rw = secs * 5;
            run_trick += rw;
            rb->snprintf(b, sizeof(b), "AIR TIME %dS +%d", secs, rw);
            notify(b, 2);
            if (airfr > run_bestair) run_bestair = airfr;
        }
        airfr = 0; airang = 0; flipc = 0;
    }
    if (CON[0] && !CON[1]) {
        if (++whfr >= 75 && !whdone) {
            whdone = 1; run_wheel++; run_trick += 10;
            notify("WHEELIE +10", 2);
        }
    } else { whfr = 0; whdone = 0; }
}

/* ------------------------------------------------------------------ */
/*  Decors : ciel, soleil, etoiles, nuages, montagnes (parallaxe)      */
/* ------------------------------------------------------------------ */
static int bgx, bgy, hz_ovr, HOR;

static int tri(int x, int p)
{
    int t;
    x %= p; if (x < 0) x += p;
    t = x * 512 / p;
    return t > 256 ? 512 - t : t;
}

static void ridge(int par, int base, int amp, int per, const int *c, int det, int flat, const int *cap)
{
    int sx, wx, h, top;
    for (sx = 0; sx < LW; sx += det) {
        wx = ((bgx * par) >> 8) + sx;
        if (flat) h = amp * imin(tri(wx, per) * 2, 256) / 256;
        else      h = (amp * tri(wx, per) >> 8) + (amp * tri(wx * 3 + per / 2, per) >> 10);
        top = base - h;
        if (top >= LH) continue;
        setcv(c);
        rect(sx, top, det, LH - top);
        if (cap && h > amp * 6 / 10) {
            setcv(cap);
            rect(sx, top, det, imin(6, h - amp * 6 / 10 + 2));
        }
    }
}

static void cloud(int x, int y, int w)
{
    setc(214, 228, 244); rrect(x, y + 6, w, 8, 4);
    setc(255, 255, 255);
    rrect(x, y + 4, w, 8, 4);
    rrect(x + w / 6, y, w * 5 / 12, 10, 5);
    rrect(x + w * 4 / 10, y + 1, w * 4 / 10, 9, 4);
}

static void clouds(int n, int par, int y0, int yspan, int sp, int tag)
{
    int i, span = LW + 240, px, py;
    for (i = 0; i < n; i++) {
        px = (int)(hsh((unsigned)(i * 31 + tag)) % (unsigned)span) - ((bgx * par) >> 8) - gt * sp / 16;
        px = ((px % span) + span) % span - 120;
        py = y0 + (int)(hsh((unsigned)(i * 17 + tag)) % (unsigned)(yspan + 1));
        cloud(px, py, 34 + (int)(hsh((unsigned)(i * 7 + tag)) % 26));
    }
}

static void sun(int x, int y, int r)
{
    setc(255, 236, 170); disk(x, y, r + 9);
    setc(255, 226, 130); disk(x, y, r + 4);
    setc(255, 250, 205); disk(x, y, r);
}

static void stars(int n, int par)
{
    int i, sx, sy, tw_;
    for (i = 0; i < n; i++) {
        sx = (int)(hsh((unsigned)(i * 3 + 1)) % (unsigned)LW) - ((bgx * par) >> 8);
        sx = ((sx % LW) + LW) % LW;
        sy = (int)(hsh((unsigned)(i * 7 + 5)) % (unsigned)(HOR + 20));
        tw_ = ((gt + i * 9) >> 4) & 3;
        if (tw_ == 0) setc(120, 120, 150); else setc(235, 235, 255);
        rect(sx, sy, tw_ == 3 ? 2 : 1, tw_ == 3 ? 2 : 1);
    }
}

static void palm(int x, int y, int sc, int tr, int tg, int tb, int lr, int lg, int lb)
{
    int tx = x + 3 * sc / 10, ty = y - 14 * sc / 10, hx = x + sc / 10, hy = y - 26 * sc / 10;
    setc(tr, tg, tb);
    thick_line(x, y, tx, ty, 3); thick_line(tx, ty, hx, hy, 3);
    setc(lr, lg, lb);
    thick_line(hx, hy, hx - 12 * sc / 10, hy + 6 * sc / 10, 3);
    thick_line(hx, hy, hx - 8 * sc / 10, hy - 4 * sc / 10, 3);
    thick_line(hx, hy, hx + 1, hy - 8 * sc / 10, 3);
    thick_line(hx, hy, hx + 10 * sc / 10, hy - 4 * sc / 10, 3);
    thick_line(hx, hy, hx + 14 * sc / 10, hy + 6 * sc / 10, 3);
    setc(lr - 25, lg - 25, lb - 25);
    rect(hx - 1, hy - 1, 4, 4);
}

static void backdrop(const struct map *m)
{
    int kind = m->kind, i, sx, sy, x0, off, bi, x, w, h, layer, base, step, par, wy, wxx, cx, cy;
    HOR = hz_ovr ? hz_ovr : LH * 60 / 100 - (bgy >> 4);
    HOR = clampi(HOR, LH / 5, LH * 85 / 100);
    vgrad(0, 0, LW, LH, m->sk1, m->sk2, sv.gfx ? 16 : 6);

    switch (kind) {
    case K_MEADOW:
        sun(LW * 72 / 100, HOR * 34 / 100, 12);
        if (sv.gfx) clouds(5, 14, HOR / 10, HOR * 30 / 100, 6, 11);
        if (sv.gfx >= 1) ridge(28, HOR + 14, 52, 420, m->far, 6, 0, 0);
        ridge(55, HOR + 34, 40, 270, m->near, sv.gfx == 2 ? 4 : 8, 0, 0);
        break;
    case K_DESERT:
        sun(LW * 28 / 100, HOR * 46 / 100, 18);
        if (sv.gfx >= 1) clouds(3, 10, HOR / 8, HOR * 20 / 100, 4, 5);
        ridge(30, HOR + 10, 46, 480, m->far, 6, 1, 0);
        ridge(58, HOR + 34, 36, 300, m->near, sv.gfx == 2 ? 4 : 8, 0, 0);
        break;
    case K_ARCTIC:
        sun(LW * 20 / 100, HOR * 52 / 100, 9);
        if (sv.gfx >= 1) clouds(4, 12, HOR / 12, HOR * 25 / 100, 5, 3);
        ridge(30, HOR + 20, 80, 380, m->far, 6, 0, m->near);
        ridge(56, HOR + 40, 42, 250, m->near, sv.gfx == 2 ? 4 : 8, 0, 0);
        if (sv.gfx) {
            setc(255, 255, 255);
            for (i = 0; i < 34; i++) {                      /* neige qui tombe */
                sx = ((int)(hsh((unsigned)(i * 5)) % (unsigned)LW) + gt * (i % 3 - 1) / 3 + LW * 4) % LW;
                sy = ((int)(hsh((unsigned)(i * 11)) % (unsigned)LH) + gt * (1 + i % 3)) % LH;
                rect(sx, sy, 2, 2);
            }
        }
        break;
    case K_MOON:
        if (sv.gfx) stars(sv.gfx == 2 ? 70 : 30, 6);
        setc(40, 100, 200); disk(LW * 72 / 100, HOR * 36 / 100, 22);      /* la Terre */
        setc(60, 170, 90);  ellipse(LW * 72 / 100 - 6, HOR * 36 / 100 - 4, 9, 6);
        setc(60, 170, 90);  ellipse(LW * 72 / 100 + 9, HOR * 36 / 100 + 8, 6, 5);
        setc(10, 20, 60);   ellipse(LW * 72 / 100 + 14, HOR * 36 / 100 + 2, 8, 20);
        ridge(30, HOR + 22, 50, 160, m->far, 4, 0, 0);
        ridge(58, HOR + 40, 34, 120, m->near, sv.gfx == 2 ? 4 : 8, 0, 0);
        break;
    case K_VOLCANO:
        x0 = (LW * 60 / 100 - ((bgx * 24) >> 8)) % (LW + 400);
        if (x0 < -200) x0 += LW + 400;
        setc(130, 36, 24);
        tri3(x0 - 110, HOR + 40, x0 + 110, HOR + 40, x0, HOR - 50);            /* volcan */
        setc(255, 120, 30);  tri3(x0 - 14, HOR - 40, x0 + 14, HOR - 40, x0, HOR - 52);
        setc(255, 210, 70);  rect(x0 - 6, HOR - 46, 12, 3);
        if (sv.gfx) {
            for (i = 0; i < 4; i++) {                       /* fumee */
                setc(70 + i * 8, 40 + i * 6, 40 + i * 6);
                disk(x0 + 6 + i * 9 + (gt >> 4) % 6, HOR - 60 - i * 14, 9 + i * 3);
            }
            for (i = 0; i < 30; i++) {                      /* braises */
                sx = ((int)(hsh((unsigned)(i * 5)) % (unsigned)LW) + gt * (i % 3 - 1) / 4 + LW * 4) % LW;
                sy = LH - ((int)(hsh((unsigned)(i * 11)) % (unsigned)LH) + gt * (1 + i % 3)) % LH;
                setc(255, 130 + (i % 4) * 25, 40); rect(sx, sy, 2, 2);
            }
        }
        ridge(36, HOR + 26, 46, 300, m->far, 6, 0, 0);
        ridge(60, HOR + 42, 34, 200, m->near, sv.gfx == 2 ? 4 : 8, 0, 0);
        break;
    case K_JUNGLE:
        if (sv.gfx >= 1) {                                  /* brume lumineuse */
            setc(190, 235, 200); ellipse(LW * 65 / 100, HOR * 40 / 100, 46, 14);
            setc(220, 250, 215); ellipse(LW * 65 / 100, HOR * 40 / 100, 28, 8);
        }
        ridge(24, HOR + 12, 60, 320, m->far, 6, 0, 0);
        if (sv.gfx >= 1)
            for (i = 0; i < 6; i++) {                       /* grands arbres en silhouette */
                sx = (i * 97 + 40 - ((bgx * 40) >> 8)) % (LW + 120);
                if (sx < 0) sx += LW + 120;
                sx -= 60;
                setc(18, 70, 44);
                rect(sx, HOR - 56, 8, 96);
                disk(sx + 4, HOR - 62, 22); disk(sx - 12, HOR - 50, 16); disk(sx + 20, HOR - 48, 16);
                setc(30, 100, 60); disk(sx + 2, HOR - 68, 12);
            }
        ridge(56, HOR + 36, 40, 220, m->near, sv.gfx == 2 ? 4 : 8, 0, 0);
        if (sv.gfx) {
            setc(170, 210, 235);
            for (i = 0; i < 40; i++) {                      /* pluie */
                sx = ((int)(hsh((unsigned)(i * 5)) % (unsigned)LW) + gt) % LW;
                sy = ((int)(hsh((unsigned)(i * 11)) % (unsigned)LH) + gt * 8) % LH;
                rect(sx, sy, 1, 7);
            }
        }
        break;
    case K_CITY:
        if (sv.gfx) stars(26, 4);
        setc(250, 240, 200); disk(LW * 22 / 100, HOR * 30 / 100, 11);            /* lune */
        setc(235, 222, 180); disk(LW * 22 / 100 + 3, HOR * 30 / 100 - 2, 3);
        for (layer = 0; layer < 2; layer++) {                                    /* deux rangees d'immeubles */
            par = layer ? 58 : 28; base = HOR + (layer ? 44 : 22); step = layer ? 18 : 12;
            off = (bgx * par) >> 8;
            for (bi = off / step; bi * step - off < LW; bi++) {
                x = bi * step - off;
                h = (layer ? 36 : 24) + (int)(hsh((unsigned)(bi + layer * 999)) % (unsigned)(layer ? 72 : 50));
                setcv(layer ? m->near : m->far);
                rect(x, base - h, step - 2, h);
                if (layer && sv.gfx == 2) {                                       /* fenetres allumees */
                    for (wy = base - h + 5; wy < base - 8; wy += 9)
                        for (wxx = x + 3; wxx < x + step - 6; wxx += 6) {
                            w = (int)(hsh((unsigned)(bi * 13 + wy * 7 + wxx)) & 7);
                            if (w < 3) { if (w == 0) setc(255, 225, 110); else if (w == 1) setc(120, 225, 255); else setc(255, 130, 200); rect(wxx, wy, 3, 4); }
                        }
                }
                if (sv.gfx && (hsh((unsigned)(bi * 31 + 7 + layer)) % 5) == 0) { /* enseigne neon qui clignote */
                    if (((gt >> 3) + bi) & 1) setc(255, 70, 190); else setc(80, 240, 255);
                    rect(x + 2, base - h - 5, step - 6, 3);
                }
            }
        }
        break;
    case K_CANDY:
        cx = LW * 74 / 100; cy = HOR * 34 / 100;                                  /* soleil = sucette */
        setc(255, 255, 255); disk(cx, cy, 21);
        setc(255, 90, 150);  disk(cx, cy, 17);
        setc(255, 255, 255); disk(cx, cy, 13);
        setc(255, 90, 150);  disk(cx, cy, 9);
        setc(255, 255, 255); disk(cx, cy, 5);
        if (sv.gfx) clouds(4, 12, HOR / 10, HOR * 25 / 100, 5, 17);
        ridge(26, HOR + 14, 58, 300, m->far, 6, 0, 0);
        ridge(55, HOR + 34, 40, 200, m->near, sv.gfx == 2 ? 4 : 8, 0, 0);
        if (sv.gfx) {
            for (i = 0; i < 16; i++) {                                            /* bulles de bonbon qui montent */
                sx = (int)(hsh((unsigned)(i * 7)) % (unsigned)LW) + ((tri(gt * 2 + i * 40, 160) - 80) >> 4);
                sy = LH - ((int)(hsh((unsigned)(i * 13)) % (unsigned)LH) + gt * (1 + i % 3)) % LH;
                w = 3 + i % 3;
                if (i % 3 == 0) setc(255, 200, 230); else if (i % 3 == 1) setc(200, 235, 255); else setc(255, 245, 190);
                disk(sx, sy, w);
                setc(255, 255, 255); rect(sx - w / 2, sy - w / 2, 1, 1);
            }
        }
        break;
    case K_BEACH:
        sun(LW * 70 / 100, HOR * 30 / 100, 13);
        if (sv.gfx) clouds(3, 10, HOR / 10, HOR * 22 / 100, 5, 9);
        setc(30, 130, 215); rect(0, HOR - 46, LW, 34);                            /* l'ocean */
        setc(90, 185, 240); rect(0, HOR - 46, LW, 3);
        if (sv.gfx)
            for (sx = 0; sx < LW; sx += 10) {                                    /* vagues */
                setc(235, 248, 255);
                rect(sx + ((gt >> 2) + (sx >> 3) * 3) % 10, HOR - 40 + ((sx / 10) & 3) * 7, 6, 1);
            }
        ridge(18, HOR - 40, 22, 520, m->far, 8, 0, 0);                            /* ile lointaine */
        if (sv.gfx)
            for (i = 0; i < 3; i++) {                                            /* mouettes */
                sx = (i * 90 + gt / 2) % (LW + 40) - 20;
                sy = HOR * 20 / 100 + i * 13 + ((tri(gt * 3 + i * 50, 128) - 64) >> 4);
                setc(255, 255, 255);
                thick_line(sx, sy, sx + 4, sy + 3, 2); thick_line(sx + 4, sy + 3, sx + 8, sy, 2);
            }
        ridge(55, HOR + 34, 30, 240, m->near, sv.gfx == 2 ? 4 : 8, 0, 0);
        break;
    default:                                                                      /* K_MARS */
        setc(220, 196, 170); disk(LW * 70 / 100, HOR * 28 / 100, 8);              /* deux lunes */
        setc(190, 170, 150); disk(LW * 70 / 100 + 3, HOR * 28 / 100 - 2, 3);
        setc(200, 180, 160); disk(LW * 40 / 100, HOR * 46 / 100, 4);
        x0 = (LW * 40 / 100 - ((bgx * 18) >> 8)) % (LW + 500);
        if (x0 < -260) x0 += LW + 500;
        setcv(m->far);
        tri3(x0 - 190, HOR + 34, x0 + 190, HOR + 34, x0 - 30, HOR - 34);          /* Olympus Mons */
        setc(120, 52, 36); rect(x0 - 38, HOR - 34, 30, 2);
        ridge(36, HOR + 22, 46, 240, m->far, 6, 0, 0);
        ridge(60, HOR + 40, 32, 180, m->near, sv.gfx == 2 ? 4 : 8, 0, 0);
        if (sv.gfx) {
            setc(225, 165, 120);
            for (i = 0; i < 30; i++) {                                           /* poussiere */
                sx = ((int)(hsh((unsigned)(i * 5)) % (unsigned)LW) + gt * (2 + i % 3)) % LW;
                sy = (int)(hsh((unsigned)(i * 11)) % (unsigned)(LH * 8 / 10));
                rect(sx, sy, 4, 1);
            }
        }
        break;
    }
}

/* ------------------------------------------------------------------ */
/*  Terrain + decors poses sur le sol                                  */
/* ------------------------------------------------------------------ */
static int CZX, CZY;                    /* pivot du zoom = position de la voiture a l'ecran */

static void draw_terrain(const struct map *m)
{
    int kind = m->kind, step = sv.gfx == 2 ? 2 : (sv.gfx == 1 ? 3 : 4), z = camz;
    int sx, wx, gy, g, d2, h, blade, t4, t26, ty;
    t4 = imax(2, (4 * z) >> 8); t26 = (26 * z) >> 8;
    for (sx = 0; sx < LW; sx += step) {
        wx = camx + CZX + ((sx - CZX) * 256) / z;               /* colonne d'ecran -> position du monde */
        gy = (ground_at(imax(wx, 0) << FP, 0) >> FP) - camy;    /* a gauche du depart : terrain plat */
        g = CZY + (((gy - CZY) * z) >> 8);                      /* ... et hauteur zoomee */
        if (g >= LH) continue;
        if (g < 0) g = 0;
        setcv(m->dirt);  rect(sx, g + t4, step, LH - g - t4);
        d2 = g + t26;
        if (d2 < LH) { setcv(m->dirt2); rect(sx, d2, step, LH - d2); }
        if (sv.gfx == 2) {
            h = (int)hsh((unsigned)(wx >> 2) + 77u);
            ty = g + ((8 + ((h >> 8) & 15)) * z >> 8);
            if ((h & 15) == 0) {                                /* cailloux / veines / pepites */
                if (kind == K_CANDY) { if ((h >> 4) & 1) setc(250, 250, 250); else setc(120, 66, 34); }
                else setc(m->dirt[0] + 28, m->dirt[1] + 28, m->dirt[2] + 28);
                rect(sx, ty, 3, 2);
            }
            if (kind == K_VOLCANO && (h & 31) == 5) {           /* fissures de lave */
                setc(255, 120 + ((gt >> 2) & 3) * 20, 30);
                rect(sx, g + ((6 + ((h >> 8) & 7)) * z >> 8), 6, 2);
            }
            if (kind == K_CITY && (h & 63) == 9) {              /* conduites / neons enterres */
                if ((gt >> 3) & 1) setc(255, 70, 190); else setc(80, 240, 255);
                rect(sx, g + ((10 + ((h >> 8) & 7)) * z >> 8), 8, 1);
            }
        }
        setcv(m->top);   rect(sx, g, step, t4);
        setc(m->top[0] + 28, m->top[1] + 28, m->top[2] + 28);
        rect(sx, g, step, 1);
        if (kind == K_CITY && ((wx >> 3) & 7) < 3) { setc(240, 200, 40); rect(sx, g + 1, step, 1); }   /* ligne jaune */
        if (kind == K_CANDY) { setc(255, 130, 180); rect(sx, g + t4 - 1, step, 1); }                   /* glacage */
        blade = (kind == K_MEADOW || kind == K_JUNGLE || kind == K_DESERT || kind == K_ARCTIC);
        if (sv.gfx == 2 && blade && (hsh((unsigned)wx) & 7) == 0) {   /* brins d'herbe */
            setc(m->top[0] - 30, m->top[1] - 20, m->top[2] - 30);
            rect(sx, g - ((2 * z) >> 8) - 1, 1, imax(1, (2 * z) >> 8));
        }
    }
}

static void decor(const struct map *m, int i, int x, int y)
{
    int kind = m->kind, h = (int)hsh((unsigned)i * 97u + 13u), v = (h >> 8) & 3, sc, k;
    sc = 100 + ((h >> 12) & 3) * 15;
    switch (kind) {
    case K_MEADOW:
        if (v == 0) {                                         /* arbre */
            setc(110, 70, 36); rect(x - 2, y - 16, 4, 16);
            setc(40, 130, 50); disk(x, y - 24, 9 * sc / 100);
            setc(60, 165, 62); disk(x - 5, y - 20, 6); disk(x + 5, y - 20, 6);
            setc(90, 195, 85); disk(x - 2, y - 27, 4);
        } else if (v == 1) {                                  /* buisson */
            setc(45, 140, 55); disk(x - 5, y - 4, 5); disk(x + 5, y - 4, 5);
            setc(65, 170, 70); disk(x, y - 6, 6);
        } else if (v == 2) {                                  /* fleurs */
            setc(60, 160, 60); rect(x - 4, y - 5, 1, 5); rect(x, y - 7, 1, 7); rect(x + 4, y - 4, 1, 4);
            setc(250, 80, 120); rect(x - 5, y - 7, 3, 3);
            setc(250, 220, 60); rect(x - 1, y - 9, 3, 3);
            setc(240, 240, 255); rect(x + 3, y - 6, 3, 3);
        } else {                                              /* rocher */
            setc(130, 130, 138); rrect(x - 7, y - 8, 14, 9, 4);
            setc(165, 165, 172); rrect(x - 5, y - 8, 7, 4, 2);
        }
        break;
    case K_DESERT:
        if (v == 0 || v == 3) {                               /* cactus */
            setc(50, 130, 70); rrect(x - 2, y - 20, 5, 21, 2);
            rrect(x - 8, y - 14, 4, 8, 2); rect(x - 8, y - 8, 7, 3);
            rrect(x + 4, y - 17, 4, 8, 2); rect(x + 2, y - 11, 6, 3);
            setc(90, 175, 100); rect(x - 1, y - 19, 1, 17);
        } else if (v == 1) {                                  /* rocher */
            setc(170, 105, 60); rrect(x - 8, y - 9, 16, 10, 4);
            setc(200, 135, 80); rrect(x - 6, y - 9, 8, 4, 2);
        } else {                                              /* buisson sec */
            setc(150, 120, 60); thick_line(x, y, x - 6, y - 8, 2); thick_line(x, y, x + 5, y - 9, 2);
            thick_line(x, y, x, y - 11, 2);
        }
        break;
    case K_ARCTIC:
        if (v == 0 || v == 1) {                               /* sapin */
            setc(90, 60, 40); rect(x - 2, y - 6, 4, 6);
            setc(40, 110, 80);
            tri3(x - 11, y - 5, x + 11, y - 5, x, y - 22);
            tri3(x - 9, y - 15, x + 9, y - 15, x, y - 31);
            setc(255, 255, 255);
            tri3(x - 4, y - 25, x + 4, y - 25, x, y - 31);
            tri3(x - 6, y - 14, x + 6, y - 14, x, y - 22);
        } else if (v == 2) {                                  /* bonhomme de neige */
            setc(250, 252, 255); disk(x, y - 6, 6); disk(x, y - 15, 5);
            setc(20, 20, 30); rect(x - 2, y - 17, 1, 1); rect(x + 1, y - 17, 1, 1);
            setc(250, 130, 30); rect(x, y - 15, 4, 1);
        } else {                                              /* cristal de glace */
            setc(170, 225, 250); tri3(x - 4, y, x + 4, y, x, y - 16);
            setc(220, 245, 255); tri3(x - 1, y, x + 3, y, x + 1, y - 11);
        }
        break;
    case K_MOON:
        if (v == 1) {                                         /* cratere */
            setc(70, 70, 82); ellipse(x, y + 1, 11, 3);
            setc(150, 150, 160); rect(x - 11, y - 1, 22, 1);
        } else if (v == 2) {                                  /* drapeau */
            setc(200, 200, 210); rect(x, y - 24, 2, 24);
            setc(220, 50, 50); rect(x + 2, y - 24, 10, 6);
            setc(250, 250, 250); rect(x + 2, y - 21, 10, 2);
        } else {                                              /* rochers */
            setc(120, 120, 132); rrect(x - 6, y - 7, 12, 8, 3);
            setc(95, 95, 108); rrect(x + 2, y - 4, 8, 5, 2);
        }
        break;
    case K_VOLCANO:
        if (v == 0) {                                         /* flaque de lave */
            setc(255, 110 + ((gt >> 2) & 3) * 25, 30); rrect(x - 12, y - 2, 24, 4, 2);
            setc(255, 220, 90); rect(x - 7, y - 2, 6, 1);
        } else if (v == 1) {                                  /* arbre mort */
            setc(60, 45, 40); thick_line(x, y, x, y - 18, 3);
            thick_line(x, y - 10, x - 7, y - 18, 2); thick_line(x, y - 13, x + 6, y - 20, 2);
        } else if (v == 2) {                                  /* pic rocheux */
            setc(30, 24, 26); tri3(x - 7, y, x + 7, y, x - 1, y - 20);
            setc(60, 40, 38); tri3(x, y, x + 7, y, x + 2, y - 12);
        } else {                                              /* rocher chaud */
            setc(55, 40, 38); rrect(x - 7, y - 8, 14, 9, 4);
            setc(255, 100, 30); rect(x - 3, y - 4, 5, 1);
        }
        break;
    case K_JUNGLE:
        if (v == 0) palm(x, y, sc, 100, 66, 34, 30, 140, 50);          /* palmier */
        else if (v == 1) {                                    /* fougere geante */
            setc(30, 120, 50);
            for (k = -2; k <= 2; k++) thick_line(x, y, x + k * 5, y - 14 + iabs(k) * 3, 2);
            setc(70, 170, 70); thick_line(x, y, x, y - 16, 2);
        } else if (v == 2) {                                  /* champignon */
            setc(235, 230, 215); rect(x - 2, y - 9, 4, 9);
            setc(210, 40, 50); rrect(x - 8, y - 17, 16, 9, 4);
            setc(255, 255, 255); rect(x - 5, y - 15, 3, 3); rect(x + 2, y - 14, 3, 3);
        } else {                                              /* rocher moussu */
            setc(110, 112, 118); rrect(x - 8, y - 9, 16, 10, 4);
            setc(50, 150, 60); rrect(x - 8, y - 9, 16, 4, 2);
        }
        break;
    case K_CITY:
        if (v == 0) {                                         /* lampadaire */
            setc(90, 90, 100); rect(x, y - 32, 2, 32); rect(x, y - 32, 8, 2);
            setc(120, 100, 70); disk(x + 8, y - 31, 6);
            setc(255, 240, 160); disk(x + 8, y - 31, 3);
        } else if (v == 1) {                                  /* cone */
            setc(250, 130, 30); tri3(x - 5, y, x + 5, y, x, y - 14);
            setc(255, 255, 255); rect(x - 3, y - 7, 6, 2);
            setc(60, 60, 66); rect(x - 6, y - 1, 12, 2);
        } else if (v == 2) {                                  /* baril */
            setc(150, 60, 40); rrect(x - 6, y - 14, 12, 15, 3);
            setc(100, 40, 28); rect(x - 6, y - 10, 12, 2); rect(x - 6, y - 5, 12, 2);
        } else {                                              /* enseigne neon */
            setc(80, 80, 92); rect(x, y - 26, 2, 26);
            if ((gt >> 3) & 1) setc(255, 70, 190); else setc(80, 240, 255);
            rrect(x - 10, y - 38, 22, 12, 3);
            setc(20, 10, 40); rrect(x - 8, y - 36, 18, 8, 2);
            if ((gt >> 3) & 1) setc(255, 70, 190); else setc(80, 240, 255);
            rect(x - 5, y - 33, 12, 2);
        }
        break;
    case K_CANDY:
        if (v == 0) {                                         /* sucette */
            setc(250, 250, 250); rect(x, y - 20, 2, 20);
            setc(255, 90, 150); disk(x + 1, y - 27, 9);
            setc(255, 255, 255); disk(x + 1, y - 27, 6);
            setc(255, 90, 150); disk(x + 1, y - 27, 3);
        } else if (v == 1) {                                  /* cupcake */
            setc(190, 120, 70); tri3(x - 8, y - 9, x + 8, y - 9, x + 5, y); rect(x - 5, y - 4, 10, 4);
            setc(110, 70, 40); rect(x - 3, y - 7, 1, 7); rect(x + 2, y - 7, 1, 7);
            setc(255, 150, 200); disk(x, y - 12, 7); disk(x, y - 17, 5);
            setc(220, 30, 60); disk(x, y - 22, 2);
        } else if (v == 2) {                                  /* canne a sucre */
            for (k = 0; k < 4; k++) { if (k & 1) setc(255, 255, 255); else setc(230, 40, 60); thick_line(x, y - k * 5, x, y - (k + 1) * 5, 4); }
            setc(230, 40, 60); thick_line(x, y - 20, x + 6, y - 24, 4);
        } else {                                              /* bonbon gelifie */
            setc(70 + (h & 127), 200 - (h & 63), 90 + ((h >> 4) & 127)); ellipse(x, y - 6, 8, 8);
            setc(255, 255, 255); rect(x - 4, y - 11, 3, 2);
        }
        break;
    case K_BEACH:
        if (v == 0) palm(x, y, sc, 150, 110, 60, 40, 170, 70);         /* palmier */
        else if (v == 1) {                                    /* parasol */
            setc(235, 235, 240); rect(x, y - 22, 2, 22);
            setc(230, 50, 60); tri3(x - 14, y - 20, x + 15, y - 20, x + 1, y - 30);
            setc(255, 255, 255); tri3(x - 5, y - 20, x + 7, y - 20, x + 1, y - 30);
        } else if (v == 2) {                                  /* chateau de sable */
            setc(215, 178, 100); rect(x - 9, y - 7, 18, 7); rect(x - 4, y - 14, 8, 7);
            rect(x - 9, y - 12, 4, 5); rect(x + 5, y - 12, 4, 5);
            setc(235, 50, 60); rect(x, y - 20, 1, 6); rect(x + 1, y - 20, 4, 3);
        } else {                                              /* crabe */
            setc(220, 70, 50); ellipse(x, y - 4, 6, 4);
            setc(220, 70, 50); rect(x - 9, y - 9, 3, 3); rect(x + 6, y - 9, 3, 3);
            setc(30, 30, 30); rect(x - 2, y - 9, 1, 2); rect(x + 2, y - 9, 1, 2);
        }
        break;
    default:                                                  /* K_MARS */
        if (v == 0 || v == 3) {                               /* rochers rouges */
            setc(150, 66, 44); rrect(x - 8, y - 9, 16, 10, 4);
            setc(190, 100, 66); rrect(x - 6, y - 9, 8, 4, 2);
        } else if (v == 1) {                                  /* cratere */
            setc(110, 48, 32); ellipse(x, y + 1, 12, 3);
            setc(210, 120, 80); rect(x - 12, y - 1, 24, 1);
        } else {                                              /* antenne */
            setc(210, 210, 216); rect(x, y - 24, 2, 24);
            rect(x - 5, y - 24, 12, 2);
            if ((gt >> 4) & 1) setc(255, 60, 50); else setc(110, 30, 30);
            disk(x + 1, y - 27, 2);
        }
        break;
    }
}

/* ------------------------------------------------------------------ */
/*  Pieces, bidons, panneaux                                           */
/* ------------------------------------------------------------------ */
static void draw_coin(int x, int y, int phase)
{
    int w = iabs(SIN64[phase & 63]) * 5 / 256 + 1, dy, half;
    setc(190, 130, 10);
    for (dy = -6; dy <= 6; dy++) {
        half = isqrt(36 - dy * dy) * w / 6;
        rect(x - half, y + dy, 2 * half + 1, 1);
    }
    setc(255, 214, 50);
    for (dy = -5; dy <= 5; dy++) {
        half = isqrt(25 - dy * dy) * w / 6;
        rect(x - half, y + dy, 2 * half + 1, 1);
    }
    if (w > 2) { setc(255, 245, 160); rect(x - w / 3, y - 3, imax(1, w / 3), 5); }
}

static void draw_can(int x, int y)
{
    setc(150, 20, 20); rrect(x - 6, y - 7, 12, 14, 2);
    setc(225, 45, 40); rrect(x - 5, y - 7, 10, 12, 2);
    setc(240, 240, 240); rect(x - 1, y - 4, 2, 6); rect(x - 3, y - 2, 6, 2);
    setc(60, 60, 66); rect(x - 5, y - 10, 6, 3); rect(x + 1, y - 9, 4, 2);
}

static void milestones(const struct map *m)
{
    int k, k0, k1, wx, sx, gy;
    char b[16];
    (void)m;
    k0 = imax(1, (camx - 140 - LW / 2) / 2000);
    k1 = (camx + LW * 2) / 2000;
    for (k = k0; k <= k1; k++) {
        wx = 100 + k * 2000;
        sx = wx - camx;
        gy = (ground_at(wx << FP, 0) >> FP) - camy;
        setc(235, 235, 240); rect(sx - 1, gy - 26, 3, 26);
        setc(30, 40, 90);    rrect(sx - 20, gy - 40, 40, 16, 3);
        setc(255, 200, 40);  rect(sx - 19, gy - 39, 38, 2);
        rb->snprintf(b, sizeof(b), "%dM", k * 100);
        setc(255, 255, 255); gt_text(sx - tw(b, 1) / 2, gy - 34, 1, b);
    }
    if (sv.best[sv.map] > 100) {                                /* drapeau du record */
        wx = 100 + sv.best[sv.map] * 20;
        sx = wx - camx;
        if (sx > -30 && sx < LW + 30) {
            gy = (ground_at(wx << FP, 0) >> FP) - camy;
            setc(235, 235, 240); rect(sx, gy - 30, 2, 30);
            setc(230, 40, 50);   tri3(sx + 2, gy - 30, sx + 2, gy - 18, sx + 18 + ((gt >> 3) & 1) * 2, gy - 24);
            setc(255, 255, 255); gt_text(sx - 10, gy - 40, 1, "BEST");
        }
    }
}

/* ------------------------------------------------------------------ */
/*  Voitures                                                           */
/* ------------------------------------------------------------------ */
static int CMX, CMY, CUX, CUY, CNX, CNY, CZM;

static void lp(int u, int v, int *x, int *y)
{
    *x = CMX + CZM * (u * CUX + v * CNX) / 256;
    *y = CMY + CZM * (u * CUY + v * CNY) / 256;
}
static void lquad(int u0, int v0, int u1, int v1, int u2, int v2, int u3, int v3)
{
    int px[4], py[4];
    lp(u0, v0, &px[0], &py[0]); lp(u1, v1, &px[1], &py[1]);
    lp(u2, v2, &px[2], &py[2]); lp(u3, v3, &px[3], &py[3]);
    fpoly(px, py, 4);
}
static void ltri(int u0, int v0, int u1, int v1, int u2, int v2)
{
    int px[3], py[3];
    lp(u0, v0, &px[0], &py[0]); lp(u1, v1, &px[1], &py[1]); lp(u2, v2, &px[2], &py[2]);
    fpoly(px, py, 3);
}
static void lrect(int u0, int v0, int u1, int v1) { lquad(u0, v0, u1, v0, u1, v1, u0, v1); }
static void ldisk(int u, int v, int r)
{
    int x, y;
    lp(u, v, &x, &y);
    disk(x, y, r * CZM);
}
static void lline(int u0, int v0, int u1, int v1, int t)
{
    int a, b, c, d;
    lp(u0, v0, &a, &b); lp(u1, v1, &c, &d);
    thick_line(a, b, c, d, imax(1, t * CZM));
}
static void setcs(const int *c, int k) { setc(c[0] * k / 256, c[1] * k / 256, c[2] * k / 256); }

static void draw_wheel(int cx, int cy, int r, int wang)
{
    int i, a, x, y, rim = r * 6 / 10, sp = r * 55 / 100, ai = (wang >> 2) & 63;
    setc(22, 22, 26); disk(cx, cy, r);
    setc(62, 62, 70);
    for (i = 0; i < 8; i++) {                                  /* crampons du pneu */
        a = (ai + i * 8) & 63;
        x = cx + SIN64[(a + 16) & 63] * (r - 1) / 256;
        y = cy + SIN64[a] * (r - 1) / 256;
        rect(x - 1, y - 1, 2, 2);
    }
    setc(176, 178, 186); disk(cx, cy, rim);
    setc(120, 122, 132); disk(cx, cy, imax(1, rim - 2));
    setc(236, 236, 242);
    for (i = 0; i < 4; i++) {                                  /* rayons qui tournent */
        a = (ai + i * 16) & 63;
        thick_line(cx, cy, cx + SIN64[(a + 16) & 63] * sp / 256, cy + SIN64[a] * sp / 256, 2);
    }
    setc(50, 50, 58); disk(cx, cy, 2);
}

static void ldriver(int hv, const int *helm)
{
    setc(36, 56, 190); lrect(-3, hv - 7, 3, hv - 2);
    setc(240, 196, 150); ldisk(0, hv, 3);
    setcv(helm);         ldisk(0, hv + 1, 3);
    setc(30, 36, 60);    lrect(0, hv - 1, 3, hv + 1);
}

/* zr / zf : debattement des ressorts de caisse (pixels, + = la caisse monte par rapport aux roues) */
static void draw_car(int veh, int rx, int ry, int fx, int fy, int zm, int gas, int zr, int zf)
{
    const struct veh *v = &VH[veh];
    int dx = fx - rx, dy = fy - ry, d = isqrt(dx * dx + dy * dy), fl;
    int ux, uy, nx, ny, bx0, by0, bx1, by1, ddx, ddy, dd;
    if (d <= 0) return;
    ux = dx * 256 / d; uy = dy * 256 / d; nx = uy; ny = -ux;          /* normale "vers le haut" */
    bx0 = rx + nx * zr / 256; by0 = ry + ny * zr / 256;                /* points d'accroche de la caisse */
    bx1 = fx + nx * zf / 256; by1 = fy + ny * zf / 256;
    ddx = bx1 - bx0; ddy = by1 - by0; dd = isqrt(ddx * ddx + ddy * ddy);
    if (dd <= 0) { ddx = dx; ddy = dy; dd = d; }
    CUX = ddx * 256 / dd; CUY = ddy * 256 / dd; CNX = CUY; CNY = -CUX;
    CMX = (bx0 + bx1) / 2; CMY = (by0 + by1) / 2; CZM = zm;
    if (gas) {                                                 /* flamme d'echappement */
        fl = 4 + (gt & 3) * 2;
        setc(255, 150, 40); ltri(-v->bl / 2 - 4, 4, -v->bl / 2 - 4 - fl, 5, -v->bl / 2 - 4, 7);
        setc(255, 230, 120); ltri(-v->bl / 2 - 4, 5, -v->bl / 2 - 4 - fl / 2, 5, -v->bl / 2 - 4, 6);
    }
    switch (veh) {
    case 0:                                                    /* JEEP */
        setc(48, 48, 54);  lrect(-18, 2, 18, 5);
        setcv(v->c1);      lquad(-19, 4, -19, 11, 19, 11, 19, 5);
        setcs(v->c1, 190); lrect(-19, 4, 19, 6);
        setcs(v->c1, 300); lrect(6, 10, 19, 11);
        setcs(v->c1, 215); lquad(-13, 11, -10, 20, 6, 20, 10, 11);
        setc(150, 205, 240); lquad(-10, 12, -8, 18, 4, 18, 7, 12);
        setcs(v->c1, 215); lrect(-2, 12, -1, 18);
        ldriver(v->headv, v->c2);
        setc(255, 240, 150); lrect(18, 7, 21, 10);
        setc(176, 178, 188); lrect(18, 3, 22, 5);
        setc(230, 30, 30);   lrect(-21, 6, -19, 10);
        break;
    case 1:                                                    /* MOTO */
        setc(80, 80, 88);  lrect(-4, 2, 5, 7);
        setc(150, 152, 160); lline(-13, 0, -2, 5, 2); lline(6, 8, 13, 0, 2);
        setc(190, 190, 198); lline(-3, 3, -12, 3, 2);
        setcv(v->c1);        lquad(-2, 8, 8, 8, 6, 13, 0, 13);
        lrect(-12, 8, -3, 10);
        lquad(7, 9, 12, 10, 10, 14, 6, 13);
        setc(30, 30, 36);    lrect(-10, 8, -2, 10);
        setc(255, 240, 150); lrect(11, 9, 13, 11);
        setc(36, 56, 190);   lline(-3, 8, 3, 5, 2); lline(-3, 10, 1, 17, 4); lline(1, 15, 6, 12, 2);
        setc(240, 196, 150); ldisk(1, 19, 3);
        setcv(v->c2);        ldisk(1, 20, 3);
        setc(30, 36, 60);    lrect(2, 18, 4, 20);
        break;
    case 2:                                                    /* TRUCK */
        setc(52, 52, 58);   lrect(-23, 3, 23, 9);
        setcs(v->c1, 200);  lrect(-23, 9, -4, 16);
        setcs(v->c1, 300);  lrect(-23, 16, -4, 17);
        setcv(v->c1);       lquad(-3, 9, -3, 25, 10, 25, 17, 17);
        lquad(10, 9, 17, 17, 23, 15, 23, 9);
        setcv(v->c2);       lrect(-23, 11, 23, 12);
        setc(150, 205, 240); lquad(-1, 17, -1, 23, 8, 23, 13, 17);
        ldriver(v->headv, v->c2);
        setc(160, 160, 170); lrect(-5, 16, -3, 29);
        setc(190, 190, 200); lrect(22, 4, 26, 9);
        setc(255, 240, 150); lrect(22, 11, 24, 14);
        setc(230, 30, 30);   lrect(-24, 6, -23, 10);
        break;
    case 3:                                                    /* BUGGY */
        setcv(v->c1);       lrect(-17, 3, 17, 8);
        lquad(8, 8, 17, 6, 18, 3, 8, 3);
        setc(88, 88, 96);   lrect(-18, 6, -9, 14);
        setc(190, 190, 198); lline(-18, 10, -22, 12, 2);
        setc(40, 40, 44);   lrect(-6, 8, 0, 13);
        ldriver(v->headv, v->c2);
        setcv(v->c2);
        lline(-8, 8, -6, 21, 2); lline(-6, 21, 5, 21, 2); lline(5, 21, 10, 9, 2); lline(-1, 21, -1, 14, 1);
        setc(255, 240, 150); lrect(17, 5, 19, 8);
        break;
    case 4:                                                    /* MONSTER */
        setc(170, 172, 182); lline(-20, 0, -16, 11, 3); lline(20, 0, 16, 11, 3);
        setcv(v->c1);        lrect(-25, 10, 25, 18);
        setcs(v->c1, 170);   lrect(-25, 10, 25, 13);
        setcs(v->c1, 215);   lquad(-10, 18, -7, 29, 9, 29, 14, 18);
        setc(150, 205, 240); lquad(-7, 19, -5, 27, 7, 27, 10, 19);
        ldriver(v->headv, v->c2);
        setcv(v->c2);        lrect(-25, 14, 25, 15); lrect(14, 18, 22, 21);
        setc(255, 240, 150); lrect(24, 13, 27, 17);
        setc(230, 30, 30);   lrect(-27, 13, -25, 16);
        break;
    case 5:                                                    /* HOTROD : flammes, gros moteur apparent */
        setc(40, 40, 46);    lrect(-20, 2, 20, 5);
        setcv(v->c1);        lquad(-21, 4, -21, 11, 21, 11, 23, 5);
        setcs(v->c1, 170);   lrect(-21, 4, 22, 6);
        setcv(v->c2);        ltri(-10, 6, 22, 8, -10, 10);                 /* flammes peintes */
        setc(255, 245, 160); ltri(-4, 7, 14, 8, -4, 9);
        setcs(v->c1, 220);   lquad(-8, 11, -5, 17, 3, 17, 6, 11);
        setc(150, 205, 240); lquad(-6, 12, -4, 16, 2, 16, 4, 12);
        ldriver(v->headv, v->c2);
        setc(80, 82, 90);    lrect(7, 11, 16, 15);                         /* bloc moteur */
        setc(205, 208, 216); lrect(8, 15, 15, 16); lrect(9, 11, 10, 17); lrect(13, 11, 14, 17);
        setc(205, 208, 216); lline(-14, 6, -22, 10, 2); lline(-12, 6, -20, 11, 2);   /* echappements */
        setc(255, 240, 150); lrect(22, 6, 24, 9);
        setc(230, 30, 30);   lrect(-23, 6, -21, 9);
        break;
    case 6:                                                    /* RALLY : livree bleue/blanche, aileron */
        setc(40, 40, 46);    lrect(-18, 2, 18, 5);
        setcv(v->c1);        lquad(-19, 4, -19, 10, 18, 10, 19, 5);
        setcv(v->c2);        lrect(-19, 7, 19, 8);
        setcv(v->c1);        lquad(-11, 10, -8, 18, 5, 18, 9, 10);
        setc(150, 205, 240); lquad(-9, 11, -7, 16, 3, 16, 6, 11);
        setcv(v->c2);        lrect(-3, 18, 1, 19);                         /* prise d'air de toit */
        ldriver(v->headv, v->c2);
        setc(30, 30, 36);    lrect(-22, 12, -13, 13); lrect(-20, 10, -19, 12); lrect(-15, 10, -14, 12);
        setcv(v->c2);        ldisk(2, 7, 2);
        setc(255, 240, 150); lrect(18, 6, 20, 9); lrect(18, 4, 20, 5);
        setc(230, 30, 30);   lrect(-20, 6, -19, 9);
        break;
    case 7:                                                    /* TANK : chenilles, tourelle, canon */
        setc(34, 34, 38);    lrect(-26, 0, 26, 5);
        setc(88, 90, 98);    ldisk(-8, 3, 3); ldisk(0, 3, 3); ldisk(8, 3, 3);
        setcv(v->c1);        lquad(-24, 5, -24, 12, 24, 12, 27, 6);
        setcs(v->c1, 170);   lrect(-24, 5, 26, 7);
        setcv(v->c2);        lrect(-24, 9, 24, 10);
        setcv(v->c1);        lquad(-8, 12, -6, 19, 8, 19, 11, 12);
        setcv(v->c2);        lrect(-3, 19, 4, 21);
        ldriver(v->headv, v->c2);
        setcv(v->c2);        lline(9, 16, 30, 18, 4);                      /* canon */
        setc(30, 36, 28);    lrect(28, 16, 31, 20);
        setc(250, 250, 250); ltri(-18, 8, -14, 8, -16, 11);                /* etoile */
        break;
    case 8:                                                    /* ROVER lunaire : dome, panneau solaire, antenne */
        setc(90, 92, 100);   lline(-17, 2, 17, 2, 2);
        setcv(v->c1);        lrect(-15, 3, 15, 10);
        setcv(v->c2);        lrect(-15, 6, 15, 8);
        setc(40, 62, 160);   lquad(-17, 13, -17, 15, 17, 15, 15, 13);     /* panneau solaire */
        setc(90, 120, 220);  lrect(-12, 13, -11, 15); lrect(-4, 13, -3, 15); lrect(4, 13, 5, 15); lrect(12, 13, 13, 15);
        setc(150, 152, 160); lrect(-17, 10, -16, 13); lrect(15, 10, 16, 13);
        setc(190, 215, 240); ldisk(-3, 13, 6);                              /* dome */
        setc(236, 236, 244); lrect(-9, 10, 3, 11);
        ldriver(v->headv, v->c2);
        setc(210, 212, 220); lrect(11, 10, 12, 24); ldisk(11, 25, 3);       /* mat + parabole */
        if ((gt >> 4) & 1) setc(255, 70, 60); else setc(120, 40, 36);
        ldisk(11, 29, 1);
        setc(255, 240, 150); lrect(15, 5, 17, 8);
        break;
    default:                                                   /* SUPERCAR : coupe basse, neons */
        setcv(v->c2);        lrect(-19, 1, 19, 2);                          /* lumiere sous la caisse */
        setcv(v->c1);        lquad(-20, 3, -20, 8, 16, 9, 22, 4);
        setcs(v->c1, 170);   lrect(-20, 3, 20, 5);
        setcv(v->c2);        lrect(-19, 6, 19, 7);                          /* bande neon */
        setc(150, 205, 240); lquad(-6, 8, 1, 14, 9, 13, 13, 8);
        ldriver(v->headv, v->c2);
        setcs(v->c1, 220);   lrect(-4, 13, 8, 14);
        setcv(v->c2);        lrect(-22, 12, -14, 13); lrect(-20, 8, -19, 12);   /* aileron */
        setc(250, 250, 250); lrect(19, 6, 23, 8);
        setc(230, 30, 60);   lrect(-22, 5, -20, 7);
        setc(40, 40, 46);    lrect(18, 2, 24, 3);                            /* lame avant */
        break;
    }
    draw_wheel(rx, ry, v->wr * zm, WANG[0]);
    draw_wheel(fx, fy, v->wr * zm, WANG[1]);
}

/* ------------------------------------------------------------------ */
/*  Icones et HUD                                                      */
/* ------------------------------------------------------------------ */
static void coin_icon(int x, int y)
{
    setc(190, 130, 10); disk(x, y, 7);
    setc(255, 214, 50); disk(x, y, 6);
    setc(255, 240, 150); rect(x - 2, y - 4, 2, 8);
    setc(210, 150, 20); rect(x + 1, y - 3, 2, 6);
}

static void fuel_icon(int x, int y)
{
    setc(230, 230, 235); rrect(x, y + 2, 11, 12, 2);
    setc(60, 60, 70); rect(x + 7, y, 4, 3); rect(x + 9, y - 1, 3, 2);
    setc(225, 45, 40); rect(x + 2, y + 6, 6, 5);
}

static void draw_hud(int gas_on, int sp_pct)
{
    int w = imin(LW * 36 / 100, 120), fx0 = 6, fy0 = 5, k, filled, segs = 10;
    char b[24];
    int low = fuel < fmaxv / 5;

    /* jauge de carburant */
    setc(15, 20, 45); rrect(fx0, fy0, w + 26, 20, 6);
    setc(60, 70, 120); rrect(fx0 + 1, fy0 + 1, w + 24, 18, 5);
    setc(15, 20, 45); rrect(fx0 + 2, fy0 + 2, w + 22, 16, 5);
    if (low && ((gt >> 3) & 1)) { setc(255, 70, 60); } else setc(235, 235, 240);
    fuel_icon(fx0 + 5, fy0 + 3);
    filled = (int)((long)fuel * segs / fmaxv);
    if (fuel > 0 && filled == 0) filled = 1;
    for (k = 0; k < segs; k++) {
        if (k < filled) {
            if (low) setc(235, 70, 60); else setc(mixv(90, 60, k, segs), mixv(220, 200, k, segs), 80);
        } else setc(40, 48, 80);
        rect(fx0 + 22 + k * (w - 4) / segs, fy0 + 5, (w - 4) / segs - 2, 10);
    }

    /* pieces */
    rb->snprintf(b, sizeof(b), "%d", run_coins());
    k = tw(b, 2) + 34;
    setc(15, 20, 45); rrect(LW - k - 6, fy0, k, 20, 6);
    setc(60, 70, 120); rrect(LW - k - 5, fy0 + 1, k - 2, 18, 5);
    setc(15, 20, 45); rrect(LW - k - 4, fy0 + 2, k - 4, 16, 5);
    coin_icon(LW - k + 8, fy0 + 10);
    gts_r(LW - 12, fy0 + 3, 2, b, 255, 225, 90);

    /* distance */
    rb->snprintf(b, sizeof(b), "%d", dist_m());
    gts(8, 30, 3, b, 255, 255, 255);
    gts(8 + tw(b, 3) + 4, 38, 2, "M", 255, 210, 80);
    if (sv.best[sv.map] > 0) {
        rb->snprintf(b, sizeof(b), "BEST %d", sv.best[sv.map]);
        gts(8, 54, 1, b, 190, 205, 240);
    }

    /* barre de vitesse */
    setc(15, 20, 45); rrect(6, LH - 16, 70, 10, 4);
    for (k = 0; k < 8; k++) {
        if (k * 100 / 8 < sp_pct) {
            if (k > 5) setc(250, 90, 60); else if (k > 3) setc(250, 200, 60); else setc(90, 220, 110);
        } else setc(40, 48, 80);
        rect(9 + k * 8, LH - 14, 6, 6);
    }
    (void)gas_on;
}

static void draw_banner(void)
{
    int len, sc, w, y, e, tt;
    if (nqn <= 0) return;
    len = slen(nq[0]);
    sc = (len * 12 <= LW - 16) ? 2 : 1;
    w = tw(nq[0], sc) + 20;
    tt = 80 - nqt; if (nqt <= 0) tt = 0;                       /* progression de l'animation */
    e = tt < 10 ? (10 - tt) * 5 : (nqt < 10 && nqt > 0 ? (10 - nqt) * 5 : 0);
    y = LH * 22 / 100 - e;
    setc(255, 190, 40);
    if (nqk[0] == 1) setc(90, 220, 110);
    if (nqk[0] == 2) setc(90, 190, 250);
    if (nqk[0] == 3) setc(250, 90, 80);
    rrect(LW / 2 - w / 2 - 2, y - 2, w + 4, 7 * sc + 14, 8);
    setc(18, 24, 52); rrect(LW / 2 - w / 2, y, w, 7 * sc + 10, 7);
    if (nqk[0] == 1) gts_c(LW / 2, y + 5, sc, nq[0], 130, 240, 150);
    else if (nqk[0] == 2) gts_c(LW / 2, y + 5, sc, nq[0], 140, 215, 255);
    else if (nqk[0] == 3) gts_c(LW / 2, y + 5, sc, nq[0], 255, 140, 130);
    else gts_c(LW / 2, y + 5, sc, nq[0], 255, 215, 70);
}

/* ------------------------------------------------------------------ */
/*  Image complete du jeu                                              */
/* ------------------------------------------------------------------ */
static void draw_frame(int gas_on, int speed_pct)
{
    const struct map *m = &MP[sv.map];
    int i, i0, i1, wx, wy, sx, k, x0, y0;
    long a;

    int wl, wr, sy2;
    CZX = (X[0] >> FP) - camx; CZY = ((Y[0] + Y[1]) / 2 >> FP) - camy;
    wl = camx + CZX + ((0 - CZX) * 256) / camz;                /* plage de monde visible, avec le zoom */
    wr = camx + CZX + ((LW - CZX) * 256) / camz;

    ZS = 256;
    bgx = camx; bgy = camy; hz_ovr = 0;
    backdrop(m);
    draw_terrain(m);
    ZS = camz; ZX = CZX; ZY = CZY;                              /* tout ce qui suit est dans le monde : zoome */
    milestones(m);

    i0 = wl / TSTEP - 3; if (i0 < 0) i0 = 0;
    i1 = wr / TSTEP + 3;
    for (i = i0; i <= i1; i++) {
        wx = i * TSTEP;
        if (i > 14 && sv.gfx >= 1 && (hsh((unsigned)i * 31u + 5u) % 9) == 0 && !is_coin(i) && !is_fuel(i)) {
            wy = (ground_at(wx << FP, 0) >> FP) - camy;
            decor(m, i, wx - camx, wy + 1);
        }
    }
    for (i = i0; i <= i1; i++) {
        wx = i * TSTEP;
        if (is_coin(i) && !was_taken(i * 2)) {
            wy = (ground_at(wx << FP, 0) >> FP) - 22 - 3 * (2 - iabs((i % 3) - 1) * 2 + 0);
            draw_coin(wx - camx, wy - camy + ((gt >> 3) & 1) * (i & 1 ? 1 : -1), (gt >> 1) + i * 5);
        } else if (is_fuel(i) && !was_taken(i * 2 + 1)) {
            wy = (ground_at(wx << FP, 0) >> FP) - 24;
            draw_can(wx - camx, wy - camy + ((gt >> 4) & 1) * 2);
        }
    }

    for (k = 0; k < NPART; k++)                                   /* particules */
        if (PT[k].life > 0) {
            a = PT[k].life * 256L / PT[k].max;
            setc((int)(PT[k].r * a / 256), (int)(PT[k].g * a / 256), (int)(PT[k].b * a / 256));
            sx = PT[k].size * (int)(a + 80) / 330 + 1;
            x0 = (PT[k].x >> 3) - camx; y0 = (PT[k].y >> 3) - camy;
            rect(x0, y0, sx, sx);
        }

    draw_car(sv.veh, (X[0] >> FP) - camx, (Y[0] >> FP) - camy,
             (X[1] >> FP) - camx, (Y[1] >> FP) - camy, 1, gas_on && fuel > 0, SPZ[0] >> 8, SPZ[1] >> 8);
    ZS = 256;                                                  /* interface : jamais zoomee */
    if (sv.gfx >= 1 && speed_pct > 55) {                       /* traits de vitesse */
        for (k = 0; k < (speed_pct - 50) / 8; k++) {
            sy2 = (k & 1) ? LH * 12 / 100 + (k * 37) % (LH * 14 / 100) : LH * 76 / 100 + (k * 41) % (LH * 14 / 100);
            x0 = LW - (gt * (14 + (k % 3) * 5) + k * 61) % (LW + 80);
            setc(255, 255, 255); rect(x0, sy2, 16 + (k % 3) * 8, 1);
        }
    }
    draw_hud(gas_on, speed_pct);
    draw_banner();
}

/* ================================================================== */
/*  INTERFACE : toute dessinee par le jeu (tourne avec l'orientation)  */
/* ================================================================== */
#define U_UP   1
#define U_DN   2
#define U_OK   3
#define U_BACK 4

static int ugas_prev, upz_prev;
static int ugx;                          /* defilement du decor des menus */
static char ui_ttl[24], ui_hint[44], ui_toast[36];
static int ui_coins, ui_toast_t;

static void uact_reset(void)
{
    int h = rb->button_status();
    ugas_prev = ISDOWN(h, sv.btn[A_GAS]);
    upz_prev  = ISDOWN(h, sv.btn[A_PAUSE]);
}

/* entree : touches standard Rockbox + bouton Gas = OK, bouton Pause = Retour */
static int uact(int tmo)
{
    int a, r = 0, held = rb->button_status();
    int g = ISDOWN(held, sv.btn[A_GAS]), p = ISDOWN(held, sv.btn[A_PAUSE]);
    if (g && !ugas_prev) { ugas_prev = 1; r = U_OK; }
    if (!g) ugas_prev = 0;
    if (!r && p && !upz_prev) { upz_prev = 1; r = U_BACK; }
    if (!p) upz_prev = 0;
    a = rb->get_action(CONTEXT_STD, r ? 0 : tmo);
    if (r) return r;
    switch (a) {
    case ACTION_STD_PREV: case ACTION_STD_PREVREPEAT: return U_UP;
    case ACTION_STD_NEXT: case ACTION_STD_NEXTREPEAT: return U_DN;
    case ACTION_STD_OK: return U_OK;
    case ACTION_STD_CANCEL: case ACTION_STD_MENU: return U_BACK;
    default: break;
    }
    return 0;
}

static void toast(const char *s)
{
    rb->snprintf(ui_toast, sizeof(ui_toast), "%s", s);
    ui_toast_t = 70;
}

/* ---------- decor des menus : meme moteur que le jeu ---------- */
static int ui_gh(int wx, int gy)
{
    return gy + ((tri(wx, 300) * 14) >> 8) + ((tri(wx * 2 + 50, 170) * 6) >> 8) - 10;
}

static void ui_ground(const struct map *m, int gy)
{
    int sx, g, i, i0, i1, x, wx;
    for (sx = 0; sx < LW; sx += 2) {
        g = ui_gh(ugx + sx, gy);
        setcv(m->dirt);  rect(sx, g + 4, 2, LH - g - 4);
        setcv(m->dirt2); rect(sx, g + 26, 2, LH - g - 26);
        setcv(m->top);   rect(sx, g, 2, 4);
        setc(m->top[0] + 28, m->top[1] + 28, m->top[2] + 28); rect(sx, g, 2, 1);
    }
    if (sv.gfx >= 1) {
        i0 = ugx / 8 - 3; i1 = (ugx + LW) / 8 + 3;
        for (i = i0; i <= i1; i++) {
            if (i < 0) continue;
            if ((hsh((unsigned)i * 31u + 5u) % 7) != 0) continue;
            wx = i * 8; x = wx - ugx;
            decor(m, i, x, ui_gh(wx, gy) + 1);
        }
    }
}

static void ui_scene(const struct map *m, int gy)
{
    bgx = ugx; bgy = 0; hz_ovr = gy - 36;
    backdrop(m);
    ui_ground(m, gy);
}

static void ui_car(int veh, int cx, int gy, int zm, int spd)
{
    const struct veh *v = &VH[veh];
    int xr = cx - v->bl * zm / 2, xf = cx + v->bl * zm / 2, yr, yf, k;
    yr = ui_gh(ugx + xr, gy) - v->wr * zm + 1;
    yf = ui_gh(ugx + xf, gy) - v->wr * zm + 1;
    for (k = 0; k < 2; k++) WANG[k] = (WANG[k] + spd * 10430 / (v->wr * zm)) & 0xFFFF;
    draw_car(veh, xr, yr, xf, yf, zm, spd > 0,
             SIN64[(gt * 3) & 63] * 2 * zm / 256, SIN64[(gt * 3 + 9) & 63] * 2 * zm / 256);
}

/* ---------- elements d'interface ---------- */
static void ui_header(const char *title, int coins)
{
    static const int c1[3] = { 14, 20, 50 }, c2[3] = { 34, 46, 92 };
    char b[16];
    int w;
    vgrad(0, 0, LW, 30, c1, c2, 6);
    setc(255, 190, 40); rect(0, 30, LW, 2);
    gts(8, 8, 2, title, 255, 215, 70);
    if (coins >= 0) {
        rb->snprintf(b, sizeof(b), "%d", coins);
        w = tw(b, 2) + 30;
        setc(8, 12, 34); rrect(LW - w - 6, 5, w, 20, 6);
        coin_icon(LW - w + 6, 15);
        gts_r(LW - 12, 8, 2, b, 255, 225, 90);
    }
}

static void ui_footer(const char *hint)
{
    setc(10, 14, 36); rect(0, LH - 18, LW, 18);
    setc(255, 190, 40); rect(0, LH - 18, LW, 1);
    gts_c(LW / 2, LH - 13, 1, hint, 175, 190, 235);
    if (ui_toast_t > 0) {
        int w = tw(ui_toast, 2) + 20;
        setc(255, 190, 40); rrect(LW / 2 - w / 2 - 2, LH - 52, w + 4, 28, 8);
        setc(18, 24, 52);   rrect(LW / 2 - w / 2, LH - 50, w, 24, 7);
        gts_c(LW / 2, LH - 45, 2, ui_toast, 255, 255, 255);
        ui_toast_t--;
    }
}

static void card_box(int x, int y, int w, int h, int sel)
{
    if (sel) {
        if ((gt >> 3) & 1) setc(255, 245, 190); else setc(255, 205, 70);
        rrect(x - 1, y - 1, w + 2, h + 2, 8);
        setc(250, 182, 45); rrect(x + 1, y + 1, w - 2, h - 2, 7);
        setc(255, 212, 100); rrect(x + 3, y + 2, w - 6, h / 2 - 1, 5);
        setc(40, 24, 0); tri3(x + 6, y + h / 2 - 5, x + 6, y + h / 2 + 5, x + 12, y + h / 2);
    } else {
        setc(62, 82, 156); rrect(x, y, w, h, 7);
        setc(22, 30, 68);  rrect(x + 1, y + 1, w - 2, h - 2, 6);
        setc(44, 58, 112); rect(x + 5, y + 1, w - 10, 1);
    }
}

/* texte plus lisible : couleur selon etat de la carte */
static void rc_set(int c, int sel)
{
    if (sel) {
        switch (c) {
        case 1: setc(96, 52, 0); break;     case 2: setc(10, 96, 30); break;
        case 3: setc(150, 20, 20); break;   case 4: setc(90, 80, 70); break;
        default: setc(40, 24, 0);
        }
    } else {
        switch (c) {
        case 1: setc(255, 215, 70); break;  case 2: setc(120, 235, 140); break;
        case 3: setc(250, 110, 100); break; case 4: setc(130, 142, 180); break;
        default: setc(235, 240, 255);
        }
    }
}

struct mi { char t[28]; char r[20]; int rc; };
static struct mi MI[16];

typedef void (*cardcb)(int i, int x, int y, int w, int h, int sel);
typedef void (*scenecb)(void);

static void default_card(int i, int x, int y, int w, int h, int sel)
{
    int ty = y + (h - 14) / 2;
    rc_set(0, sel);
    gt_text(x + 18, ty, 2, MI[i].t);
    if (MI[i].r[0]) {
        rc_set(MI[i].rc, sel);
        gt_text(x + w - 10 - tw(MI[i].r, 2), ty, 2, MI[i].r);
    }
}

/* liste defilante animee ; renvoie l'index choisi ou -1 (retour) */
static int menu_list(int n, int sel, cardcb cb, int ch, int top, scenecb scene)
{
    int pitch = ch + 6, ybot = LH - 22, area, sc, target, a, i, y, maxsc;
    set_logical();
    uact_reset();
    ui_hint[0] = 0;
    area = ybot - top;
    maxsc = imax(0, n * pitch - area);
    sc = clampi(sel * pitch - (area - pitch) / 2, 0, maxsc);
    for (;;) {
        gt++; ugx += 2;
        target = clampi(sel * pitch - (area - pitch) / 2, 0, maxsc);
        sc += (target - sc + (target > sc ? 2 : (target < sc ? -2 : 0))) / 3;
        scene();
        ui_hint[0] = 0;
        CLY0 = top; CLY1 = ybot;
        for (i = 0; i < n; i++) {
            y = top + i * pitch - sc;
            if (y + ch < top - 2 || y > ybot) continue;
            card_box(8, y, LW - 16, ch, i == sel);
            cb(i, 8, y, LW - 16, ch, i == sel);
        }
        CLY0 = 0; CLY1 = LH;
        ui_header(ui_ttl, ui_coins);
        ui_footer(ui_hint[0] ? ui_hint : "UP DOWN MOVE   OK SELECT   BACK RETURN");
        rb->lcd_update();
        a = uact(HZ / 25);
        if (a == U_UP) sel = (sel + n - 1) % n;
        else if (a == U_DN) sel = (sel + 1) % n;
        else if (a == U_OK) return sel;
        else if (a == U_BACK) return -1;
    }
}

static void scene_plain(void) { ui_scene(&MP[sv.map], LH * 88 / 100); }

static void ui_button(int x, int y, int w, int h, const char *s, int sel, int style)
{
    int ty = y + (h - 14) / 2;
    if (sel) {
        setc(255, 245, 190); rrect(x - 2, y - 2, w + 4, h + 4, 8);
        setc(250, 182, 45);  rrect(x, y, w, h, 7);
        setc(255, 212, 100); rrect(x + 3, y + 2, w - 6, h / 2 - 1, 4);
        setc(40, 24, 0);     gt_text(x + w / 2 - tw(s, 2) / 2, ty, 2, s);
    } else {
        if (style == 1) setc(60, 150, 80); else if (style == 2) setc(160, 60, 60); else setc(62, 82, 156);
        rrect(x, y, w, h, 7);
        if (style == 1) setc(20, 60, 34); else if (style == 2) setc(66, 24, 28); else setc(22, 30, 68);
        rrect(x + 1, y + 1, w - 2, h - 2, 6);
        setc(235, 240, 255); gt_text(x + w / 2 - tw(s, 2) / 2, ty, 2, s);
    }
}

static void panel(int x, int y, int w, int h)
{
    setc(255, 190, 40); rrect(x - 2, y - 2, w + 4, h + 4, 11);
    setc(18, 24, 56);   rrect(x, y, w, h, 10);
    setc(34, 46, 96);   rect(x + 8, y + 1, w - 16, 1);
}

static void dim(void)
{
    int y;
    setc(0, 0, 0);
    for (y = 0; y < LH; y += 2) rect(0, y, LW, 1);
}

/* ------------------------------------------------------------------ */
/*  Ecran titre                                                        */
/* ------------------------------------------------------------------ */
static int screen_title(void)
{
    const struct map *m = &MP[sv.map];
    int a, t = 0, gy, by, cx;
    set_logical();
    uact_reset();
    for (;;) {
        gt++; t++; ugx += 3;
        gy = LH * 70 / 100;
        ui_scene(m, gy);
        cx = LW * 46 / 100;
        ui_car(sv.veh, cx, gy, 2, 3);
        by = 14 + ((tri(t * 5, 256) * 4) >> 8);
        setc(200, 60, 20);  gt_text(LW / 2 - tw("HILL", 5) / 2 + 4, by + 4, 5, "HILL");
        gt_text(LW / 2 - tw("CLIMB", 5) / 2 + 4, by + 44, 5, "CLIMB");
        setc(30, 20, 60);   gt_text(LW / 2 - tw("HILL", 5) / 2 + 2, by + 2, 5, "HILL");
        gt_text(LW / 2 - tw("CLIMB", 5) / 2 + 2, by + 42, 5, "CLIMB");
        setc(255, 255, 255); gt_text(LW / 2 - tw("HILL", 5) / 2, by, 5, "HILL");
        setc(255, 214, 60);  gt_text(LW / 2 - tw("CLIMB", 5) / 2, by + 40, 5, "CLIMB");
        setc(220, 50, 60);   rrect(LW / 2 - 66, by + 84, 132, 20, 6);
        setc(255, 255, 255); rect(LW / 2 - 62, by + 86, 124, 1);
        gts_c(LW / 2, by + 88, 2, "OZ EDITION", 255, 255, 255);
        if ((t >> 4) & 1) gts_c(LW / 2, LH - 52, 2, "PRESS OK", 255, 255, 255);
        setc(10, 14, 36); rect(0, LH - 18, LW, 18);
        setc(255, 190, 40); rect(0, LH - 18, LW, 1);
        gts_c(LW / 2, LH - 13, 1, "CREATED BY OTNIEL ZEITOUN - OZ STUDIO", 255, 215, 70);
        if (t < 150) {                                           /* etat de la sauvegarde */
            if (save_state == SV_LOADED) gts_c(LW / 2, LH - 30, 1, "SAVE LOADED", 130, 240, 150);
            else if (save_state == SV_BADFILE) gts_c(LW / 2, LH - 30, 1, "SAVE UNREADABLE - NEW GAME", 255, 130, 120);
            else gts_c(LW / 2, LH - 30, 1, "NEW GAME", 190, 205, 245);
        }
        rb->lcd_update();
        a = uact(HZ / 25);
        if (a == U_OK) return 1;
        if (a == U_BACK) return 0;
    }
}

/* ------------------------------------------------------------------ */
/*  Aide, credits, fin                                                 */
/* ------------------------------------------------------------------ */
struct hpage { const char *title; const char *l[8]; };
static const struct hpage HELPP[4] = {
    { "CONTROLS", { "GAS = GO FORWARD", "BRAKE = REVERSE", "", "IN THE AIR:", "GAS = TILT BACK", "BRAKE = TILT FWD", "PAUSE = MENU", 0 } },
    { "TRICKS",   { "FULL TURN IN AIR", "= FLIP BONUS", "", "DOUBLE AND TRIPLE", "FLIPS PAY MORE", "LONG AIR TIME AND", "WHEELIES PAY TOO", 0 } },
    { "GOAL",     { "GRAB COINS AND", "FUEL CANS", "", "BUY CARS, MAPS", "AND UPGRADES", "3 STARS ON EVERY", "MAP: 500 1000 1500", 0 } },
    { "TIPS",     { "LAND ON YOUR", "WHEELS", "", "KEEP SPEED UP", "ON BIG HILLS", "ASSIST HELPS", "YOU IN THE AIR", 0 } }
};

static void screen_help(void)
{
    int pg = 0, a, i, y;
    set_logical(); uact_reset();
    for (;;) {
        gt++; ugx += 1;
        ui_scene(&MP[sv.map], LH * 88 / 100);
        panel(10, 40, LW - 20, LH - 68);
        gts_c(LW / 2, 50, 2, HELPP[pg].title, 255, 215, 70);
        setc(255, 190, 40); rect(22, 70, LW - 44, 1);
        for (i = 0, y = 80; i < 8 && HELPP[pg].l[i]; i++, y += 20)
            gts(22, y, 2, HELPP[pg].l[i], 235, 240, 255);
        for (i = 0; i < 4; i++) {
            if (i == pg) setc(255, 200, 60); else setc(70, 84, 140);
            rect(LW / 2 - 28 + i * 16, LH - 38, 10, 6);
        }
        ui_header("HELP", -1);
        ui_footer("UP DOWN PAGE   BACK RETURN");
        rb->lcd_update();
        a = uact(HZ / 25);
        if (a == U_UP) pg = (pg + 3) % 4;
        else if (a == U_DN || a == U_OK) pg = (pg + 1) % 4;
        else if (a == U_BACK) return;
    }
}

static void screen_credits(void)
{
    static const char *L[] = {
        "HILL CLIMB", "OZ EDITION", "", "CREATED BY", "OTNIEL ZEITOUN", "", "OZ STUDIO", "",
        "ENGINE", "ROCKBOX", "", "MADE FOR", "FIIO M3K", "", "THANK YOU", "FOR PLAYING", 0
    };
    int n = 0, a, i, y, t = 0, sc;
    while (L[n]) n++;
    set_logical(); uact_reset();
    for (;;) {
        gt++; t++; ugx += 1;
        ui_scene(&MP[map_of_kind(K_MOON)], LH * 92 / 100);
        sc = (t * 3 / 2) % (n * 26 + LH);
        for (i = 0; i < n; i++) {
            y = LH + 10 - sc + i * 26;
            if (y < 34 || y > LH - 40) continue;
            if (i == 0 || i == 6) gts_c(LW / 2, y, 3, L[i], 255, 214, 60);
            else if (i == 4) gts_c(LW / 2, y, 2, L[i], 255, 214, 60);
            else if (i == 1) gts_c(LW / 2, y, 2, L[i], 255, 255, 255);
            else gts_c(LW / 2, y, 2, L[i], 190, 205, 245);
        }
        ui_header("CREDITS", -1);
        ui_footer("BACK RETURN");
        rb->lcd_update();
        a = uact(HZ / 25);
        if (a == U_BACK || a == U_OK) return;
    }
}

static void screen_ending(void)
{
    static const char *L[] = {
        "CONGRATULATIONS!", "", "3 STARS ON EVERY", "MAP! YOU ARE NOW", "A HILL CLIMB", "LEGEND", "",
        "THE HILLS NEVER", "END. KEEP", "CLIMBING!", 0
    };
    int a, i, y, t = 0, sx, sy;
    set_logical(); uact_reset();
    for (;;) {
        gt++; t++; ugx += 2;
        ui_scene(&MP[sv.map], LH * 90 / 100);
        panel(8, 40, LW - 16, LH - 72);
        for (i = 0, y = 52; L[i]; i++, y += 20) {
            if (i == 0 || i == 4 || i == 5) gts_c(LW / 2, y, 2, L[i], 255, 214, 60);
            else gts_c(LW / 2, y, 2, L[i], 235, 240, 255);
        }
        for (i = 0; i < 16; i++) {                           /* confettis */
            sx = (int)(hsh((unsigned)i * 13u) % (unsigned)LW);
            sy = ((int)(hsh((unsigned)i * 29u) % (unsigned)LH) + t * (2 + i % 3)) % LH;
            setc(120 + (i * 53) % 135, 120 + (i * 97) % 135, 120 + (i * 31) % 135);
            rect(sx, sy, 3, 3);
        }
        gts_c(LW / 2, LH - 40, 2, (t >> 4) & 1 ? "PRESS OK" : "", 255, 255, 255);
        ui_header("LEGEND", -1);
        rb->lcd_update();
        a = uact(HZ / 25);
        if (t > 20 && (a == U_OK || a == U_BACK)) return;
    }
}

/* ------------------------------------------------------------------ */
/*  Apprentissage d'un bouton                                          */
/* ------------------------------------------------------------------ */
static int learn_screen(const char *name)
{
    int ev, code = 0, t = 0, k;
    set_logical();
    k = 0;
    while (rb->button_status() && k++ < 100) rb->sleep(HZ / 20);
    for (;;) {
        gt++; t++; ugx += 1;
        ui_scene(&MP[sv.map], LH * 88 / 100);
        panel(14, LH / 2 - 62, LW - 28, 124);
        gts_c(LW / 2, LH / 2 - 50, 2, "PRESS A BUTTON", 235, 240, 255);
        gts_c(LW / 2, LH / 2 - 22, 3, name, 255, 214, 60);
        setc(255, 190, 40);
        rect(LW / 2 - 40 + (t * 3) % 80, LH / 2 + 16, 12, 3);
        gts_c(LW / 2, LH / 2 + 30, 1, "VOLUME OR ANY KEY", 160, 175, 220);
        ui_header("CONTROLS", -1);
        rb->lcd_update();
        ev = rb->button_get(false);
        if (ev != BUTTON_NONE && (ev & 0x80000000)) rb->default_event_handler(ev);       /* evenement systeme */
        else if (ev != BUTTON_NONE && !(ev & BUTTON_REL)) {
            code = ev & ~(BUTTON_REPEAT | BUTTON_REL);
            if (code) break;
        }
        rb->sleep(HZ / 25);
    }
    gt++;
    ui_scene(&MP[sv.map], LH * 88 / 100);
    panel(14, LH / 2 - 30, LW - 28, 60);
    gts_c(LW / 2, LH / 2 - 8, 3, "SAVED!", 120, 240, 140);
    rb->lcd_update();
    k = 0;
    while (rb->button_status() && k++ < 100) rb->sleep(HZ / 20);
    rb->sleep(HZ / 4);
    return code;
}

static int controls_ok(void) { return sv.btn[A_GAS] && sv.btn[A_BRAKE] && sv.btn[A_PAUSE]; }

static void controls_wizard(void)
{
    int i;
    for (i = 0; i < 5; i++) {
        if (i == A_LBACK || i == A_LFWD) continue;
        if (!sv.btn[i]) sv.btn[i] = learn_screen(CNAME[i]);
    }
    save_cfg();
}

static void cb_text(int i, int x, int y, int w, int h, int sel) { default_card(i, x, y, w, h, sel); }

static void screen_controls(void)
{
    int sel = 0, r, i;
    for (;;) {
        for (i = 0; i < NACT; i++) {
            rb->snprintf(MI[i].t, sizeof(MI[i].t), "%s", CNAME[i]);
            btn_name(sv.btn[i], MI[i].r, sizeof(MI[i].r));
            MI[i].rc = sv.btn[i] ? 2 : 4;
        }
        rb->snprintf(MI[NACT].t, sizeof(MI[NACT].t), "CLEAR ALL"); MI[NACT].r[0] = 0; MI[NACT].rc = 0;
        rb->snprintf(ui_ttl, sizeof(ui_ttl), "CONTROLS"); ui_coins = -1;
        r = menu_list(NACT + 1, sel, cb_text, 28, 38, scene_plain);
        if (r < 0) return;
        sel = r;
        if (r == NACT) { for (i = 0; i < NACT; i++) sv.btn[i] = 0; }
        else sv.btn[r] = learn_screen(CNAME[r]);
        save_cfg();
    }
}

/* ------------------------------------------------------------------ */
/*  Trophees, statistiques                                             */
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
    case 16: return popcnt(sv.own_veh) >= 6;
    case 17: { int n = 0; for (j = 0; j < NM; j++) if (sv.best[j] >= 500) n++; return n >= 5; }
    case 18: return sv.best_bounce >= 5;
    case 19: return sv.best_flips >= 4;
    }
    return 0;
}

static int goal_maps(void)
{
    int i, n = 0;
    for (i = 0; i < NM; i++) if (sv.stars[i] >= 3) n++;
    return n;
}

static int completion(void)
{
    int j, k, got, total = (NV - 1) + (NM - 1) + NV * NUP * MAXUP + NA + NM * 3;
    got = (popcnt(sv.own_veh) - 1) + (popcnt(sv.own_map) - 1) + popcnt(sv.ach);
    for (j = 0; j < NV; j++) for (k = 0; k < NUP; k++) got += sv.up[j][k];
    for (j = 0; j < NM; j++) got += sv.stars[j];
    return got * 100 / total;
}

static char tro_new[3][20];
static int ntro_new;

static void check_achievements(void)
{
    int i;
    for (i = 0; i < NA; i++)
        if (!(sv.ach & (1 << i)) && ach_test(i)) {
            sv.ach |= 1 << i;
            sv.coins += AC[i].reward;
            if (ntro_new < 3) rb->snprintf(tro_new[ntro_new++], sizeof(tro_new[0]), "%s", AC[i].name);
            toast("NEW TROPHY!");
        }
}

static void cb_tro(int i, int x, int y, int w, int h, int sel)
{
    char b[24];
    int got = (sv.ach & (1 << i)) != 0, cy = y + h / 2;
    if (got) {
        setc(70, 200, 100); disk(x + 26, cy, 8);
        setc(255, 255, 255); thick_line(x + 21, cy, x + 25, cy + 4, 2); thick_line(x + 25, cy + 4, x + 32, cy - 4, 2);
    } else {
        if (sel) setc(120, 100, 60); else setc(70, 80, 120);
        disk(x + 26, cy, 8);
        if (sel) setc(250, 235, 190); else setc(30, 40, 80);
        rect(x + 22, cy - 1, 8, 6); rect(x + 23, cy - 6, 6, 5);
    }
    rc_set(got ? 2 : 0, sel);
    gt_text(x + 42, y + 5, 2, AC[i].name);
    rb->snprintf(b, sizeof(b), "+%d COINS", AC[i].reward);
    rc_set(1, sel);
    gt_text(x + 42, y + h - 12, 1, b);
    if (sel) rb->snprintf(ui_hint, sizeof(ui_hint), "%s", AC[i].desc);
}

static void screen_trophies(void)
{
    int sel = 0;
    rb->snprintf(ui_ttl, sizeof(ui_ttl), "TROPHIES"); ui_coins = -1;
    (void)sel;
    menu_list(NA, 0, cb_tro, 34, 38, scene_plain);
}

static void screen_stats(void)
{
    int n = 0;
    rb->snprintf(MI[n].t, 28, "COMPLETE");   rb->snprintf(MI[n].r, 20, "%d%%", completion()); MI[n].rc = 1; n++;
    rb->snprintf(MI[n].t, 28, "STARS");      { int sj, ss = 0; for (sj = 0; sj < NM; sj++) ss += sv.stars[sj]; rb->snprintf(MI[n].r, 20, "%d/%d", ss, NM * 3); } MI[n].rc = 1; n++;
    rb->snprintf(MI[n].t, 28, "RUNS");       rb->snprintf(MI[n].r, 20, "%d", sv.runs); MI[n].rc = 0; n++;
    rb->snprintf(MI[n].t, 28, "DISTANCE");   rb->snprintf(MI[n].r, 20, "%d M", sv.tot_dist); MI[n].rc = 0; n++;
    rb->snprintf(MI[n].t, 28, "COINS");      rb->snprintf(MI[n].r, 20, "%d", sv.tot_coins); MI[n].rc = 1; n++;
    rb->snprintf(MI[n].t, 28, "BACKFLIPS");  rb->snprintf(MI[n].r, 20, "%d", sv.tot_back); MI[n].rc = 0; n++;
    rb->snprintf(MI[n].t, 28, "FRONTFLIPS"); rb->snprintf(MI[n].r, 20, "%d", sv.tot_front); MI[n].rc = 0; n++;
    rb->snprintf(MI[n].t, 28, "WHEELIES");   rb->snprintf(MI[n].r, 20, "%d", sv.tot_wheel); MI[n].rc = 0; n++;
    rb->snprintf(MI[n].t, 28, "BEST AIR");   rb->snprintf(MI[n].r, 20, "%d.%d S", sv.best_air / 50, (sv.best_air % 50) / 5); MI[n].rc = 0; n++;
    rb->snprintf(MI[n].t, 28, "BEST FLIPS"); rb->snprintf(MI[n].r, 20, "%d", sv.best_flips); MI[n].rc = 0; n++;
    rb->snprintf(ui_ttl, sizeof(ui_ttl), "STATS"); ui_coins = -1;
    menu_list(n, 0, cb_text, 28, 38, scene_plain);
}

/* ------------------------------------------------------------------ */
/*  Ameliorations                                                      */
/* ------------------------------------------------------------------ */
static int up_cost(int veh, int lvl) { return VH[veh].base * (lvl + 1) * (lvl + 1); }

static void scene_upg(void)
{
    int gy = LH > LW ? 96 : LH * 88 / 100;
    ui_scene(&MP[sv.map], gy);
    if (LH > LW) ui_car(sv.veh, LW / 2, gy, 1, 1);
}

static void cb_upg(int i, int x, int y, int w, int h, int sel)
{
    int lvl = sv.up[sv.veh][i], k, cost = up_cost(sv.veh, lvl);
    char b[16];
    rc_set(0, sel);
    gt_text(x + 18, y + 5, 2, UNAME[i]);
    for (k = 0; k < MAXUP; k++) {
        if (k < lvl) { if (sel) setc(90, 50, 0); else setc(255, 205, 60); }
        else         { if (sel) setc(200, 140, 40); else setc(46, 58, 110); }
        rrect(x + 18 + k * 13, y + h - 13, 11, 8, 2);
    }
    if (lvl >= MAXUP) { rc_set(2, sel); gt_text(x + w - 10 - tw("MAX", 2), y + 5, 2, "MAX"); }
    else {
        rb->snprintf(b, sizeof(b), "%d", cost);
        rc_set(sv.coins >= cost ? 1 : 3, sel);
        gt_text(x + w - 10 - tw(b, 2), y + 5, 2, b);
    }
}

static void screen_upgrades(void)
{
    int sel = 0, r, c, top = LH > LW ? 112 : 38;
    for (;;) {
        rb->snprintf(ui_ttl, sizeof(ui_ttl), "%s", VH[sv.veh].name); ui_coins = sv.coins;
        r = menu_list(NUP, sel, cb_upg, 34, top, scene_upg);
        if (r < 0) return;
        sel = r;
        if (sv.up[sv.veh][r] >= MAXUP) { toast("ALREADY MAX"); continue; }
        c = up_cost(sv.veh, sv.up[sv.veh][r]);
        if (sv.coins >= c) { sv.coins -= c; sv.up[sv.veh][r]++; check_achievements(); save_cfg(); toast("UPGRADED!"); }
        else toast("NOT ENOUGH COINS");
    }
}

/* ------------------------------------------------------------------ */
/*  Garage                                                             */
/* ------------------------------------------------------------------ */
static void stat_bar(int x, int y, int w, const char *name, int pct)
{
    static const int ca[3] = { 120, 240, 130 }, cb[3] = { 60, 170, 90 };
    int bw = w - 80;
    gts(x, y, 2, name, 190, 205, 245);
    setc(8, 12, 34); rrect(x + 78, y + 1, bw, 12, 5);
    pct = clampi(pct, 4, 100);
    vgrad(x + 80, y + 3, (bw - 4) * pct / 100, 8, ca, cb, 4);
}

static void screen_garage(void)
{
    int pv = sv.veh, a, t = 0, land, cx, cy, cw, ch, sx, sy, sw, bx, by, bw, owned, k, fy, bob;
    int cost = 0;
    char b[32];
    const struct veh *v;
    const struct map *m = &MP[sv.map];
    set_logical(); uact_reset();
    for (;;) {
        gt++; t++; ugx += 1;
        v = &VH[pv];
        land = LW > LH;
        ui_scene(m, LH * 90 / 100);
        cx = 8; cy = 38; cw = land ? 150 : LW - 16; ch = land ? 124 : 100;
        setc(255, 190, 40); rrect(cx - 2, cy - 2, cw + 4, ch + 4, 10);
        vgrad(cx, cy, cw, ch - 22, m->sk1, m->sk2, 8);
        setcv(m->top);  rect(cx, cy + ch - 22, cw, 4);
        setcv(m->dirt); rect(cx, cy + ch - 18, cw, 18);
        CLY0 = cy; CLY1 = cy + ch;
        fy = cy + ch - 22;
        for (k = 0; k < 2; k++) WANG[k] = (WANG[k] + 900) & 0xFFFF;
        bob = SIN64[(t * 4) & 63] * 3 / 256;                    /* la caisse oscille sur ses ressorts */
        draw_car(pv, cx + cw / 2 - v->bl, fy - v->wr * 2 + 1,
                 cx + cw / 2 + v->bl, fy - v->wr * 2 + 1, 2, 1, bob, -bob);
        CLY0 = 0; CLY1 = LH;
        gts(cx + 8, cy + 6, 2, v->name, 255, 255, 255);
        rb->snprintf(b, sizeof(b), "%d/%d", pv + 1, NV);
        gts_r(cx + cw - 8, cy + 6, 1, b, 190, 205, 245);
        owned = (sv.own_veh & (1 << pv)) != 0;
        if (pv == sv.veh) gts(cx + 8, cy + 24, 1, "READY", 120, 240, 140);
        else if (!owned)  gts(cx + 8, cy + 24, 1, "LOCKED", 250, 110, 100);
        /* statistiques */
        sx = land ? 166 : 8; sy = land ? 38 : cy + ch + 8; sw = land ? LW - 174 : LW - 16;
        panel(sx, sy, sw, 5 * 20 + 10);
        stat_bar(sx + 8, sy + 6,   sw - 16, "SPEED",  (v->vmax * 256 + 64 * sv.up[pv][0]) * 100 / (9 * 256));
        stat_bar(sx + 8, sy + 26,  sw - 16, "POWER",  (v->eng + 6 * sv.up[pv][0] - 20) * 100 / 44);
        stat_bar(sx + 8, sy + 46,  sw - 16, "FUEL",   (v->fuel + 25 * sv.up[pv][2]) * 100 / 260);
        stat_bar(sx + 8, sy + 66,  sw - 16, "AIR",    (v->air * 4 + 4 * sv.up[pv][3]) * 100 / 44);
        stat_bar(sx + 8, sy + 86,  sw - 16, "SPRING", v->spr);
        /* bouton d'action */
        bx = land ? 166 : 8; bw = land ? LW - 174 : LW - 16;
        by = sy + 5 * 20 + 18;
        cost = v->price;
        if (owned) { rb->snprintf(b, sizeof(b), pv == sv.veh ? "SELECTED" : "OK: SELECT"); ui_button(bx, by, bw, 26, b, 1, pv == sv.veh ? 1 : 0); }
        else if (sv.coins >= cost) { rb->snprintf(b, sizeof(b), "OK: BUY %d", cost); ui_button(bx, by, bw, 26, b, 1, 0); }
        else { rb->snprintf(b, sizeof(b), "NEED %d", cost); ui_button(bx, by, bw, 26, b, 0, 2); }
        ui_header("GARAGE", sv.coins);
        ui_footer("UP DOWN BROWSE   OK   BACK");
        rb->lcd_update();
        a = uact(HZ / 25);
        if (a == U_UP) pv = (pv + NV - 1) % NV;
        else if (a == U_DN) pv = (pv + 1) % NV;
        else if (a == U_BACK) { check_achievements(); save_cfg(); return; }
        else if (a == U_OK) {
            if (owned) { sv.veh = pv; }
            else if (sv.coins >= cost) { sv.coins -= cost; sv.own_veh |= 1 << pv; sv.veh = pv; toast("PURCHASED!"); }
            else toast("NOT ENOUGH COINS");
            save_cfg();
        }
    }
}

/* ------------------------------------------------------------------ */
/*  Maps                                                               */
/* ------------------------------------------------------------------ */
static void screen_maps(void)
{
    int pm = sv.map, a, land, gy, py, ph, k, owned, cost, t = 0, bw;
    char b[32];
    const struct map *m;
    const char *tag[NM] = { "EASY START", "SANDY SHORE", "HOT SAND", "MUDDY RAIN", "SLIPPERY ICE", "NEON NIGHT", "RED DUST", "LOW GRAVITY", "STICKY SWEETS", "HARD HILLS" };
    set_logical(); uact_reset();
    for (;;) {
        gt++; t++; ugx += 2;
        m = &MP[pm];
        land = LW > LH;
        ph = land ? 112 : 124;
        py = LH - 24 - ph;
        gy = py - 10;
        ui_scene(m, gy);
        ui_car(sv.veh, LW / 2, gy, 1, 2);
        owned = (sv.own_map & (1 << pm)) != 0;
        panel(8, py, LW - 16, ph);
        gts(18, py + 8, 3, m->name, 255, 214, 60);
        gts(18, py + 36, 1, tag[pm], 190, 205, 245);
        if (owned) {
            rb->snprintf(b, sizeof(b), "BEST %d M", sv.best[pm]);
            gts(18, py + 48, 2, b, 235, 240, 255);
            for (k = 0; k < 3; k++) {
                if (k < sv.stars[pm]) setc(255, 205, 50); else setc(50, 62, 110);
                star5(LW - 38 - (2 - k) * 28, py + 24, 11);
            }
            for (k = 0; k < 3; k++) {
                rb->snprintf(b, sizeof(b), "%d", STAR_D[k]);
                gts(LW - 50 - (2 - k) * 28 - tw(b, 1) / 2 + 12, py + 40, 1, b, 160, 175, 220);
            }
        } else {
            gts(18, py + 48, 2, "LOCKED", 250, 110, 100);
        }
        cost = m->price; bw = LW - 36;
        if (owned) { ui_button(18, py + ph - 36, bw, 26, pm == sv.map ? "SELECTED" : "OK: SELECT", 1, pm == sv.map ? 1 : 0); }
        else if (sv.coins >= cost) { rb->snprintf(b, sizeof(b), "OK: UNLOCK %d", cost); ui_button(18, py + ph - 36, bw, 26, b, 1, 0); }
        else { rb->snprintf(b, sizeof(b), "NEED %d", cost); ui_button(18, py + ph - 36, bw, 26, b, 0, 2); }
        ui_header("MAPS", sv.coins);
        ui_footer("UP DOWN BROWSE   OK   BACK");
        rb->lcd_update();
        a = uact(HZ / 25);
        if (a == U_UP) pm = (pm + NM - 1) % NM;
        else if (a == U_DN) pm = (pm + 1) % NM;
        else if (a == U_BACK) { check_achievements(); save_cfg(); return; }
        else if (a == U_OK) {
            if (owned) sv.map = pm;
            else if (sv.coins >= cost) { sv.coins -= cost; sv.own_map |= 1 << pm; sv.map = pm; toast("UNLOCKED!"); }
            else toast("NOT ENOUGH COINS");
            save_cfg();
        }
    }
}

/* ------------------------------------------------------------------ */
/*  Reglages                                                           */
/* ------------------------------------------------------------------ */
static int confirm_erase(void)
{
    int sel = 0, a;
    uact_reset();
    for (;;) {
        gt++; ugx += 1;
        ui_scene(&MP[sv.map], LH * 88 / 100);
        panel(14, LH / 2 - 70, LW - 28, 140);
        gts_c(LW / 2, LH / 2 - 58, 2, "ERASE ALL DATA?", 255, 140, 130);
        ui_button(28, LH / 2 - 24, LW - 56, 26, "NO", sel == 0, 0);
        ui_button(28, LH / 2 + 12, LW - 56, 26, "YES, ERASE", sel == 1, 2);
        ui_header("SETTINGS", -1);
        rb->lcd_update();
        a = uact(HZ / 25);
        if (a == U_UP || a == U_DN) sel = 1 - sel;
        else if (a == U_OK) return sel;
        else if (a == U_BACK) return 0;
    }
}

static void save_text(char *out, int n)
{
    if (save_ok) rb->snprintf(out, n, "%s", save_where == 2 ? "OK ROOT" : "OK");
    else         rb->snprintf(out, n, "ERR %d", save_err);
}

static void screen_settings(void)
{
    int sel = 0, r;
    char b[20];
    for (;;) {
        rb->snprintf(MI[0].t, 28, "VIEW");      rb->snprintf(MI[0].r, 20, "%s", ONAME[sv.orient]); MI[0].rc = 1;
        rb->snprintf(MI[1].t, 28, "GRAPHICS");  rb->snprintf(MI[1].r, 20, "%s", GNAME[sv.gfx]);     MI[1].rc = 1;
        rb->snprintf(MI[2].t, 28, "AUTO GFX");  rb->snprintf(MI[2].r, 20, "%s", sv.autogfx ? "ON" : "OFF"); MI[2].rc = 1;
        rb->snprintf(MI[3].t, 28, "ASSIST");    rb->snprintf(MI[3].r, 20, "%s", ANAME[sv.assist]);  MI[3].rc = 1;
        rb->snprintf(MI[4].t, 28, "POPUPS");    rb->snprintf(MI[4].r, 20, "%s", sv.popups ? "ON" : "OFF"); MI[4].rc = 1;
        rb->snprintf(MI[5].t, 28, "SHOW FPS");  rb->snprintf(MI[5].r, 20, "%s", sv.showfps ? "ON" : "OFF"); MI[5].rc = 1;
        rb->snprintf(MI[6].t, 28, "CONTROLS");  rb->snprintf(MI[6].r, 20, ">"); MI[6].rc = 0;
        save_text(b, sizeof(b));
        rb->snprintf(MI[7].t, 28, "SAVE NOW");  rb->snprintf(MI[7].r, 20, "%s", b); MI[7].rc = save_ok ? 2 : 3;
        rb->snprintf(MI[8].t, 28, "ERASE SAVE"); rb->snprintf(MI[8].r, 20, ">"); MI[8].rc = 3;
        rb->snprintf(ui_ttl, sizeof(ui_ttl), "SETTINGS"); ui_coins = -1;
        r = menu_list(9, sel, cb_text, 28, 38, scene_plain);
        if (r < 0) return;
        sel = r;
        if (r == 0) { sv.orient = (sv.orient + 1) % 3; set_logical(); }
        else if (r == 1) sv.gfx = (sv.gfx + 1) % 3;
        else if (r == 2) sv.autogfx = !sv.autogfx;
        else if (r == 3) sv.assist = (sv.assist + 1) % 3;
        else if (r == 4) sv.popups = !sv.popups;
        else if (r == 5) sv.showfps = !sv.showfps;
        else if (r == 6) screen_controls();
        else if (r == 7) { save_cfg(); toast(save_ok ? "SAVED!" : "SAVE FAILED!"); }
        else if (r == 8) { if (confirm_erase()) { int o = sv.orient; defaults(); sv.orient = o; } }
        save_cfg();
    }
}

/* ------------------------------------------------------------------ */
/*  Fin de course : bilan, sauvegarde                                  */
/* ------------------------------------------------------------------ */
#define R_RETRY  1
#define R_GARAGE 2
#define R_MENU   3

static int res_dist, res_pick, res_trick, res_ms, res_bonus, res_star, res_total, res_newbest, res_reason;

static void check_ending(void);

static void commit_run(void)
{
    int k, dist = dist_m();
    res_dist = dist;
    res_pick = run_pick; res_trick = run_trick; res_ms = run_ms;
    res_bonus = dist / 10;
    res_newbest = dist > sv.best[sv.map];
    res_star = 0;
    for (k = 0; k < 3; k++)
        if (dist >= STAR_D[k] && sv.stars[sv.map] <= k) {
            sv.stars[sv.map] = k + 1;
            res_star += STAR_R[k] * (1 + sv.map);
        }
    res_total = res_pick + res_trick + res_ms + res_bonus + res_star;
    sv.coins += res_total;
    sv.tot_coins += res_total;
    sv.tot_dist += dist;
    sv.tot_back += run_back; sv.tot_front += run_front; sv.tot_wheel += run_wheel;
    sv.runs++;
    if (res_newbest) sv.best[sv.map] = dist;
    if (run_bestair > sv.best_air) sv.best_air = run_bestair;
    if (run_maxflip > sv.best_flips) sv.best_flips = run_maxflip;
    if (run_bounces > sv.best_bounce) sv.best_bounce = run_bounces;
    check_achievements();
    save_cfg();
}

static void draw_results(int t, int sel)
{
    int land = LW > LH, k, cx, off, dshow, st, rad, x, y, w;
    char b[32];
    static const char *btn[3] = { "RETRY", "GARAGE", "MENU" };
    const char *title = res_reason == 2 ? "NO FUEL" : (res_reason == 3 ? "STUCK" : (res_reason == 1 ? "CRASH!" : "RESULT"));

    draw_frame(0, 0);
    dim();
    off = t < 14 ? (14 - t) * 10 : 0;
    panel(10, 6 - off, LW - 20, LH - 12);
    CLY0 = 0; CLY1 = LH;
    cx = land ? LW * 27 / 100 : LW / 2;
    y = 16 - off;
    gts_c(cx, y, 3, title, 255, 110, 90);
    if (res_newbest && ((gt >> 3) & 1)) gts_c(cx, y + 32 - (land ? 2 : 0), 2, "NEW BEST!", 255, 225, 90);
    else if (res_newbest) gts_c(cx, y + 32 - (land ? 2 : 0), 2, "NEW BEST!", 255, 160, 40);
    else { rb->snprintf(b, sizeof(b), "BEST %d M", sv.best[sv.map]); gts_c(cx, y + 36, 1, b, 175, 190, 235); }
    dshow = res_dist * imin(t, 40) / 40;
    rb->snprintf(b, sizeof(b), "%d", dshow);
    w = tw(b, 4) + 10 + tw("M", 2);
    gts(cx - w / 2, y + 52, 4, b, 255, 255, 255);
    gts(cx - w / 2 + tw(b, 4) + 10, y + 66, 2, "M", 255, 210, 80);
    st = res_dist >= STAR_D[2] ? 3 : (res_dist >= STAR_D[1] ? 2 : (res_dist >= STAR_D[0] ? 1 : 0));
    for (k = 0; k < 3; k++) {
        rad = 13 * imin(imax(t - (26 + k * 8), 0), 6) / 6;
        if (rad < 3 && k < st) continue;
        if (k < st) setc(255, 205, 50); else setc(50, 62, 110);
        star5(cx - (land ? 30 : 38) + k * (land ? 30 : 38), y + 108, k < st ? rad : 11);
    }
    /* details */
    x = land ? LW * 54 / 100 : 28;
    w = land ? LW - x - 22 : LW - 56;
    y = land ? 22 - off : 142 - off;
    {
        static const char *lab[4] = { "PICKUPS", "TRICKS", "DISTANCE", "STARS" };
        int val[4];
        int n = 0, j;
        val[0] = res_pick; val[1] = res_trick; val[2] = res_bonus; val[3] = res_star;
        for (j = 0; j < 4; j++) {
            if (j == 3 && !val[3]) break;
            gts(x, y + n * 14, 1, lab[j], 175, 190, 235);
            rb->snprintf(b, sizeof(b), "+%d", val[j]);
            gts_r(x + w, y + n * 14, 1, b, 255, 225, 90);
            n++;
        }
        y += n * 14 + 4;
        if (t > 40) {
            coin_icon(x + 8, y + 8);
            rb->snprintf(b, sizeof(b), "+%d", res_total);
            gts_r(x + w, y + 1, 2, b, 255, 225, 90);
        }
        if (ntro_new > 0 && ((gt >> 4) & 1)) {
            rb->snprintf(b, sizeof(b), "TROPHY: %s", tro_new[0]);
            if (land) gts(x, y + 24, 1, b, 255, 214, 60); else gts_c(LW / 2, y + 22, 1, b, 255, 214, 60);
        }
    }
    /* boutons */
    for (k = 0; k < 3; k++) {
        if (land) ui_button(LW * 54 / 100, 112 + k * 38 - off, LW - LW * 54 / 100 - 22, 28, btn[k], k == sel, 0);
        else      ui_button(28, 228 + k * 28 - off, LW - 56, 22, btn[k], k == sel, 0);
    }
}

static int results_screen(void)
{
    int t = 0, sel = 0, a;
    uact_reset();
    for (;;) {
        gt++; t++;
        draw_results(t, sel);
        rb->lcd_update();
        a = uact(HZ / 25);
        if (t < 25) continue;
        if (a == U_UP) sel = (sel + 2) % 3;
        else if (a == U_DN) sel = (sel + 1) % 3;
        else if (a == U_OK) return sel + 1;
        else if (a == U_BACK) return R_MENU;
    }
}

/* ------------------------------------------------------------------ */
/*  Pause                                                              */
/* ------------------------------------------------------------------ */
static int pause_menu(void)
{
    int sel = 0, a, t = 0, y0, h = 196, i;
    char b[24];
    uact_reset();
    for (;;) {
        gt++; t++;
        draw_frame(0, 0);
        dim();
        y0 = (LH - h) / 2;
        if (LH < 260) { h = 178; y0 = (LH - h) / 2; }
        panel(20, y0, LW - 40, h);
        gts_c(LW / 2, y0 + 12, 3, "PAUSED", 255, 214, 60);
        rb->snprintf(b, sizeof(b), "ASSIST: %s", ANAME[sv.assist]);
        {
            const char *it[4];
            it[0] = "RESUME"; it[1] = "RESTART"; it[2] = b; it[3] = "QUIT";
            for (i = 0; i < 4; i++)
                ui_button(30, y0 + 44 + i * (h - 54) / 4, LW - 60, 28, it[i], i == sel, i == 3 ? 2 : 0);
        }
        rb->lcd_update();
        a = uact(HZ / 25);
        if (a == U_UP) sel = (sel + 3) % 4;
        else if (a == U_DN) sel = (sel + 1) % 4;
        else if (a == U_BACK) return 0;
        else if (a == U_OK) {
            if (t < 6) continue;
            if (sel == 0) return 0;
            if (sel == 1) return 1;
            if (sel == 2) { sv.assist = (sv.assist + 1) % 3; save_cfg(); }
            if (sel == 3) return 2;
        }
    }
}

/* ------------------------------------------------------------------ */
/*  La partie                                                          */
/* ------------------------------------------------------------------ */
static void draw_intro(int intro)
{
    char b[48], n1[14], n2[14], n3[14];
    int w = LW - 24;
    if (intro <= 0 || ((intro >> 3) & 1 && intro < 40)) return;
    setc(255, 190, 40); rrect(10, LH - 92, w + 4, 50, 8);
    setc(18, 24, 52);   rrect(12, LH - 90, w, 46, 7);
    gts_c(LW / 2, LH - 84, 2, "HOLD GAS TO GO", 255, 255, 255);
    btn_name(sv.btn[A_GAS], n1, sizeof(n1));
    btn_name(sv.btn[A_BRAKE], n2, sizeof(n2));
    btn_name(sv.btn[A_PAUSE], n3, sizeof(n3));
    rb->snprintf(b, sizeof(b), "GAS %s  BRAKE %s", n1, n2);
    gts_c(LW / 2, LH - 62, 1, b, 255, 214, 60);
    rb->snprintf(b, sizeof(b), "PAUSE/MENU %s", n3);
    gts_c(LW / 2, LH - 52, 1, b, 175, 190, 235);
}

static int play(void)
{
    int i, s, held, gas, brake, lb, lf, pz, rs, ev, tilt, vx, d, steps, target, pc, res;
    int over = 0, overt = 0, stuck = 0, stuck2 = 0, nofuel = 0, intro = 240, pprev = 1, rprev = 1;
    int ztarget, lead_t, ly, shk, fps_n = 0, fps_val = 0, slow = 0, dz;
    long fps_t;
    char fb[16];
    long last, now;
    char b[32];
    const struct map *m = &MP[sv.map];

    set_logical();
    setup_params();
    seedh = (unsigned)*rb->current_tick * 2654435761u + 977u;
    terrain_init(seedh);
    for (i = 0; i < 90; i++) gen_next();
    for (i = 0; i < 32; i++) taken[i] = -1;
    ntaken = 0; run_pick = run_trick = run_ms = 0;
    run_back = run_front = run_wheel = run_maxflip = run_bestair = ms_i = run_bounces = 0;
    for (i = 0; i < 2; i++) { SPZ[i] = 0; SPV[i] = 0; PVX[i] = 0; PVY[i] = 0; }
    pdx = pdy = airfr = airang = flipc = whfr = whdone = 0;
    nqn = 0; nqt = 0; paused = 0; res_reason = 0; ntro_new = 0;
    parts_clear();
    X[0] = 100 << FP; X[1] = (100 + BLv) << FP;
    for (i = 0; i < 2; i++) {
        Y[i] = ground_at(X[i], &s) - (WRv << FP);
        PX[i] = X[i]; PY[i] = Y[i]; CON[i] = 1; WANG[i] = 0; WSPIN[i] = 0;
    }
    fuel = fmaxv; maxpx = 100;
    save_cfg();                                          /* on garde tout avant de partir */
    camx = 100 - LW / 3; camz = 256; camlead = 0; shake = 0;
    camy = (Y[0] >> FP) - LH * 55 / 100;
    last = *rb->current_tick;
    fps_t = last;

    for (;;) {
        while ((ev = rb->button_get(false)) != BUTTON_NONE)
            rb->default_event_handler(ev);
        held = rb->button_status();
        gas   = ISDOWN(held, sv.btn[A_GAS]);
        brake = ISDOWN(held, sv.btn[A_BRAKE]);
        lb    = ISDOWN(held, sv.btn[A_LBACK]);
        lf    = ISDOWN(held, sv.btn[A_LFWD]);
        pz    = ISDOWN(held, sv.btn[A_PAUSE]);
        rs    = ISDOWN(held, sv.btn[A_RESTART]);

        if (!over && pz && !pprev) {                         /* menu pause */
            res = pause_menu();
            last = *rb->current_tick; fps_t = last; fps_n = 0;
            if (res == 1) { res_reason = 0; commit_run(); return R_RETRY; }
            if (res == 2) { res_reason = 0; commit_run(); return R_MENU; }
        }
        pprev = pz;
        if (!over && rs && !rprev) { commit_run(); return R_RETRY; }   /* restart rapide */
        rprev = rs;

        now = *rb->current_tick;
        steps = (int)((now - last) / 2);
        if (steps <= 0) { rb->sleep(1); continue; }
        if (steps > 3) { steps = 3; last = now; } else last += steps * 2;

        tilt = ((gas || lb) ? 1 : 0) - ((brake || lf) ? 1 : 0);
        for (s = 0; s < steps; s++) {
            gt++;
            if (over) { overt++; parts_update(); continue; }
            physics(gas, brake, tilt);
            tricks_update();
            fuel -= gas ? 10 : 2;
            if (fuel < 0) fuel = 0;
            if (fuel > 0) nofuel = 0;
            pickups();
            vx = X[0] - PX[0];
            if (sv.gfx) {                                        /* poussiere et fumee */
                if (CON[0] && iabs(vx) > 100 && (gt & 1) == 0)
                    spawn((X[0] >> FP) - 2, (Y[0] >> FP) + WRv - 1, -(vx >> 5) - (int)(rnd() % 5), -(int)(rnd() % 6) - 1,
                          14, m->top[0] - 20, m->top[1] - 20, m->top[2] - 20, 3);
                if (gas && fuel > 0 && gt % 3 == 0)
                    spawn((X[0] >> FP) - BLv / 2 - 4, (Y[0] >> FP), -6, -2, 18, 150, 150, 156, 3);
            }
            parts_update();
            nq_tick();
            if (shake > 0 && (gt % 3) == 0) shake--;
            d = dist_m();
            while (ms_i < NMSTONE && d >= MSTONE[ms_i]) {
                rb->snprintf(b, sizeof(b), "%d M +%d", MSTONE[ms_i], MSTONE[ms_i] / 20);
                notify(b, 1);
                run_ms += MSTONE[ms_i] / 20;
                ms_i++;
            }
            if (head_crash()) { over = 1; res_reason = 1; }
            if (gas && fuel > 0 && iabs(vx) < 20 && CON[0]) stuck2++; else stuck2 = 0;
            if (stuck2 > 250) { over = 1; res_reason = 3; }                  /* bloque */
            if (fuel <= 0) {
                if (!nofuel) { nofuel = 1; notify("OUT OF FUEL", 3); }
                if (iabs(vx) < 30) stuck++; else stuck = 0;
                if (stuck > 90) { over = 1; res_reason = 2; }
            }
            if (intro > 0) intro--;
        }
        if (over && overt > 50) break;

        pc = clampi(iabs(X[0] - PX[0]) * 100 / VMAX, 0, 100);
        /* CAMERA : plus on va vite, plus elle RECULE (zoom arriere) et regarde loin devant ; elle revient quand on ralentit */
        ztarget = 256 - pc * 66 / 100 - ((!CON[0] && !CON[1]) ? 14 : 0);
        dz = ztarget - camz;
        camz += dz / 8 + (dz > 0 && dz < 8 ? 1 : (dz < 0 && dz > -8 ? -1 : 0));
        camz = clampi(camz, 160, 256);
        lead_t = pc * (LW / 9) / 100;
        dz = lead_t - camlead;
        camlead += dz / 10 + (dz > 0 && dz < 10 ? 1 : (dz < 0 && dz > -10 ? -1 : 0));
        while (tgen < (camx + LW * 2) / TSTEP + 14) gen_next();
        camx = (X[0] >> FP) - LW / 3 + camlead;
        if (camx < 0) camx = 0;
        ly = clampi(((Y[0] - PY[0]) * 6) >> FP, -24, 36);                 /* la camera regarde vers ou on va, en haut ou en bas */
        target = ((Y[0] + Y[1]) / 2 >> FP) - LH * 55 / 100 + ly;
        camy += (target - camy) / 6;
        shk = shake > 0 ? ((gt & 1) ? shake : -shake) : 0;
        camy += shk;
        draw_frame(gas, pc);
        camy -= shk;
        draw_intro(over ? 0 : intro);
        fps_n++;
        if (*rb->current_tick - fps_t >= HZ) {                           /* images par seconde */
            fps_val = fps_n; fps_n = 0; fps_t = *rb->current_tick;
            if (fps_val < 20) slow++; else slow = 0;
            if (sv.autogfx && slow >= 3 && sv.gfx > 0 && !over) {         /* le lecteur peine : on allege */
                sv.gfx--; slow = 0;
                notify("GRAPHICS LOWERED", 3);
            }
        }
        if (sv.showfps) { rb->snprintf(fb, sizeof(fb), "%d FPS", fps_val); gts_r(LW - 6, LH - 30, 1, fb, 255, 255, 255); }
        rb->lcd_update();
    }

    commit_run();
    res = results_screen();
    return res;
}

/* ------------------------------------------------------------------ */
/*  Menu d'accueil                                                     */
/* ------------------------------------------------------------------ */
static int home_gy;

static void scene_home(void)
{
    ui_scene(&MP[sv.map], home_gy);
    ui_car(sv.veh, LW / 2, home_gy, 1, 2);
}

static void check_ending(void)
{
    if (!sv.ending && goal_maps() >= NM) {
        sv.ending = 1;
        check_achievements();
        save_cfg();
        screen_ending();
    }
}

static void do_play(void)
{
    int r = R_RETRY;
    if (!controls_ok()) {
        controls_wizard();
        if (!controls_ok()) return;
    }
    if (!sv.seen) { sv.seen = 1; save_cfg(); screen_help(); }
    while (r == R_RETRY) { r = play(); check_ending(); }
    if (r == R_GARAGE) screen_garage();
}

static void main_home(void)
{
    int sel = 0, r, top;
    for (;;) {
        set_logical();
        home_gy = LH > LW ? 100 : 82;
        top = home_gy + 16;
        rb->snprintf(MI[0].t, 28, "PLAY");      rb->snprintf(MI[0].r, 20, "%s", VH[sv.veh].name); MI[0].rc = 1;
        rb->snprintf(MI[1].t, 28, "GARAGE");    MI[1].r[0] = 0;
        rb->snprintf(MI[2].t, 28, "UPGRADES");  MI[2].r[0] = 0;
        rb->snprintf(MI[3].t, 28, "MAPS");      rb->snprintf(MI[3].r, 20, "%s", MP[sv.map].name); MI[3].rc = 1;
        rb->snprintf(MI[4].t, 28, "TROPHIES");  rb->snprintf(MI[4].r, 20, "%d/%d", popcnt(sv.ach), NA); MI[4].rc = 1;
        rb->snprintf(MI[5].t, 28, "STATS");     MI[5].r[0] = 0;
        rb->snprintf(MI[6].t, 28, "SETTINGS");  MI[6].r[0] = 0;
        rb->snprintf(MI[7].t, 28, "HELP");      MI[7].r[0] = 0;
        rb->snprintf(MI[8].t, 28, "CREDITS");   MI[8].r[0] = 0;
        rb->snprintf(MI[9].t, 28, "QUIT");      MI[9].r[0] = 0; MI[9].rc = 3;
        if (sv.ending) rb->snprintf(ui_ttl, sizeof(ui_ttl), "LEGEND %d", 1 + sv.tot_dist / 5000);
        else           rb->snprintf(ui_ttl, sizeof(ui_ttl), "HILL CLIMB");
        ui_coins = sv.coins;
        r = menu_list(10, sel, cb_text, 28, top, scene_home);
        if (r < 0) return;
        sel = r;
        switch (r) {
        case 0: do_play(); break;
        case 1: screen_garage(); break;
        case 2: screen_upgrades(); break;
        case 3: screen_maps(); break;
        case 4: screen_trophies(); break;
        case 5: screen_stats(); break;
        case 6: screen_settings(); break;
        case 7: screen_help(); break;
        case 8: screen_credits(); break;
        case 9: return;
        }
        save_cfg();
    }
}

enum plugin_status plugin_start(const void *parameter)
{
    (void)parameter;
    load_cfg();
    set_logical();
    if (screen_title()) main_home();
    save_cfg();
    return PLUGIN_OK;
}
