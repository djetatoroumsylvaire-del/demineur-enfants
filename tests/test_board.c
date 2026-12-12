/* test_board.c : tests de la logique du jeu (sans SDL).
 * Lancés par `ctest` ; chaque test qui échoue affiche où et s'arrête. */
#include "board.h"

#include <stdio.h>
#include <stdlib.h>

static int failures = 0;

#define CHECK(cond)                                                        \
    do {                                                                   \
        if (!(cond)) {                                                     \
            fprintf(stderr, "ECHEC %s:%d : %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

static int count_mines(const Board *b)
{
    int n = 0;
    for (int i = 0; i < b->width * b->height; ++i)
        if (b->cells[i].mine) ++n;
    return n;
}

static void test_creation(void)
{
    CHECK(board_create(0, 9, 10, 1) == NULL);
    CHECK(board_create(9, 9, 0, 1) == NULL);
    CHECK(board_create(9, 9, 81, 1) == NULL);

    Board *b = board_create(9, 9, 10, 42);
    CHECK(b != NULL);
    CHECK(b->state == GAME_READY);
    board_destroy(b);
}

static void test_first_click_safe(void)
{
    /* Le premier clic ne peut jamais être une mine, et son carré 3x3 non plus
     * (le placement évite tout le carré quand la grille est assez grande). */
    for (uint32_t seed = 1; seed <= 50; ++seed) {
        Board *b = board_create(9, 9, 10, seed);
        CHECK(b != NULL);
        const RevealResult r = board_reveal(b, 4, 4);
        CHECK(r == REVEAL_OK);
        CHECK(b->state == GAME_PLAYING);
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
                CHECK(!board_cell(b, 4 + dx, 4 + dy)->mine);
        CHECK(count_mines(b) == 10);
        board_destroy(b);
    }
}

static void test_flood_and_flag(void)
{
    Board *b = board_create(9, 9, 10, 7);
    board_reveal(b, 4, 4);
    CHECK(b->state == GAME_PLAYING);

    const int before = b->revealed_count;
    CHECK(before >= 9);                    /* un zéro ouvre au moins le 3x3 */

    /* Drapeau : pose, retrait, repos. */
    CHECK(board_toggle_flag(b, 0, 0));
    CHECK(b->cells[0].flagged);
    CHECK(board_mines_left(b) == 10 - 1);
    CHECK(board_toggle_flag(b, 0, 0));     /* retrait possible */
    CHECK(!b->cells[0].flagged);
    CHECK(board_toggle_flag(b, 0, 0));
    /* Pas de drapeau ni de clic sur une case ouverte. */
    CHECK(!board_toggle_flag(b, 4, 4));
    CHECK(board_reveal(b, 4, 4) == REVEAL_NOOP);
    board_destroy(b);
}

static void test_hint_rules(void)
{
    int hx = -1, hy = -1;
    bool mine = false;

    /* Regle 3 : avant toute ouverture, l'indice propose une case sure. */
    static const char *const rows_a[3] = {"*..",
                                          "...",
                                          "..."};
    Board *b = board_from_layout(rows_a, 3);
    CHECK(b != NULL);
    CHECK(board_hint(b, &hx, &hy, &mine));
    CHECK(!mine);
    CHECK(!b->cells[hy * 3 + hx].mine);
    board_destroy(b);

    /* Regle 2 : un chiffre dont la seule voisine cachee est une mine ->
     * l'indice demande un drapeau dessus.  Grille 4x3, mine en (1,0). */
    static const char *const rows_b[3] = {".*..",
                                          "....",
                                          "...."};
    b = board_from_layout(rows_b, 3);
    CHECK(b != NULL);
    CHECK(board_reveal(b, 3, 0) == REVEAL_OK);      /* la propagation ouvre (2,0) : chiffre 1 */
    hx = hy = -1;
    CHECK(board_hint(b, &hx, &hy, &mine));
    CHECK(mine);
    CHECK(hx == 1 && hy == 0);

    /* Une fois la mine drapelee, l'indice passe a une case sure (regle 3). */
    CHECK(board_toggle_flag(b, 1, 0));
    hx = hy = -1;
    CHECK(board_hint(b, &hx, &hy, &mine));
    CHECK(!mine);
    CHECK(!b->cells[hy * 4 + hx].mine);
    board_destroy(b);

    /* Regle 1 : toutes les mines d'un chiffre sont drapelees ->
     * ses autres voisines sont sures.  Mines en (0,0) et (2,2). */
    static const char *const rows_c[3] = {"*..",
                                          "...",
                                          "..*"};
    b = board_from_layout(rows_c, 3);
    CHECK(b != NULL);
    CHECK(board_reveal(b, 1, 1) == REVEAL_OK);
    CHECK(b->cells[4].adjacent == 2);
    CHECK(board_toggle_flag(b, 0, 0));
    CHECK(board_toggle_flag(b, 2, 2));
    hx = hy = -1;
    CHECK(board_hint(b, &hx, &hy, &mine));
    CHECK(!mine);
    CHECK(!b->cells[hy * 3 + hx].mine);

    /* Partie finie : plus d'indice. */
    CHECK(board_reveal(b, 2, 1) == REVEAL_OK);
    CHECK(board_reveal(b, 2, 0) == REVEAL_OK);
    CHECK(board_reveal(b, 0, 2) == REVEAL_WIN);
    CHECK(b->state == GAME_WON);
    CHECK(!board_hint(b, &hx, &hy, &mine));
    board_destroy(b);
}

static void test_win(void)
{
    static const char *const rows[3] = {"..*",
                                        "...",
                                        "*.."};
    Board *b = board_from_layout(rows, 3);
    CHECK(b != NULL);
    CHECK(board_reveal(b, 0, 0) == REVEAL_OK);   /* ouvre aussi (1,0), (0,1), (1,1) */
    CHECK(board_reveal(b, 2, 2) == REVEAL_WIN);  /* ouvre (2,1) et (1,2) : plus rien de sûr */
    CHECK(b->state == GAME_WON);
    CHECK(b->flag_count == 2);             /* les mines se drapealent toutes seules */
    CHECK(board_mines_left(b) == 0);
    board_destroy(b);
}

static void test_lose_and_reset(void)
{
    static const char *const rows[3] = {"*..",
                                        "...",
                                        "..."};
    Board *b = board_from_layout(rows, 3);
    CHECK(b != NULL);
    CHECK(board_reveal(b, 0, 0) == REVEAL_MINE);
    CHECK(b->state == GAME_LOST);
    CHECK(b->exploded == 0);

    board_reset(b, 5);
    CHECK(b->state == GAME_READY);
    CHECK(b->revealed_count == 0);
    CHECK(!b->cells[0].mine);
    board_destroy(b);
}

int main(void)
{
    test_creation();
    test_first_click_safe();
    test_flood_and_flag();
    test_hint_rules();
    test_win();
    test_lose_and_reset();

    if (failures) {
        fprintf(stderr, "%d echec(s)\n", failures);
        return 1;
    }
    puts("Tous les tests de la logique sont verts.");
    return 0;
}
