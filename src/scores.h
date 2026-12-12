/* scores.h : meilleurs temps par niveau, sauvegardes dans un petit fichier binaire */
#ifndef SCORES_H
#define SCORES_H

#include <stdbool.h>
#include <stdint.h>

#define SCORE_LEVELS 4

typedef struct {
    uint32_t best_ms[SCORE_LEVELS];   /* 0 = pas encore de record */
} Scores;

void scores_init(Scores *s);
bool scores_load(Scores *s, const char *path);          /* faux si absent ou corrompu (s remis a zero) */
bool scores_save(const Scores *s, const char *path);
bool scores_submit(Scores *s, int level, uint32_t ms);  /* vrai si nouveau record */

#endif /* SCORES_H */
