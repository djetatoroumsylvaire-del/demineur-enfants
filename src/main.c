/* ============================================================================
 *  Demineur : jeu complet en C avec SDL3
 *    - logique du jeu   : board.c   (testee seule, sans SDL)
 *    - meilleurs temps  : scores.c
 *    - affichage        : render.c
 *    - boucle, entrees  : main.c
 * ========================================================================== */
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "audio.h"
#include "board.h"
#include "render.h"
#include "scores.h"

typedef struct {
    const char *name;
    int w, h, mines;
} Level;

/* Ce fichier est en UTF-8 (option /utf-8 de MSVC dans le CMakeLists). */
static const Level LEVELS[SCORE_LEVELS] = {
    {"Petit", 7, 7, 5},
    {"Facile", 9, 9, 10},
    {"Moyen", 16, 16, 40},
    {"Géant", 30, 16, 99},
};
static const char *const LEVEL_NAMES[SCORE_LEVELS] = {"Petit", "Facile", "Moyen", "Géant"};

typedef struct {
    Board      *board;
    Renderer   *renderer;
    int         level;
    Layout      layout;
    bool        started, finished, new_record;
    uint32_t    start_ms, final_ms;
    Scores      scores;
    const char *scores_path;

    /* Indice affiche a l'ecran (case sure, ou mine a drapeau) */
    bool     hint_active, hint_mine;
    int      hint_x, hint_y;
    float    hint_left;      /* secondes d'affichage restantes */
} Game;

/* En mode test (--frames), le temps avance de 16 ms par image : resultats reproductibles. */
static bool     g_test_mode = false;
static uint32_t g_frame = 0;

static uint32_t now_ms(void)
{
    return g_test_mode ? g_frame * 16u : (uint32_t)SDL_GetTicks();
}

/* ---- Partie --------------------------------------------------------------------------- */
static bool new_game(Game *g, SDL_Window *win, SDL_Renderer *ren, int level, uint32_t seed)
{
    const Level *L = &LEVELS[level];
    Board *nb = board_create(L->w, L->h, L->mines, seed);
    if (!nb) return false;

    const Layout old = g->layout;
    board_destroy(g->board);
    g->board = nb;
    g->level = level;
    g->layout = layout_for(nb);
    g->started = g->finished = g->new_record = false;
    g->start_ms = g->final_ms = 0;
    g->hint_active = false;
    g->hint_left = 0.f;
    audio_play(SFX_NEW);

    if (g->layout.win_w != old.win_w || g->layout.win_h != old.win_h) {
        SDL_SetWindowSize(win, g->layout.win_w, g->layout.win_h);
        SDL_SetRenderLogicalPresentation(ren, g->layout.win_w, g->layout.win_h, SDL_LOGICAL_PRESENTATION_LETTERBOX);
        SDL_SetWindowPosition(win, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    }
    return true;
}

/* A appeler apres chaque action : demarre / arrete le chrono, enregistre les records. */
static void after_action(Game *g)
{
    const Board *b = g->board;
    if (b->state != GAME_READY && !g->started) {
        g->started = true;
        g->start_ms = now_ms();
    }
    if (!g->finished && (b->state == GAME_WON || b->state == GAME_LOST)) {
        g->finished = true;
        g->final_ms = now_ms() - g->start_ms;
        if (b->state == GAME_WON) {
            g->new_record = scores_submit(&g->scores, g->level, g->final_ms ? g->final_ms : 1);
            if (g->new_record) scores_save(&g->scores, g->scores_path);
        }
    }
}

static void request_hint(Game *g)
{
    g->hint_x = g->hint_y = -1;
    g->hint_mine = false;
    if (board_hint(g->board, &g->hint_x, &g->hint_y, &g->hint_mine)) {
        g->hint_active = true;
        g->hint_left = 6.f;
        audio_play(SFX_HINT);
    }
}

static void click_cell(Game *g, int x, int y)
{
    const Cell *c = board_cell(g->board, x, y);
    if (!c) return;
    g->hint_active = false;
    if (c->revealed) {
        board_chord(g->board, x, y);
        after_action(g);
        if      (g->board->state == GAME_WON)  audio_play(SFX_WIN);
        else if (g->board->state == GAME_LOST) audio_play(SFX_LOSE);
        else                                   audio_play(SFX_REVEAL);
        return;
    }
    const RevealResult r = board_reveal(g->board, x, y);
    after_action(g);
    if      (g->board->state == GAME_WON)  audio_play(SFX_WIN);
    else if (g->board->state == GAME_LOST) audio_play(SFX_LOSE);
    else if (r != REVEAL_NOOP)             audio_play(SFX_REVEAL);
}

/* ---- Rejeu : --play "r4:4 f0:0 c2:3" (r = reveler, f = drapeau, c = chord) --------------- */
typedef struct { char op; int x, y; } Move;

static int parse_moves(const char *s, Move *out, int max)
{
    int n = 0;
    while (*s && n < max) {
        while (*s == ' ' || *s == ',' || *s == ';') ++s;
        if (!*s) break;
        const char op = *s++;
        int x, y, used = 0;
        if (sscanf(s, "%d:%d%n", &x, &y, &used) != 2) break;
        s += used;
        out[n].op = op; out[n].x = x; out[n].y = y;
        ++n;
    }
    return n;
}

static void play_move(Game *g, const Move *m)
{
    g->hint_active = false;
    if (m->op == 'r') click_cell(g, m->x, m->y);
    else if (m->op == 'f') { board_toggle_flag(g->board, m->x, m->y); audio_play(SFX_FLAG); after_action(g); }
    else if (m->op == 'c') { board_chord(g->board, m->x, m->y); after_action(g); }
}

/* ---- Images : cherche le dossier assets a cote de l'executable, puis en remontant ------------ */
static bool find_assets(char *out, size_t n, const char *forced)
{
    char candidates[4][512];
    int count = 0;
    if (forced) snprintf(candidates[count++], sizeof candidates[0], "%.400s", forced);
    const char *base = SDL_GetBasePath();
    if (base) snprintf(candidates[count++], sizeof candidates[0], "%.400sassets", base);
    snprintf(candidates[count++], sizeof candidates[0], "assets");
    snprintf(candidates[count++], sizeof candidates[0], "../assets");
    for (int i = 0; i < count; ++i) {
        char probe[600];
        snprintf(probe, sizeof probe, "%.500s/atlas.png", candidates[i]);
        if (SDL_GetPathInfo(probe, NULL)) {
            snprintf(out, n, "%.500s", candidates[i]);
            return true;
        }
    }
    return false;
}

/* ---- Utilitaires ------------------------------------------------------------------------- */
static void save_bmp(SDL_Renderer *ren, const char *path)
{
    SDL_Surface *s = SDL_RenderReadPixels(ren, NULL);
    if (!s) return;
    SDL_SaveBMP(s, path);
    SDL_DestroySurface(s);
}

static void print_help(void)
{
    puts("Demineur\n"
         "  --level N       niveau 1 (petit), 2 (facile), 3 (moyen) ou 4 (geant)\n"
         "  --seed N        graine du hasard (meme graine = meme partie)\n"
         "  --scores FICHIER fichier des meilleurs temps (defaut : demineur_scores.dat)\n"
         "  --assets DOSSIER dossier des images (defaut : assets a cote de l'executable)\n"
         "  --play \"r4:4 f0:0\" rejoue des coups au demarrage\n"
         "  --frames N      mode test : N images puis quitte\n"
         "  --shot FICHIER  capture BMP a la derniere image du mode test\n"
         "\n"
         "En jeu : H ou bouton « Indice » pour afficher une case sure.");
}

int main(int argc, char *argv[])
{
    int level = 0, frames = 0;
    uint32_t seed = (uint32_t)time(NULL);
    const char *scores_path = "demineur_scores.dat", *shot = NULL, *play = NULL, *assets_arg = NULL;

    for (int i = 1; i < argc; ++i) {
        const bool has = i + 1 < argc;
        if (!strcmp(argv[i], "--level") && has)       level = atoi(argv[++i]) - 1;
        else if (!strcmp(argv[i], "--seed") && has)   seed = (uint32_t)strtoul(argv[++i], NULL, 10);
        else if (!strcmp(argv[i], "--scores") && has) scores_path = argv[++i];
        else if (!strcmp(argv[i], "--play") && has)   play = argv[++i];
        else if (!strcmp(argv[i], "--assets") && has) assets_arg = argv[++i];
        else if (!strcmp(argv[i], "--frames") && has) frames = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--shot") && has)   shot = argv[++i];
        else { print_help(); return 0; }
    }
    if (level < 0 || level >= SCORE_LEVELS) level = 0;
    g_test_mode = frames > 0;

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        fprintf(stderr, "Erreur SDL : %s\n", SDL_GetError());
        return 1;
    }

    Game g;
    memset(&g, 0, sizeof g);
    g.scores_path = scores_path;
    scores_load(&g.scores, scores_path);
    g.board = board_create(LEVELS[level].w, LEVELS[level].h, LEVELS[level].mines, seed);
    if (!g.board) { SDL_Quit(); return 1; }
    g.level = level;
    g.layout = layout_for(g.board);

    SDL_Window *win = SDL_CreateWindow("Démineur", g.layout.win_w, g.layout.win_h,
                                       SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    SDL_Renderer *ren = win ? SDL_CreateRenderer(win, NULL) : NULL;
    if (!win || !ren) {
        fprintf(stderr, "Erreur fenetre / rendu : %s\n", SDL_GetError());
        board_destroy(g.board);
        if (win) SDL_DestroyWindow(win);
        SDL_Quit();
        return 1;
    }
    SDL_SetRenderLogicalPresentation(ren, g.layout.win_w, g.layout.win_h, SDL_LOGICAL_PRESENTATION_LETTERBOX);
    SDL_SetRenderVSync(ren, 1);

    char assets[512];
    if (!find_assets(assets, sizeof assets, assets_arg)) {
        fprintf(stderr, "Dossier d'images introuvable (assets/atlas.png). Utilisez --assets DOSSIER.\n");
        board_destroy(g.board);
        SDL_DestroyRenderer(ren);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 1;
    }
    g.renderer = renderer_create(ren, assets);
    if (!g.renderer) {
        board_destroy(g.board);
        SDL_DestroyRenderer(ren);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 1;
    }
    /* Le son est un plus : s'il n'est pas disponible, le jeu reste jouable. */
    if (!audio_init()) fprintf(stderr, "Son indisponible : %s (le jeu continue sans audio)\n", SDL_GetError());

    Move moves[4096];
    uint64_t last_ns = SDL_GetTicksNS();
    const int nmoves = play ? parse_moves(play, moves, 4096) : 0;

    bool running = true;
    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT) {
                running = false;
            } else if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
                const SDL_Keycode k = e.key.key;
                if (k == SDLK_ESCAPE) running = false;
                else if (k == SDLK_R || k == SDLK_SPACE) new_game(&g, win, ren, g.level, (uint32_t)SDL_GetTicks() ^ (uint32_t)time(NULL));
                else if (k >= SDLK_1 && k <= SDLK_1 + SCORE_LEVELS - 1) new_game(&g, win, ren, (int)(k - SDLK_1), (uint32_t)SDL_GetTicks() ^ (uint32_t)time(NULL));
                else if (k == SDLK_H) request_hint(&g);
                else if (k == SDLK_F) {
                    float mx, my, lx, ly;
                    int cx, cy;
                    SDL_GetMouseState(&mx, &my);
                    SDL_RenderCoordinatesFromWindow(ren, mx, my, &lx, &ly);
                    if (render_cell_at(&g.layout, g.board, lx, ly, &cx, &cy)) {
                        const bool added = board_toggle_flag(g.board, cx, cy);
                        audio_play(added ? SFX_FLAG : SFX_UNFLAG);
                        g.hint_active = false;
                    }
                    after_action(&g);
                }
            } else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                SDL_ConvertEventToRenderCoordinates(ren, &e);
                const float mx = e.button.x, my = e.button.y;
                int cx, cy;
                const int chip = render_level_at(&g.layout, mx, my);
                if (e.button.button == SDL_BUTTON_LEFT && chip >= 0) {
                    new_game(&g, win, ren, chip, (uint32_t)SDL_GetTicks() ^ (uint32_t)time(NULL));
                } else if (e.button.button == SDL_BUTTON_LEFT && render_face_hit(&g.layout, mx, my)) {
                    new_game(&g, win, ren, g.level, (uint32_t)SDL_GetTicks() ^ (uint32_t)time(NULL));
                } else if (e.button.button == SDL_BUTTON_LEFT && render_hint_hit(&g.layout, mx, my)) {
                    request_hint(&g);
                } else if (render_cell_at(&g.layout, g.board, mx, my, &cx, &cy)) {
                    if (e.button.button == SDL_BUTTON_LEFT)        click_cell(&g, cx, cy);
                    else if (e.button.button == SDL_BUTTON_RIGHT) {
                        const bool added = board_toggle_flag(g.board, cx, cy);
                        audio_play(added ? SFX_FLAG : SFX_UNFLAG);
                        g.hint_active = false;
                        after_action(&g);
                    }
                    else if (e.button.button == SDL_BUTTON_MIDDLE) { board_chord(g.board, cx, cy); after_action(&g); }
                }
            }
        }

        if (g_frame < (uint32_t)nmoves) play_move(&g, &moves[g_frame]);

        /* Etat de l'interface */
        UiState ui;
        memset(&ui, 0, sizeof ui);
        ui.level = g.level;
        ui.level_names = LEVEL_NAMES;
        ui.hover_chip = -1;
        ui.best_ms = g.scores.best_ms[g.level];
        ui.new_record = g.new_record;
        ui.elapsed_ms = g.finished ? g.final_ms : (g.started ? now_ms() - g.start_ms : 0);
        ui.hint_active = g.hint_active;
        ui.hint_x = g.hint_x;
        ui.hint_y = g.hint_y;
        ui.hint_mine = g.hint_mine;
        ui.hover_x = ui.hover_y = -1;
        {
            float mx, my, lx, ly;
            int cx, cy;
            const SDL_MouseButtonFlags buttons = SDL_GetMouseState(&mx, &my);
            SDL_RenderCoordinatesFromWindow(ren, mx, my, &lx, &ly);
            ui.hover_chip = render_level_at(&g.layout, lx, ly);
            ui.hover_face = render_face_hit(&g.layout, lx, ly);
            ui.hover_hint = render_hint_hit(&g.layout, lx, ly);
            if (render_cell_at(&g.layout, g.board, lx, ly, &cx, &cy)) {
                ui.hover_x = cx;
                ui.hover_y = cy;
                const Cell *c = board_cell(g.board, cx, cy);
                ui.pressing = (buttons & SDL_BUTTON_LMASK) && c && !c->revealed && !c->flagged &&
                              g.board->state != GAME_WON && g.board->state != GAME_LOST;
            }
        }

        float dt = 0.016f;
        if (!g_test_mode) {
            const uint64_t now_ns = SDL_GetTicksNS();
            dt = (float)(now_ns - last_ns) * 1e-9f;
            last_ns = now_ns;
            if (dt > 0.1f) dt = 0.1f;
        }
        if (g.hint_active) {
            g.hint_left -= dt;
            if (g.hint_left <= 0.f) g.hint_active = false;
        }
        render_game(g.renderer, g.board, &ui, &g.layout, dt);

        ++g_frame;
        if (g_test_mode && g_frame >= (uint32_t)frames) {
            if (shot) save_bmp(ren, shot);
            running = false;
        }
        SDL_RenderPresent(ren);
    }

    renderer_destroy(g.renderer);
    audio_quit();
    board_destroy(g.board);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
