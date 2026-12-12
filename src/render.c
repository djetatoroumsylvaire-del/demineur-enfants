#include "render.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "atlas.h"
#include "font.h"

#define PAD      10
#define MARGIN   20
#define HEADER   84
#define FOOTER   88
#define MIN_W    560
#define PILL_H   32
#define CHIP_W   124
#define CHIP_H   32
#define CHIP_GAP 12
#define HINT_W   100
#define N_CELLS  (BOARD_MAX_W * BOARD_MAX_H)
#define N_CONFETTI 150
#define PI_F     3.14159265f

typedef struct {
    float x, y, vx, vy, rot, vrot, life;
    Uint8 r, g, b;
} Confetti;

struct Renderer {
    SDL_Renderer *sdl;
    SDL_Texture  *atlas, *bg;
    Font          ui, num;

    /* Etat des animations (l'affichage seul s'en occupe, le jeu l'ignore) */
    float        pop[N_CELLS];        /* progression 0..1 de la decouverte */
    float        flag_pop[N_CELLS];   /* progression 0..1 de la pose du drapeau */
    unsigned char was_revealed[N_CELLS], was_flagged[N_CELLS];
    int          prev_w, prev_h;
    GameState    prev_state;
    float        shake;               /* secondes de secousse restantes */
    float        clock;
    Confetti     confetti[N_CONFETTI];
    int          n_confetti;
    uint32_t     rng;
};

/* ---- Outils ------------------------------------------------------------------------- */
static SDL_Texture *load_texture(SDL_Renderer *r, const char *dir, const char *file)
{
    char path[512];
    snprintf(path, sizeof path, "%s/%s", dir, file);
    SDL_Surface *s = SDL_LoadPNG(path);
    if (!s) {
        fprintf(stderr, "Impossible de charger %s : %s\n", path, SDL_GetError());
        return NULL;
    }
    SDL_Texture *t = SDL_CreateTextureFromSurface(r, s);
    SDL_DestroySurface(s);
    if (t) SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR);
    return t;
}

static float rnd(Renderer *R)   /* 0..1 */
{
    uint32_t x = R->rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    R->rng = x;
    return (float)(x & 0xFFFFFF) / 16777216.f;
}

static float ease_out_back(float t)
{
    const float c1 = 1.70158f, c3 = c1 + 1.f;
    const float u = t - 1.f;
    return 1.f + c3 * u * u * u + c1 * u * u;
}

static void tint(Renderer *R, int r, int g, int b, int a)
{
    SDL_SetTextureColorMod(R->atlas, (Uint8)r, (Uint8)g, (Uint8)b);
    SDL_SetTextureAlphaMod(R->atlas, (Uint8)a);
}

static void untint(Renderer *R) { tint(R, 255, 255, 255, 255); }

static void blit(Renderer *R, SDL_FRect src, float x, float y, float w, float h)
{
    const SDL_FRect d = {x, y, w, h};
    SDL_RenderTexture(R->sdl, R->atlas, &src, &d);
}

/* Decoupe en 9 : les coins gardent leur taille, le centre s'etire. */
static void blit9(Renderer *R, SDL_FRect src, float slice, float x, float y, float w, float h)
{
    const SDL_FRect d = {x, y, w, h};
    SDL_RenderTexture9Grid(R->sdl, R->atlas, &src, slice, slice, slice, slice, SPRITE_SCALE, &d);
}

static void text(Renderer *R, const Font *f, float x, float base, float size, const char *s,
                 int r, int g, int b, int a)
{
    font_draw(R->sdl, f, x, base, size, s, r, g, b, a);
}

static void text_center(Renderer *R, const Font *f, float cx, float base, float size, const char *s,
                        int r, int g, int b, int a)
{
    text(R, f, cx - font_width(f, s, size) * 0.5f, base, size, s, r, g, b, a);
}

/* Temps a la francaise : 1,6 s */
static void fmt_seconds(char *out, size_t n, uint32_t ms)
{
    snprintf(out, n, "%.1f s", (double)ms / 1000.0);
    for (char *p = out; *p; ++p)
        if (*p == '.') *p = ',';
}

/* ---- Creation ----------------------------------------------------------------------- */
Renderer *renderer_create(SDL_Renderer *sdl, const char *asset_dir)
{
    Renderer *R = calloc(1, sizeof *R);
    if (!R) return NULL;
    R->sdl = sdl;
    R->rng = 0x2545F491u;
    R->atlas = load_texture(sdl, asset_dir, "atlas.png");
    R->bg = load_texture(sdl, asset_dir, "background.png");
    if (!R->atlas || !R->bg || !font_load(&R->ui, sdl, asset_dir, "font_ui") ||
        !font_load(&R->num, sdl, asset_dir, "font_num")) {
        renderer_destroy(R);
        return NULL;
    }
    return R;
}

void renderer_destroy(Renderer *R)
{
    if (!R) return;
    if (R->atlas) SDL_DestroyTexture(R->atlas);
    if (R->bg) SDL_DestroyTexture(R->bg);
    font_free(&R->ui);
    font_free(&R->num);
    free(R);
}

/* ---- Mise en page --------------------------------------------------------------------- */
Layout layout_for(const Board *b)
{
    Layout l;
    /* Les petits niveaux ont de grandes cases : plus lisibles pour les enfants. */
    l.cell = b->width <= 9 ? 44 : 32;
    l.grid_w = b->width * l.cell;
    l.grid_h = b->height * l.cell;
    l.win_w = l.grid_w + 2 * MARGIN;
    if (l.win_w < MIN_W) l.win_w = MIN_W;
    l.origin_x = (l.win_w - l.grid_w) / 2;
    l.origin_y = HEADER + PAD;
    l.win_h = HEADER + PAD + l.grid_h + PAD + FOOTER;
    return l;
}

bool render_cell_at(const Layout *l, const Board *b, float px, float py, int *cx, int *cy)
{
    const float x = px - (float)l->origin_x, y = py - (float)l->origin_y;
    if (x < 0.f || y < 0.f) return false;
    const int ix = (int)(x / (float)l->cell), iy = (int)(y / (float)l->cell);
    if (ix >= b->width || iy >= b->height) return false;
    *cx = ix;
    *cy = iy;
    return true;
}

bool render_face_hit(const Layout *l, float px, float py)
{
    return fabsf(px - (float)l->win_w * 0.5f) <= 26.f && fabsf(py - 42.f) <= 26.f;
}

static SDL_FRect chip_rect(const Layout *l, int i)
{
    const float total = (float)SCORE_LEVELS * CHIP_W + (SCORE_LEVELS - 1) * CHIP_GAP;
    return (SDL_FRect){floorf((float)l->win_w * 0.5f - total * 0.5f) + (float)i * (CHIP_W + CHIP_GAP),
                       (float)(l->origin_y + l->grid_h + PAD + 46), CHIP_W, CHIP_H};
}

int render_level_at(const Layout *l, float px, float py)
{
    for (int i = 0; i < SCORE_LEVELS; ++i) {
        const SDL_FRect r = chip_rect(l, i);
        if (px >= r.x && px <= r.x + r.w && py >= r.y && py <= r.y + r.h) return i;
    }
    return -1;
}

static SDL_FRect hint_rect(const Layout *l)
{
    return (SDL_FRect){(float)l->win_w - HINT_W - 14.f,
                       (float)(l->origin_y + l->grid_h + PAD + 6), HINT_W, PILL_H};
}

bool render_hint_hit(const Layout *l, float px, float py)
{
    const SDL_FRect r = hint_rect(l);
    return px >= r.x && px <= r.x + r.w && py >= r.y && py <= r.y + r.h;
}

/* ---- Animations ------------------------------------------------------------------------ */
static void spawn_confetti(Renderer *R, const Layout *l)
{
    static const Uint8 pal[6][3] = {{255, 200, 87}, {255, 107, 122}, {110, 193, 255},
                                    {94, 230, 168}, {181, 146, 255}, {255, 255, 255}};
    R->n_confetti = N_CONFETTI;
    for (int i = 0; i < N_CONFETTI; ++i) {
        Confetti *c = &R->confetti[i];
        c->x = rnd(R) * (float)l->win_w;
        c->y = -rnd(R) * 260.f;
        c->vx = (rnd(R) - 0.5f) * 120.f;
        c->vy = 60.f + rnd(R) * 140.f;
        c->rot = rnd(R) * 6.28f;
        c->vrot = (rnd(R) - 0.5f) * 14.f;
        c->life = 3.2f + rnd(R) * 1.6f;
        const int k = (int)(rnd(R) * 6.f) % 6;
        c->r = pal[k][0]; c->g = pal[k][1]; c->b = pal[k][2];
    }
}

static void update_animations(Renderer *R, const Board *b, const Layout *l, float dt)
{
    R->clock += dt;
    if (b->width != R->prev_w || b->height != R->prev_h) {      /* autre niveau : on repart de zero */
        memset(R->was_revealed, 0, sizeof R->was_revealed);
        memset(R->was_flagged, 0, sizeof R->was_flagged);
        for (int i = 0; i < N_CELLS; ++i) R->pop[i] = R->flag_pop[i] = 1.f;
        R->prev_w = b->width;
        R->prev_h = b->height;
    }
    for (int i = 0; i < b->width * b->height; ++i) {
        const Cell *c = &b->cells[i];
        if (c->revealed && !R->was_revealed[i]) R->pop[i] = 0.f;
        if (c->flagged && !R->was_flagged[i]) R->flag_pop[i] = 0.f;
        R->was_revealed[i] = c->revealed;
        R->was_flagged[i] = c->flagged;
        R->pop[i] = fminf(1.f, R->pop[i] + dt / 0.24f);
        R->flag_pop[i] = fminf(1.f, R->flag_pop[i] + dt / 0.2f);
    }

    if (b->state == GAME_LOST && R->prev_state != GAME_LOST) R->shake = 0.5f;
    if (b->state == GAME_WON && R->prev_state != GAME_WON) spawn_confetti(R, l);
    if (b->state != GAME_WON) R->n_confetti = 0;
    R->prev_state = b->state;
    R->shake = fmaxf(0.f, R->shake - dt);

    for (int i = 0; i < R->n_confetti; ++i) {
        Confetti *c = &R->confetti[i];
        c->life -= dt;
        c->vy += 140.f * dt;
        c->x += c->vx * dt + sinf(R->clock * 3.f + (float)i) * 18.f * dt;
        c->y += c->vy * dt;
        c->rot += c->vrot * dt;
    }
}

/* ---- Grille ------------------------------------------------------------------------------ */
static void draw_cell(Renderer *R, const Board *b, int cx, int cy, const Layout *l, float ox, float oy,
                      bool hover, bool pressed)
{
    static const Uint8 pal[9][3] = {{0, 0, 0},       {110, 193, 255}, {94, 230, 168}, {255, 107, 122},
                                    {181, 146, 255}, {255, 180, 84},  {64, 217, 208}, {237, 239, 255},
                                    {154, 163, 199}};
    const int cell = l->cell;
    const int idx = cy * b->width + cx;
    const Cell *c = &b->cells[idx];
    const float x = (float)(l->origin_x + cx * cell) + ox, y = (float)(l->origin_y + cy * cell) + oy;
    const bool playing = b->state == GAME_READY || b->state == GAME_PLAYING;

    if (!c->revealed) {
        if (pressed && !c->flagged)       blit(R, (SDL_FRect){SPR_PRESSED}, x, y, (float)cell, (float)cell);
        else if (hover && playing)        blit(R, (SDL_FRect){SPR_HOVER}, x, y, (float)cell, (float)cell);
        else                              blit(R, (SDL_FRect){SPR_HIDDEN}, x, y, (float)cell, (float)cell);
        if (c->flagged) {
            const float p = R->flag_pop[idx];
            const float s = 1.f + 0.4f * (1.f - p);          /* le drapeau se plante : grand puis normal */
            const float sz = cell * s;
            blit(R, (SDL_FRect){SPR_FLAG}, x + (cell - sz) * 0.5f, y + (cell - sz) * 0.5f - 6.f * (1.f - p), sz, sz);
            if (b->state == GAME_LOST && !c->mine) blit(R, (SDL_FRect){SPR_WRONG}, x, y, (float)cell, (float)cell);
        }
        return;
    }

    const float p = R->pop[idx];
    const float s = 0.55f + 0.45f * ease_out_back(p);
    const float sz = cell * s;
    const float rx = x + (cell - sz) * 0.5f, ry = y + (cell - sz) * 0.5f;
    const int alpha = (int)(255.f * fminf(1.f, p * 2.5f));

    tint(R, 255, 255, 255, alpha);
    blit(R, idx == b->exploded ? (SDL_FRect){SPR_BOOM} : (SDL_FRect){SPR_REVEALED}, rx, ry, sz, sz);
    if (c->mine) {
        blit(R, (SDL_FRect){SPR_MINE}, rx, ry, sz, sz);
    } else if (c->adjacent > 0) {
        char s1[2] = {(char)('0' + c->adjacent), 0};
        const float size = 23.f * (float)cell / 32.f * s;
        const float w = font_width(&R->num, s1, size);
        text(R, &R->num, x + cell * 0.5f - w * 0.5f, y + cell * 0.5f + 0.36f * size, size, s1,
             pal[c->adjacent][0], pal[c->adjacent][1], pal[c->adjacent][2], alpha);
    }
    untint(R);
}

/* ---- Interface ------------------------------------------------------------------------------ */
static void draw_counter(Renderer *R, float x, float y, int value, SDL_FRect icon)
{
    char buf[16];
    if (value < -99) value = -99;
    if (value > 999) value = 999;
    snprintf(buf, sizeof buf, "%03d", value);

    blit9(R, (SDL_FRect){SPR_INSET}, SLICE_INSET, x, y, 116, 52);
    tint(R, 255, 176, 64, 60);
    blit(R, (SDL_FRect){SPR_GLOW}, x + 30, y - 6, 100, 64);
    untint(R);
    blit(R, icon, x + 8, y + 11, 30, 30);
    const float size = 32.f;
    text(R, &R->num, x + 116.f - 12.f - font_width(&R->num, buf, size), y + 26.f + 0.36f * size, size, buf,
         255, 200, 92, 255);
}

static void draw_header(Renderer *R, const Board *b, const UiState *ui, const Layout *l)
{
    const float w = (float)l->win_w, mid = w * 0.5f;
    char buf[64];

    blit9(R, (SDL_FRect){SPR_PANEL}, SLICE_PANEL, 12, 8, w - 24, 68);
    draw_counter(R, 28, 16, board_mines_left(b), (SDL_FRect){SPR_MINE});
    draw_counter(R, w - 28 - 116, 16, (int)(ui->elapsed_ms / 1000), (SDL_FRect){SPR_CLOCK});

    /* Niveau a gauche, record a droite */
    const float left_mid = (28.f + 116.f + (mid - 26.f)) * 0.5f;
    const float right_mid = ((mid + 26.f) + (w - 28.f - 116.f)) * 0.5f;
    text_center(R, &R->ui, left_mid, 33, 11, "NIVEAU", 150, 162, 214, 255);
    text_center(R, &R->ui, left_mid, 54, 14, ui->level_names[ui->level], 237, 239, 255, 255);
    text_center(R, &R->ui, right_mid, 33, 11, "RECORD", 150, 162, 214, 255);
    if (ui->best_ms) fmt_seconds(buf, sizeof buf, ui->best_ms);
    else             snprintf(buf, sizeof buf, "aucun");
    text_center(R, &R->ui, right_mid, 54, 14, buf, 255, 200, 92, 255);

    /* Visage (bouton de nouvelle partie) */
    const bool halo = ui->hover_face || b->state == GAME_WON;
    tint(R, 255, 214, 130, halo ? 150 : 70);
    blit(R, (SDL_FRect){SPR_GLOW}, mid - 42, 0, 84, 84);
    untint(R);
    SDL_FRect face = {SPR_FACE_NORMAL};
    if (b->state == GAME_WON)       face = (SDL_FRect){SPR_FACE_WIN};
    else if (b->state == GAME_LOST) face = (SDL_FRect){SPR_FACE_LOST};
    else if (ui->pressing)          face = (SDL_FRect){SPR_FACE_OOH};
    const float fs = ui->hover_face ? 52.f : 48.f;
    blit(R, face, mid - fs * 0.5f, 42.f - fs * 0.5f, fs, fs);
}

static void draw_grid(Renderer *R, const Board *b, const UiState *ui, const Layout *l)
{
    float ox = 0.f, oy = 0.f;
    if (R->shake > 0.f) {                                   /* secousse a la defaite */
        const float amp = 7.f * (R->shake / 0.5f);
        ox = floorf(sinf(R->clock * 70.f) * amp + 0.5f);
        oy = floorf(cosf(R->clock * 83.f) * amp + 0.5f);
    }
    blit9(R, (SDL_FRect){SPR_INSET}, SLICE_INSET, (float)(l->origin_x - PAD) + ox, (float)(l->origin_y - PAD) + oy,
          (float)(l->grid_w + 2 * PAD), (float)(l->grid_h + 2 * PAD));
    for (int y = 0; y < b->height; ++y)
        for (int x = 0; x < b->width; ++x) {
            const bool here = ui->hover_x == x && ui->hover_y == y;
            draw_cell(R, b, x, y, l, ox, oy, here, here && ui->pressing);
        }
}

static void draw_footer(Renderer *R, const Board *b, const UiState *ui, const Layout *l)
{
    char buf[128];
    const float mid = (float)l->win_w * 0.5f;
    const float py = (float)(l->origin_y + l->grid_h + PAD + 6);
    int pr = 70, pg = 84, pb = 210, tr = 255, tg = 255, tb = 255;

    if (b->state == GAME_WON) {
        char t[32];
        fmt_seconds(t, sizeof t, ui->elapsed_ms);
        snprintf(buf, sizeof buf, ui->new_record ? "Bravo ! %s · nouveau record !" : "Bravo ! Gagné en %s !", t);
        pr = 255; pg = 196; pb = 84; tr = 60; tg = 36; tb = 0;
    } else if (b->state == GAME_LOST) {
        snprintf(buf, sizeof buf, "Oups, une mine ! Clique sur le smiley pour rejouer");
        pr = 238; pg = 78; pb = 98;
    } else if (b->state == GAME_READY) {
        snprintf(buf, sizeof buf, "Clique sur une case pour commencer !");
    } else if (ui->hint_active) {
        snprintf(buf, sizeof buf, ui->hint_mine ? "Un drapeau irait bien ici !" : "Cette case est sûre, vas-y !");
        pr = 255; pg = 170; pb = 60;
    } else {
        snprintf(buf, sizeof buf, "Encore %d cases à découvrir", b->width * b->height - b->mines - b->revealed_count);
    }
    /* Tailles et positions entieres : une largeur fractionnaire laisse une couture entre les morceaux. */
    const float avail = (float)l->win_w - 2.f * 14.f - (HINT_W + 12.f);
    float pw = 2.f * ceilf(fmaxf(220.f, font_width(&R->ui, buf, 16.f) + 40.f) * 0.5f);
    if (pw > avail) pw = 2.f * ceilf(avail * 0.5f);
    tint(R, pr, pg, pb, 235);
    blit9(R, (SDL_FRect){SPR_PILL}, SLICE_PILL, floorf(mid - pw * 0.5f), py, pw, PILL_H);
    untint(R);
    text_center(R, &R->ui, mid, py + 21.f, 16.f, buf, tr, tg, tb, 255);

    /* Bouton « Indice » : trouve une case sure pour l'enfant. */
    const SDL_FRect hb = hint_rect(l);
    tint(R, 255, 176, 64, ui->hover_hint ? 255 : 210);
    blit9(R, (SDL_FRect){SPR_PILL}, SLICE_PILL, hb.x, hb.y, hb.w, hb.h);
    untint(R);
    text_center(R, &R->ui, hb.x + hb.w * 0.5f, hb.y + 21.f, 15.f, "Indice", 70, 40, 0, 255);

    for (int i = 0; i < SCORE_LEVELS; ++i) {                 /* boutons de niveau */
        const SDL_FRect r = chip_rect(l, i);
        const bool on = i == ui->level, hov = i == ui->hover_chip;
        if (on) tint(R, 124, 140, 255, 255);
        else    tint(R, 255, 255, 255, hov ? 70 : 32);
        blit9(R, (SDL_FRect){SPR_PILL}, SLICE_PILL, r.x, r.y, r.w, r.h);
        untint(R);
        text_center(R, &R->ui, r.x + r.w * 0.5f, r.y + 21.f, 15.f, ui->level_names[i],
                    on ? 255 : 190, on ? 255 : 198, on ? 255 : 235, 255);
    }
}

static void draw_confetti(Renderer *R)
{
    SDL_Renderer *r = R->sdl;
    for (int i = 0; i < R->n_confetti; ++i) {
        const Confetti *c = &R->confetti[i];
        if (c->life <= 0.f) continue;
        const float a = fminf(1.f, c->life);
        const float cs = cosf(c->rot), sn = sinf(c->rot);
        const SDL_FColor col = {c->r / 255.f, c->g / 255.f, c->b / 255.f, a};
        const float hx[4] = {-5.f, 5.f, 5.f, -5.f}, hy[4] = {-3.f, -3.f, 3.f, 3.f};
        SDL_Vertex v[4];
        for (int k = 0; k < 4; ++k) {
            v[k].position.x = c->x + hx[k] * cs - hy[k] * sn;
            v[k].position.y = c->y + hx[k] * sn + hy[k] * cs;
            v[k].color = col;
            v[k].tex_coord.x = v[k].tex_coord.y = 0.f;
        }
        const int idx[6] = {0, 1, 2, 0, 2, 3};
        SDL_RenderGeometry(r, NULL, v, 4, idx, 6);
    }
}

/* Halo pulsant sur la case que l'indice signale. */
static void draw_hint(Renderer *R, const UiState *ui, const Layout *l)
{
    if (!ui->hint_active) return;
    const float pulse = 0.5f + 0.5f * sinf(R->clock * 6.f);
    const int alpha = (int)(90.f + 110.f * pulse);
    const float sz = (float)l->cell * 2.3f;
    const float cx = (float)(l->origin_x + ui->hint_x * l->cell) + l->cell * 0.5f;
    const float cy = (float)(l->origin_y + ui->hint_y * l->cell) + l->cell * 0.5f;
    if (ui->hint_mine) tint(R, 255, 120, 140, alpha);
    else               tint(R, 255, 214, 90, alpha);
    blit(R, (SDL_FRect){SPR_GLOW}, cx - sz * 0.5f, cy - sz * 0.5f, sz, sz);
    untint(R);
}

void render_game(Renderer *R, const Board *b, const UiState *ui, const Layout *l, float dt)
{
    SDL_Renderer *r = R->sdl;
    update_animations(R, b, l, dt);

    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, 10, 12, 34, 255);
    SDL_RenderClear(r);
    SDL_RenderTexture(r, R->bg, NULL, NULL);

    draw_header(R, b, ui, l);
    draw_grid(R, b, ui, l);
    draw_hint(R, ui, l);
    draw_footer(R, b, ui, l);
    draw_confetti(R);
}
