#include "scores.h"

#include <stdio.h>
#include <string.h>

#define SCORES_MAGIC 0x314E4D44u   /* "DMN1" */

void scores_init(Scores *s)
{
    memset(s, 0, sizeof *s);
}

bool scores_load(Scores *s, const char *path)
{
    scores_init(s);
    FILE *f = fopen(path, "rb");
    if (!f) return false;

    uint32_t magic = 0;
    uint32_t values[SCORE_LEVELS];
    const bool ok = fread(&magic, sizeof magic, 1, f) == 1 && magic == SCORES_MAGIC &&
                    fread(values, sizeof values[0], SCORE_LEVELS, f) == SCORE_LEVELS;
    fclose(f);
    if (!ok) return false;
    memcpy(s->best_ms, values, sizeof values);
    return true;
}

bool scores_save(const Scores *s, const char *path)
{
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    const uint32_t magic = SCORES_MAGIC;
    const bool ok = fwrite(&magic, sizeof magic, 1, f) == 1 &&
                    fwrite(s->best_ms, sizeof s->best_ms[0], SCORE_LEVELS, f) == SCORE_LEVELS;
    return fclose(f) == 0 && ok;
}

bool scores_submit(Scores *s, int level, uint32_t ms)
{
    if (level < 0 || level >= SCORE_LEVELS || ms == 0) return false;
    if (s->best_ms[level] != 0 && ms >= s->best_ms[level]) return false;
    s->best_ms[level] = ms;
    return true;
}
