#include "audio.h"

#include <SDL3/SDL.h>

#include <math.h>
#include <stdint.h>

/* Tout est synthetise a la volee : chaque effet est une suite de notes
 * (frequence de depart, frequence d'arrivee, duree) envoyees dans le flux audio.
 * SDL convertit seul le format vers la carte son. */

#define SAMPLE_RATE 48000

typedef struct { float f0, f1, ms; } Note;

static const Note NOTES_REVEAL[] = {{660.f, 880.f, 70.f}};
static const Note NOTES_FLAG[]   = {{520.f, 980.f, 80.f}};
static const Note NOTES_UNFLAG[] = {{800.f, 500.f, 70.f}};
static const Note NOTES_WIN[]    = {{523.f, 523.f, 110.f}, {659.f, 659.f, 110.f},
                                    {784.f, 784.f, 110.f}, {1047.f, 1047.f, 220.f}};
static const Note NOTES_LOSE[]   = {{420.f, 160.f, 480.f}};
static const Note NOTES_HINT[]   = {{784.f, 784.f, 100.f}, {988.f, 988.f, 160.f}};
static const Note NOTES_NEW[]    = {{440.f, 660.f, 90.f}};

static SDL_AudioStream *g_stream = NULL;

bool audio_init(void)
{
    if (g_stream) return true;
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) return false;
    const SDL_AudioSpec spec = {SDL_AUDIO_F32, 1, SAMPLE_RATE};
    g_stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, NULL, NULL);
    if (!g_stream) {
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return false;
    }
    SDL_ResumeAudioStreamDevice(g_stream);
    return true;
}

void audio_quit(void)
{
    if (!g_stream) return;
    SDL_DestroyAudioStream(g_stream);
    g_stream = NULL;
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

/* Une note : sinus avec legeremento d'attaque/fin pour eviter les clics. */
static void synth_note(float *out, int n, float f0, float f1, float volume)
{
    float phase = 0.f;
    for (int i = 0; i < n; ++i) {
        const float t = (float)i / (float)n;
        const float f = f0 + (f1 - f0) * t;
        phase += 2.f * 3.14159265f * f / (float)SAMPLE_RATE;
        const float attack = fminf(1.f, (float)i / (0.008f * SAMPLE_RATE));
        const float release = fminf(1.f, (float)(n - 1 - i) / (0.02f * SAMPLE_RATE));
        out[i] += sinf(phase) * volume * attack * release;
    }
}

void audio_play(Sfx s)
{
    if (!g_stream) return;

    const Note *notes = NULL;
    int n_notes = 0;
    float volume = 0.22f;
    switch (s) {
    case SFX_REVEAL: notes = NOTES_REVEAL; n_notes = 1; break;
    case SFX_FLAG:   notes = NOTES_FLAG;   n_notes = 1; break;
    case SFX_UNFLAG: notes = NOTES_UNFLAG; n_notes = 1; break;
    case SFX_WIN:    notes = NOTES_WIN;    n_notes = 4; volume = 0.18f; break;
    case SFX_LOSE:   notes = NOTES_LOSE;   n_notes = 1; volume = 0.25f; break;
    case SFX_HINT:   notes = NOTES_HINT;   n_notes = 2; break;
    case SFX_NEW:    notes = NOTES_NEW;    n_notes = 1; break;
    default: return;
    }

    /* Les notes s'enchainent : on compte d'abord la duree totale. */
    int total = 0;
    for (int i = 0; i < n_notes; ++i)
        total += (int)(notes[i].ms * 0.001f * SAMPLE_RATE);
    if (total <= 0) return;

    float buf[SAMPLE_RATE];                    /* au plus 1 s de son */
    if (total > (int)(sizeof buf / sizeof buf[0])) total = (int)(sizeof buf / sizeof buf[0]);
    SDL_memset(buf, 0, sizeof(float) * (size_t)total);

    int offset = 0;
    for (int i = 0; i < n_notes; ++i) {
        int n = (int)(notes[i].ms * 0.001f * SAMPLE_RATE);
        if (offset + n > total) n = total - offset;
        if (n <= 0) break;
        synth_note(buf + offset, n, notes[i].f0, notes[i].f1, volume);
        offset += n;
    }
    SDL_PutAudioStreamData(g_stream, buf, (int)sizeof(float) * total);
}
