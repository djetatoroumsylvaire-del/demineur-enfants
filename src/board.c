#include "board.h"

#include <stdlib.h>
#include <string.h>

/* ---- Generateur pseudo-aleatoire (xorshift32) ------------------------------ */
static uint32_t rng_next(uint32_t *s)
{
    uint32_t x = *s;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *s = x;
    return x;
}

/* ---- Utilitaires -------------------------------------------------------------- */
static bool in_bounds(const Board *b, int x, int y)
{
    return x >= 0 && y >= 0 && x < b->width && y < b->height;
}

static Cell *at(Board *b, int x, int y)
{
    return &b->cells[y * b->width + x];
}

static const Cell *cat(const Board *b, int x, int y)
{
    return &b->cells[y * b->width + x];
}

static void compute_adjacent(Board *b)
{
    for (int y = 0; y < b->height; ++y) {
        for (int x = 0; x < b->width; ++x) {
            int n = 0;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx)
                    if ((dx || dy) && in_bounds(b, x + dx, y + dy) && cat(b, x + dx, y + dy)->mine)
                        ++n;
            at(b, x, y)->adjacent = (uint8_t)n;
        }
    }
}

/* ---- Creation / destruction ----------------------------------------------------- */
Board *board_create(int width, int height, int mines, uint32_t seed)
{
    if (width < 1 || height < 1 || width > BOARD_MAX_W || height > BOARD_MAX_H) return NULL;
    if (mines < 1 || mines > width * height - 1) return NULL;

    Board *b = malloc(sizeof *b);
    if (!b) return NULL;
    b->cells = calloc((size_t)width * (size_t)height, sizeof(Cell));
    if (!b->cells) {
        free(b);
        return NULL;
    }
    b->width = width;
    b->height = height;
    b->mines = mines;
    board_reset(b, seed);
    return b;
}

void board_destroy(Board *b)
{
    if (!b) return;
    free(b->cells);
    free(b);
}

void board_reset(Board *b, uint32_t seed)
{
    memset(b->cells, 0, sizeof(Cell) * (size_t)b->width * (size_t)b->height);
    b->state = GAME_READY;
    b->revealed_count = 0;
    b->flag_count = 0;
    b->exploded = -1;
    b->rng = seed * 2654435761u + 0x6D2B79F5u;      /* melange : graines proches != parties proches */
    if (b->rng == 0) b->rng = 0x9E3779B9u;
    for (int i = 0; i < 8; ++i) rng_next(&b->rng);
}

Board *board_from_layout(const char *const *rows, int height)
{
    if (!rows || height < 1 || !rows[0]) return NULL;
    const int width = (int)strlen(rows[0]);
    int mines = 0;
    for (int y = 0; y < height; ++y) {
        if (!rows[y] || (int)strlen(rows[y]) != width) return NULL;
        for (int x = 0; x < width; ++x) {
            if (rows[y][x] == '*') ++mines;
            else if (rows[y][x] != '.') return NULL;
        }
    }
    Board *b = board_create(width, height, mines, 1);
    if (!b) return NULL;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            at(b, x, y)->mine = rows[y][x] == '*';
    compute_adjacent(b);
    b->state = GAME_PLAYING;
    return b;
}

/* ---- Placement des mines (au premier clic) ----------------------------------------- */
static void place_mines(Board *b, int safe_x, int safe_y)
{
    const int total = b->width * b->height;
    /* Si la grille est assez grande, tout le carre 3x3 du premier clic est sans mine :
     * la premiere case est alors un zero et la propagation demarre. */
    const bool wide = b->mines <= total - 9;
    int placed = 0;
    while (placed < b->mines) {
        const int i = (int)(rng_next(&b->rng) % (uint32_t)total);
        const int x = i % b->width, y = i / b->width;
        if (b->cells[i].mine) continue;
        const int dx = abs(x - safe_x), dy = abs(y - safe_y);
        if (wide ? (dx <= 1 && dy <= 1) : (dx == 0 && dy == 0)) continue;
        b->cells[i].mine = true;
        ++placed;
    }
    compute_adjacent(b);
}

/* ---- Decouverte --------------------------------------------------------------------- */
/* Propagation recursive : une case vide (0 mine voisine) decouvre ses voisines. */
static void flood(Board *b, int x, int y)
{
    if (!in_bounds(b, x, y)) return;
    Cell *c = at(b, x, y);
    if (c->revealed || c->flagged) return;
    c->revealed = true;
    ++b->revealed_count;
    if (c->adjacent != 0 || c->mine) return;
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx)
            if (dx || dy) flood(b, x + dx, y + dy);
}

static void lose(Board *b, int index)
{
    b->state = GAME_LOST;
    b->exploded = index;
    for (int i = 0; i < b->width * b->height; ++i)
        if (b->cells[i].mine && !b->cells[i].flagged) b->cells[i].revealed = true;
}

static bool check_win(Board *b)
{
    if (b->revealed_count != b->width * b->height - b->mines) return false;
    b->state = GAME_WON;
    b->flag_count = 0;
    for (int i = 0; i < b->width * b->height; ++i)
        if (b->cells[i].mine) {
            b->cells[i].flagged = true;
            ++b->flag_count;
        }
    return true;
}

RevealResult board_reveal(Board *b, int x, int y)
{
    if (!in_bounds(b, x, y)) return REVEAL_NOOP;
    if (b->state == GAME_WON || b->state == GAME_LOST) return REVEAL_NOOP;
    Cell *c = at(b, x, y);
    if (c->revealed || c->flagged) return REVEAL_NOOP;

    if (b->state == GAME_READY) {
        place_mines(b, x, y);
        b->state = GAME_PLAYING;
    }
    if (c->mine) {
        lose(b, y * b->width + x);
        return REVEAL_MINE;
    }
    flood(b, x, y);
    return check_win(b) ? REVEAL_WIN : REVEAL_OK;
}

bool board_toggle_flag(Board *b, int x, int y)
{
    if (!in_bounds(b, x, y)) return false;
    if (b->state != GAME_READY && b->state != GAME_PLAYING) return false;
    Cell *c = at(b, x, y);
    if (c->revealed) return false;
    c->flagged = !c->flagged;
    b->flag_count += c->flagged ? 1 : -1;
    return true;
}

/* Clic sur un chiffre dont le nombre de drapeaux voisins est exact : on decouvre
 * toutes les autres voisines (une erreur de drapeau fait donc exploser une mine). */
int board_chord(Board *b, int x, int y)
{
    if (!in_bounds(b, x, y) || b->state != GAME_PLAYING) return 0;
    const Cell *c = cat(b, x, y);
    if (!c->revealed || c->adjacent == 0) return 0;

    int flags = 0;
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx)
            if ((dx || dy) && in_bounds(b, x + dx, y + dy) && at(b, x + dx, y + dy)->flagged) ++flags;
    if (flags != c->adjacent) return 0;

    int triggered = 0;
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx) {
            if (!(dx || dy)) continue;
            const RevealResult r = board_reveal(b, x + dx, y + dy);
            if (r != REVEAL_NOOP) ++triggered;
            if (r == REVEAL_MINE) return triggered;
        }
    return triggered;
}

const Cell *board_cell(const Board *b, int x, int y)
{
    if (!b || !in_bounds(b, x, y)) return NULL;
    return &b->cells[y * b->width + x];
}

int board_mines_left(const Board *b)
{
    return b->mines - b->flag_count;
}

/* ---- Indice ---------------------------------------------------------------------------- */
/* Compte, autour d'un chiffre decouvert, les voisines cachees et drapelees. */
static void neighbors_info(const Board *b, int x, int y, int *covered, int *flags)
{
    *covered = *flags = 0;
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx) {
            if (!(dx || dy) || !in_bounds(b, x + dx, y + dy)) continue;
            const Cell *n = cat(b, x + dx, y + dy);
            if (!n->revealed) {
                ++*covered;
                if (n->flagged) ++*flags;
            }
        }
}

bool board_hint(const Board *b, int *hx, int *hy, bool *is_mine)
{
    if (!b || b->state == GAME_WON || b->state == GAME_LOST) return false;

    /* Regle 1 : chiffre complet (toutes ses mines sont drapelees) ->
     * ses voisines cachees non drapelees sont sures. */
    for (int y = 0; y < b->height; ++y)
        for (int x = 0; x < b->width; ++x) {
            const Cell *c = cat(b, x, y);
            if (!c->revealed || c->adjacent == 0) continue;
            int covered, flags;
            neighbors_info(b, x, y, &covered, &flags);
            if (flags == c->adjacent && covered > flags) {
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        if (!(dx || dy) || !in_bounds(b, x + dx, y + dy)) continue;
                        const Cell *n = cat(b, x + dx, y + dy);
                        if (!n->revealed && !n->flagged) {
                            *hx = x + dx; *hy = y + dy; *is_mine = false;
                            return true;
                        }
                    }
            }
        }

    /* Regle 2 : toutes les cases cachees restantes d'un chiffre sont des mines. */
    for (int y = 0; y < b->height; ++y)
        for (int x = 0; x < b->width; ++x) {
            const Cell *c = cat(b, x, y);
            if (!c->revealed || c->adjacent == 0) continue;
            int covered, flags;
            neighbors_info(b, x, y, &covered, &flags);
            if (covered - flags == c->adjacent - flags && covered > flags) {
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        if (!(dx || dy) || !in_bounds(b, x + dx, y + dy)) continue;
                        const Cell *n = cat(b, x + dx, y + dy);
                        if (!n->revealed && !n->flagged) {
                            *hx = x + dx; *hy = y + dy; *is_mine = true;
                            return true;
                        }
                    }
            }
        }

    /* Regle 3 (filet de securite pour les enfants) : une case cachee sans mine,
     * le plus pres possible des zones deja ouvertes. */
    int best = -1, best_open = -1;
    for (int y = 0; y < b->height; ++y)
        for (int x = 0; x < b->width; ++x) {
            const Cell *c = cat(b, x, y);
            if (c->revealed || c->flagged || c->mine) continue;
            int open = 0;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx)
                    if ((dx || dy) && in_bounds(b, x + dx, y + dy) && cat(b, x + dx, y + dy)->revealed)
                        ++open;
            if (b->state == GAME_READY) open = 1;   /* premier clic : jamais de mine */
            if (open > best_open) { best_open = open; best = y * b->width + x; }
        }
    if (best < 0) return false;
    *hx = best % b->width;
    *hy = best / b->width;
    *is_mine = false;
    return true;
}
