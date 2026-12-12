/* Genere par tools/make_assets.py : ne pas modifier a la main. */
#ifndef ATLAS_H
#define ATLAS_H

/* Les sprites sont dessines en 2x : on les affiche a la moitie de leur taille. */
#define SPRITE_SCALE 0.5f

#define SPR_HIDDEN 0, 0, 64, 64
#define SPR_HOVER 64, 0, 64, 64
#define SPR_PRESSED 128, 0, 64, 64
#define SPR_REVEALED 192, 0, 64, 64
#define SPR_BOOM 256, 0, 64, 64
#define SPR_MINE 320, 0, 64, 64
#define SPR_FLAG 384, 0, 64, 64
#define SPR_WRONG 448, 0, 64, 64
#define SPR_FACE_NORMAL 0, 64, 96, 96
#define SPR_FACE_OOH 96, 64, 96, 96
#define SPR_FACE_WIN 192, 64, 96, 96
#define SPR_FACE_LOST 288, 64, 96, 96
#define SPR_PANEL 0, 160, 96, 96
#define SPR_INSET 96, 160, 96, 96
#define SPR_PILL 192, 160, 96, 64
#define SPR_CLOCK 296, 160, 64, 64
#define SPR_GLOW 368, 160, 96, 96

/* Coins fixes des decoupes en 9 morceaux (pixels de l'atlas) */
#define SLICE_PANEL 26
#define SLICE_INSET 24
#define SLICE_PILL 32

#endif /* ATLAS_H */
