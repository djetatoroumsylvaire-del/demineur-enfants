/* ============================================================================
 *  board.h : logique du Demineur (aucune dependance graphique)
 *
 *  - grille allouee dynamiquement (malloc / calloc / free)
 *  - les mines sont placees APRES le premier clic : on ne perd jamais au premier coup
 *  - propagation des cases vides par recursivite
 *  - drapeaux, "chord" (clic sur un chiffre dont les drapeaux sont corrects)
 *  - generateur pseudo-aleatoire integre : meme graine = meme partie, sur tous
 *    les systemes (rand() n'est pas portable)
 * ========================================================================== */
#ifndef BOARD_H
#define BOARD_H

#include <stdbool.h>
#include <stdint.h>

/* La propagation est recursive : on borne la taille pour borner la pile. */
#define BOARD_MAX_W 40
#define BOARD_MAX_H 30

typedef struct {
    bool    mine;
    bool    revealed;
    bool    flagged;
    uint8_t adjacent;          /* nombre de mines dans les 8 cases voisines */
} Cell;

typedef enum { GAME_READY, GAME_PLAYING, GAME_WON, GAME_LOST } GameState;
typedef enum { REVEAL_NOOP, REVEAL_OK, REVEAL_MINE, REVEAL_WIN } RevealResult;

typedef struct {
    int       width, height, mines;
    Cell     *cells;           /* width * height cases, ligne par ligne */
    GameState state;
    int       revealed_count;  /* cases sans mine deja decouvertes */
    int       flag_count;
    int       exploded;        /* index de la mine declenchee, -1 sinon */
    uint32_t  rng;
} Board;

/* Cree une grille ; renvoie NULL si les parametres sont invalides ou si la
 * memoire manque. 1 <= mines <= largeur * hauteur - 1. */
Board *board_create(int width, int height, int mines, uint32_t seed);

/* Construit une grille a partir d'un plan ('*' = mine, '.' = vide).
 * Utile pour les tests et pour de futurs niveaux fixes. Etat : GAME_PLAYING. */
Board *board_from_layout(const char *const *rows, int height);

void board_destroy(Board *b);

/* Nouvelle partie dans la meme grille (pas de reallocation). */
void board_reset(Board *b, uint32_t seed);

RevealResult board_reveal(Board *b, int x, int y);
bool         board_toggle_flag(Board *b, int x, int y);   /* vrai si change */
/* Nombre de cases effectivement cliquees (la propagation peut en decouvrir d'autres). */
int          board_chord(Board *b, int x, int y);

const Cell *board_cell(const Board *b, int x, int y);     /* NULL hors grille */
int         board_mines_left(const Board *b);            /* mines - drapeaux */

/* Indice (pour les enfants) : cherche une case sure a decouvrir.
 *  1. un chiffre deja decouvert dont les drapeaux completaient le nombre :
 *     ses autres voisines cachees sont sures        -> *is_mine = false
 *  2. un chiffre dont toutes les cases cachees restantes sont forcement des
 *     mines                                          -> *is_mine = true (poser un drapeau)
 *  3. sinon : une case cachee sans mine, pres des zones deja ouvertes.
 * Renvoie false si la partie est finie ou s'il n'y a plus rien a montrer. */
bool board_hint(const Board *b, int *hx, int *hy, bool *is_mine);

#endif /* BOARD_H */
