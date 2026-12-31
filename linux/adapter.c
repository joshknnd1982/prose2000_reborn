/* SPDX-License-Identifier: MIT
 * adapter.c: Prose 2000 for the shared Speech Dispatcher module (sd_engine.c).
 * This licence covers the files in linux/ only, not the engine. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "prose.h"
#include "sd_engine.h"

const char *const sdm_name = "prose2000";
const int sdm_charset = SDM_ASCII;
const int sdm_max_chunk = 400;
const int sdm_gap_ms = 0;
const int sdm_cut_at_marks = 1;
const char *const sdm_names = "*_~^|\\`";
const int sdm_has_pitch = 1;
const int sdm_has_range = 0;
static prose_h h34, h11;

const SdmVoice *sdm_voices(int *n)
{
    static const SdmVoice v[] = { { "Prose 2000 Voice 1", "en-US", "none", 'm' },
                                  { "Prose 2000 Voice 2", "en-US", "none", 'm' },
                                  { "Prose 2000 Voice 3", "en-US", "none", 'm' },
                                  { "Prose 2000 v1.1", "en-US", "none", 'm' } };
    *n = 4;
    return v;
}
static const char *const kinds[] = { "flow", "derivative" };
static char wave_file[SDM_FILE];
enum { O_WHISPER, O_WORDS, O_FAST, O_PUNCT, O_RAW, O_KIND, O_WAVE };
SdmOption sdm_options[] = {
    SDM_YES_NO("Whisper", "whether the voice whispers", 0),
    SDM_YES_NO("WordMode", "whether text is read as a list of words", 0),
    SDM_NUMBER("FastRead", "the board's own fast reading; version 3.4.1 only", 0, 9, 0),
    SDM_YES_NO("SpeakPunctuation", "whether the board names punctuation by itself; version 3.4.1 only", 0),
    SDM_YES_NO("EmbeddedCommands", "whether the board's own commands in a text, written \\e[ and so on, are obeyed", 0),
    SDM_WORDS("GlottalWaveKind", "what the file of GlottalWave holds", kinds, 1, 0),
    SDM_NAMED_FILE("GlottalWave", "one period of a sound of the vocal folds, a WAV file of 16 bits, one channel and 10000 hertz", wave_file),
    SDM_END };
#define OPT(o) (sdm_options[o].value)
int sdm_rate(void) { return PROSE_SAMPLE_RATE; }
int sdm_open(const char *dir, char *err, int size)
{
    int rc = prose_open(&h34, PROSE_V341);
    (void)dir;
    if (rc >= 0) rc = prose_open(&h11, PROSE_V11);
    if (rc < 0) snprintf(err, (size_t)size, "Prose 2000 did not start: %s", prose_error_string(rc));
    return rc < 0 ? -1 : 0;
}

/* The sound is passed on as it comes. The board says nothing about where in the
 * text it is, so marks are placed in a sentence once its length is known. */
typedef struct { int16_t *pcm; size_t n, cap; int keep, volume; } Sound;
static int PROSE_CALL sound(prose_h h, const int16_t *pcm, size_t count, uint32_t at, void *user)
{
    Sound *s = (Sound *)user;
    size_t i;
    (void)h; (void)at;
    if (s->n + count > s->cap) {
        int16_t *q = (int16_t *)realloc(s->pcm, (s->cap = (s->n + count) * 2) * sizeof *q);
        if (!q) return 1;
        s->pcm = q;
    }
    for (i = 0; i < count; i++) s->pcm[s->n + i] = (int16_t)(pcm[i] * s->volume / 100);
    if (s->keep) { s->n += count; return sdm_out(NULL, NULL, 0, -1); }
    return sdm_out(NULL, s->pcm, (int)count, -1);
}
void sdm_configure(void)
{
    prose_h b[2];
    int i, rc;
    b[0] = h34; b[1] = h11;
    for (i = 0; i < 2; i++) {
        prose_set_word_mode(b[i], OPT(O_WORDS));
        rc = *wave_file ? prose_load_glottal_wave(b[i], wave_file, OPT(O_KIND) ? PROSE_GLOTTAL_DERIVATIVE : PROSE_GLOTTAL_FLOW) : -1;
        if (*wave_file && rc < 0) fprintf(stderr, "sd_prose2000: %s: %s\n", wave_file, prose_error_string(rc));
        prose_use_custom_glottal(b[i], rc >= 0);
    }
    prose_set_fast_read(h34, OPT(O_FAST));
    prose_set_speak_punctuation(h34, OPT(O_PUNCT));
}
int sdm_speak(const char *text, const SdmParams *p, const int *offs, const int *ids, int n)
{
    prose_h h = p->voice == 3 ? h11 : h34;
    int own = p->voice == 3 ? 160 : 150, f, rc;
    char *t, *c, *o;
    Sound s;
    memset(&s, 0, sizeof s);
    for (; n && (size_t)offs[0] <= strspn(text, " "); offs++, ids++, n--) sdm_out(NULL, NULL, 0, ids[0]);
    s.keep = n > 0;
    s.volume = p->volume;
    if (p->voice < 3) prose_set_voice(h, p->voice);
    prose_set_rate(h, p->rate <= 50 ? 50 + (own - 50) * p->rate / 50 : own + (250 - own) * (p->rate - 50) / 50);
    /* 50..200, with the board's own 85 (v1.1: 75) in the middle; 0 would whisper */
    f = p->voice == 3 ? 75 : 85;
    prose_set_pitch(h, p->pitch <= 50 ? 50 + (f - 50) * p->pitch / 50 : f + (200 - f) * (p->pitch - 50) / 50);
    if (OPT(O_WHISPER)) prose_set_pitch(h, 0);
    t = strdup(text);
    if (!t) return -1;
    if (OPT(O_RAW)) for (c = o = t; (*o = *c); o++) { if (!strncmp(c, "\\e[", 3)) { *o = 27; c += 2; } else c++; }
    rc = (int)prose_speak_to_buffer(h, t, NULL, 0, sound, &s);
    free(t);
    if (rc >= 0 && s.keep) sdm_out_spread(s.pcm, (long)s.n, (int)strlen(text), offs, ids, n);
    free(s.pcm);
    return rc < 0 ? rc : 0;
}
void sdm_abort(void) { if (h34) prose_stop(h34); if (h11) prose_stop(h11); }
