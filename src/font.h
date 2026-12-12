/* font.h : police bitmap (image PNG + table des largeurs), accents francais inclus.
 * Les lettres sont blanches dans l'image : la couleur est appliquee a l'affichage. */
#ifndef FONT_H
#define FONT_H

#include <SDL3/SDL.h>
#include <stdbool.h>

typedef struct {
    SDL_Texture *tex;
    int cell_w, cell_h, cols, first, count, baseline, pad, em;
    int widths[256];
} Font;

/* Charge <dir>/<name>.png et <dir>/<name>.tbl. */
bool  font_load(Font *f, SDL_Renderer *r, const char *dir, const char *name);
void  font_free(Font *f);

/* Largeur du texte UTF-8 (Latin-1) pour une taille en pixels. */
float font_width(const Font *f, const char *utf8, float size);

/* Dessine le texte : (x, baseline_y) = debut de la ligne de base. */
void  font_draw(SDL_Renderer *r, const Font *f, float x, float baseline_y, float size,
                const char *utf8, int red, int green, int blue, int alpha);

#endif /* FONT_H */
