#include "font.h"

#include <math.h>
#include <stdio.h>

/* Decode un caractere UTF-8 (ASCII et 2 octets : tout le Latin-1). Autre : '?'. */
static int next_codepoint(const char **s)
{
    const unsigned char *p = (const unsigned char *)*s;
    if (p[0] < 0x80) {
        *s += 1;
        return p[0];
    }
    if ((p[0] & 0xE0) == 0xC0 && (p[1] & 0xC0) == 0x80) {
        *s += 2;
        return ((p[0] & 0x1F) << 6) | (p[1] & 0x3F);
    }
    *s += 1;
    return '?';
}

static int glyph_index(const Font *f, int cp)
{
    if (cp < f->first || cp >= f->first + f->count) cp = '?';
    return cp - f->first;
}

bool font_load(Font *f, SDL_Renderer *r, const char *dir, const char *name)
{
    char path[512];
    f->tex = NULL;

    snprintf(path, sizeof path, "%s/%s.tbl", dir, name);
    FILE *fp = fopen(path, "r");
    if (!fp) {
        fprintf(stderr, "Fichier introuvable : %s\n", path);
        return false;
    }
    bool ok = fscanf(fp, "%d %d %d %d %d %d %d %d", &f->cell_w, &f->cell_h, &f->cols, &f->first,
                     &f->count, &f->baseline, &f->pad, &f->em) == 8 &&
              f->count > 0 && f->count <= 256;
    for (int i = 0; ok && i < f->count; ++i) ok = fscanf(fp, "%d", &f->widths[i]) == 1;
    fclose(fp);
    if (!ok) {
        fprintf(stderr, "Table de police invalide : %s\n", path);
        return false;
    }

    snprintf(path, sizeof path, "%s/%s.png", dir, name);
    SDL_Surface *s = SDL_LoadPNG(path);
    if (!s) {
        fprintf(stderr, "Impossible de charger %s : %s\n", path, SDL_GetError());
        return false;
    }
    f->tex = SDL_CreateTextureFromSurface(r, s);
    SDL_DestroySurface(s);
    if (!f->tex) return false;
    SDL_SetTextureScaleMode(f->tex, SDL_SCALEMODE_LINEAR);
    return true;
}

void font_free(Font *f)
{
    if (f->tex) SDL_DestroyTexture(f->tex);
    f->tex = NULL;
}

float font_width(const Font *f, const char *utf8, float size)
{
    const float sc = size / (float)f->em;
    float w = 0.f;
    while (*utf8) w += (float)f->widths[glyph_index(f, next_codepoint(&utf8))] * sc;
    return w;
}

void font_draw(SDL_Renderer *r, const Font *f, float x, float baseline_y, float size,
               const char *utf8, int red, int green, int blue, int alpha)
{
    const float sc = size / (float)f->em;
    const float y = floorf(baseline_y - (float)f->baseline * sc + 0.5f);
    x = floorf(x + 0.5f);
    SDL_SetTextureColorMod(f->tex, (Uint8)red, (Uint8)green, (Uint8)blue);
    SDL_SetTextureAlphaMod(f->tex, (Uint8)alpha);
    while (*utf8) {
        const int i = glyph_index(f, next_codepoint(&utf8));
        const SDL_FRect src = {(float)((i % f->cols) * f->cell_w), (float)((i / f->cols) * f->cell_h),
                               (float)f->cell_w, (float)f->cell_h};
        const SDL_FRect dst = {x - (float)f->pad * sc, y, (float)f->cell_w * sc, (float)f->cell_h * sc};
        SDL_RenderTexture(r, f->tex, &src, &dst);
        x += (float)f->widths[i] * sc;
    }
}
