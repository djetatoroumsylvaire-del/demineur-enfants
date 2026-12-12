/* audio.h : petits effets sonores synthetises (aucun fichier son, aucune
 * bibliotheque supplementaire). Si le son est indisponible, tout est sans effet
 * et le jeu fonctionne pareil. */
#ifndef AUDIO_H
#define AUDIO_H

#include <stdbool.h>

typedef enum {
    SFX_REVEAL,     /* une case ouverte : petit « pop » */
    SFX_FLAG,       /* drapeau pose */
    SFX_UNFLAG,     /* drapeau enleve */
    SFX_WIN,        /* partie gagnee : petites notes joyeuses */
    SFX_LOSE,       /* partie perdue : note descendante */
    SFX_HINT,       /* indice demande : « ding-dong » */
    SFX_NEW         /* nouvelle partie */
} Sfx;

bool audio_init(void);
void audio_play(Sfx s);
void audio_quit(void);

#endif /* AUDIO_H */
