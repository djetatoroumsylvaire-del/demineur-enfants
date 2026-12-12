/* render.h : affichage SDL3 a base d'images (sprites, fond, polices bitmap).
 * Aucune regle de jeu ici : on lit le Board et on dessine. */
#ifndef RENDER_H
#define RENDER_H

#include <SDL3/SDL.h>
#include <stdbool.h>
#include <stdint.h>

#include "board.h"
#include "scores.h"

typedef struct Renderer Renderer;

typedef struct {
    int win_w, win_h;          /* taille logique de la fenetre */
    int origin_x, origin_y;    /* coin haut-gauche de la grille */
    int grid_w, grid_h;
    int cell;                  /* taille d'une case : grande pour les petits niveaux */
} Layout;

typedef struct {
    int         level;
    const char *const *level_names;   /* SCORE_LEVELS noms (UTF-8) */
    uint32_t    elapsed_ms;
    uint32_t    best_ms;              /* 0 = pas de record */
    bool        new_record;
    int         hover_x, hover_y;     /* case sous la souris, -1 si aucune */
    int         hover_chip;           /* bouton de niveau survole, -1 si aucun */
    bool        hover_face;
    bool        hover_hint;           /* bouton « Indice » survole */
    bool        pressing;             /* bouton gauche enfonce sur une case cachee */
    bool        hint_active;          /* indice a surligner */
    int         hint_x, hint_y;
    bool        hint_mine;            /* vrai : il faut poser un drapeau ici */
} UiState;

/* Charge les images depuis asset_dir ; NULL (avec message) si un fichier manque. */
Renderer *renderer_create(SDL_Renderer *sdl, const char *asset_dir);
void      renderer_destroy(Renderer *r);

Layout layout_for(const Board *b);
bool   render_cell_at(const Layout *l, const Board *b, float px, float py, int *cx, int *cy);
bool   render_face_hit(const Layout *l, float px, float py);
int    render_level_at(const Layout *l, float px, float py);   /* 0..SCORE_LEVELS-1 ou -1 */
bool   render_hint_hit(const Layout *l, float px, float py);   /* bouton « Indice » */

/* dt : secondes ecoulees depuis l'image precedente (animations). */
void render_game(Renderer *r, const Board *b, const UiState *ui, const Layout *l, float dt);

#endif /* RENDER_H */
