/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 *  Copyright (c) 2026 Krzysztof Myszkowski SP2KMO
 *  Part of OpenX6100 (github.com/OpenX6100)
 *
 *  vosk_test - OpenVoiceCommand: can the X6100 recognise spoken commands with Vosk?
 *
 *  Measures, on the radio itself: model load time and memory, decoding
 *  speed (real-time factor) and what is recognised, from recordings
 *  made with the radio's own voice-message recorder (the MP3 files in /mnt/msg),
 *  WAV files, or raw 16 kHz mono S16LE on stdin ("-").
 *
 *    vosk_test MODEL_DIR GRAMMAR|none FILE...
 *
 *  GRAMMAR is a text file, one phrase per line ('#' starts a comment):
 *  the recogniser then only chooses among those words, which is how a
 *  command set is meant to run. "none" lets it hear free speech.
 */

#define _GNU_SOURCE
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/resource.h>

#define MINIMP3_IMPLEMENTATION
#include "minimp3_ex.h"

#include "vosk_api.h"

#define RATE    16000

static double now_s(void)
{
    struct timespec t;

    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec * 1e-9;
}

static double cpu_s(void)
{
    struct rusage u;

    getrusage(RUSAGE_SELF, &u);
    return u.ru_utime.tv_sec + u.ru_utime.tv_usec * 1e-6 + u.ru_stime.tv_sec +
           u.ru_stime.tv_usec * 1e-6;
}

/* kB of memory: now (VmRSS) or at the peak (VmHWM) */
static long mem_kb(const char *key)
{
    FILE *f = fopen("/proc/self/status", "r");
    char  line[128];
    long  v = -1;

    if (f == NULL) {
        return -1;
    }
    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, key, strlen(key)) == 0) {
            v = atol(line + strlen(key) + 1);
            break;
        }
    }
    fclose(f);
    return v;
}

/* ---- audio in: mono float at its own rate ------------------------------ */

typedef struct {
    float *x;
    long   n;
    int    rate;
} audio_t;

static int load_mp3(const char *path, audio_t *a)
{
    mp3dec_t           dec;
    mp3dec_file_info_t info;
    int                ch;

    memset(&info, 0, sizeof(info));
    if (mp3dec_load(&dec, path, &info, NULL, NULL) != 0 || info.samples == 0) {
        free(info.buffer);
        return -1;
    }
    ch = info.channels > 0 ? info.channels : 1;
    a->n = (long)(info.samples / (size_t)ch);
    a->rate = info.hz;
    a->x = malloc(sizeof(float) * (size_t)a->n);
    for (long i = 0; i < a->n; i++) {
        float s = 0;

        for (int c = 0; c < ch; c++) {
            s += info.buffer[i * ch + c];
        }
        a->x[i] = s / ch;
    }
    free(info.buffer);
    return 0;
}

static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

/* 16-bit PCM WAV only */
static int load_wav(const char *path, audio_t *a)
{
    FILE    *f = fopen(path, "rb");
    uint8_t  h[12];
    uint8_t  ck[8];
    int      ch = 0;
    int      bits = 0;

    if (f == NULL || fread(h, 1, 12, f) != 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) {
        if (f) {
            fclose(f);
        }
        return -1;
    }
    while (fread(ck, 1, 8, f) == 8) {
        uint32_t len = rd32(ck + 4);

        if (memcmp(ck, "fmt ", 4) == 0) {
            uint8_t fmt[40] = {0};

            if (fread(fmt, 1, len < 40 ? len : 40, f) == 0) {
                break;
            }
            if (len > 40) {
                fseek(f, len - 40, SEEK_CUR);
            }
            ch = rd16(fmt + 2);
            a->rate = (int)rd32(fmt + 4);
            bits = rd16(fmt + 14);
        } else if (memcmp(ck, "data", 4) == 0) {
            int16_t *raw;
            long     frames;

            if (ch <= 0 || bits != 16) {
                break;
            }
            frames = (long)(len / 2 / (uint32_t)ch);
            raw = malloc(len);
            frames = (long)(fread(raw, 2 * (size_t)ch, (size_t)frames, f));
            a->n = frames;
            a->x = malloc(sizeof(float) * (size_t)frames);
            for (long i = 0; i < frames; i++) {
                float s = 0;

                for (int c = 0; c < ch; c++) {
                    s += raw[i * ch + c];
                }
                a->x[i] = s / ch;
            }
            free(raw);
            fclose(f);
            return 0;
        } else {
            fseek(f, len + (len & 1), SEEK_CUR);
        }
    }
    fclose(f);
    return -1;
}

/* To 16 kHz: windowed-sinc low-pass at 7 kHz, then pick every step-th
 * sample (fractional steps interpolate linearly between outputs). */
static int16_t *to_16k(const audio_t *a, long *n_out)
{
    double   step = (double)a->rate / RATE;
    long     n = (long)(a->n / step);
    int16_t *y = malloc(sizeof(int16_t) * (size_t)(n > 0 ? n : 1));
    float   *lp = a->x;
    float    peak = 0;

    if (a->rate > RATE) {
        enum { TAPS = 63 };
        float h[TAPS];
        float fc = 7000.0f / a->rate;
        float sum = 0;

        for (int k = 0; k < TAPS; k++) {
            int   m = k - TAPS / 2;
            float s = m == 0 ? 2 * fc : sinf(2 * (float)M_PI * fc * m) / ((float)M_PI * m);
            float w = 0.54f - 0.46f * cosf(2 * (float)M_PI * k / (TAPS - 1));

            h[k] = s * w;
            sum += h[k];
        }
        lp = malloc(sizeof(float) * (size_t)a->n);
        for (long i = 0; i < a->n; i++) {
            float acc = 0;

            for (int k = 0; k < TAPS; k++) {
                long j = i + k - TAPS / 2;

                if (j >= 0 && j < a->n) {
                    acc += h[k] * a->x[j];
                }
            }
            lp[i] = acc / sum;
        }
    }
    for (long i = 0; i < n; i++) {
        double p = i * step;
        long   j = (long)p;
        float  fr = (float)(p - j);
        float  v = lp[j] + (j + 1 < a->n ? fr * (lp[j + 1] - lp[j]) : 0);

        if (v > 32767) {
            v = 32767;
        }
        if (v < -32768) {
            v = -32768;
        }
        y[i] = (int16_t)v;
        if (fabsf(v) > peak) {
            peak = fabsf(v);
        }
    }
    if (lp != a->x) {
        free(lp);
    }
    printf("  audio  %.2f s at %d Hz, peak %.0f%% of full scale\n", (double)a->n / a->rate, a->rate,
           peak * 100.0 / 32768.0);
    *n_out = n;
    return y;
}

/* ---- grammar: phrases to a JSON list ----------------------------------- */

static char *read_grammar(const char *path, int *count)
{
    FILE  *f = fopen(path, "r");
    char   line[256];
    size_t cap = 4096;
    size_t len = 0;
    char  *json;

    if (f == NULL) {
        return NULL;
    }
    json = malloc(cap);
    json[len++] = '[';
    *count = 0;
    while (fgets(line, sizeof(line), f)) {
        char *s = line;
        char *e;

        if ((e = strchr(s, '#')) != NULL) {
            *e = '\0';
        }
        while (isspace((unsigned char)*s)) {
            s++;
        }
        e = s + strlen(s);
        while (e > s && isspace((unsigned char)e[-1])) {
            *--e = '\0';
        }
        if (*s == '\0') {
            continue;
        }
        if (len + strlen(s) + 8 > cap) {
            cap = cap * 2 + strlen(s);
            json = realloc(json, cap);
        }
        len += (size_t)sprintf(json + len, "%s\"%s\"", *count ? ", " : "", s);
        (*count)++;
    }
    fclose(f);
    if (len + 16 > cap) {
        json = realloc(json, cap + 16);
    }
    /* anything else is heard as [unk] instead of being forced onto a command */
    sprintf(json + len, "%s\"[unk]\"]", *count ? ", " : "");
    return json;
}

/* ---- recognition ------------------------------------------------------- */

static void one_line(const char *json)
{
    for (const char *p = json; *p; p++) {
        if (*p == '\n') {
            continue;
        }
        if (*p == ' ' && p[1] == ' ') {
            continue;
        }
        putchar(*p);
    }
    putchar('\n');
}

static void recognise(VoskRecognizer *rec, const int16_t *x, long n, double audio_s)
{
    double t0 = now_s();
    double c0 = cpu_s();
    double dt;
    double dc;

    vosk_recognizer_reset(rec);
    for (long i = 0; i < n; i += RATE / 5) {
        long k = n - i < RATE / 5 ? n - i : RATE / 5;

        if (vosk_recognizer_accept_waveform_s(rec, x + i, (int)k)) {
            printf("  part   ");
            one_line(vosk_recognizer_result(rec));
        }
    }
    printf("  result ");
    one_line(vosk_recognizer_final_result(rec));
    dt = now_s() - t0;
    dc = cpu_s() - c0;
    printf("  time   %.2f s for %.2f s of audio: RTF %.2f (CPU %.2f s)\n", dt, audio_s,
           audio_s > 0 ? dt / audio_s : 0, dc);
}

static int run_stdin(VoskRecognizer *rec)
{
    int16_t buf[RATE / 5];
    size_t  k;
    long    total = 0;
    double  t0 = now_s();

    printf("stdin: raw 16 kHz mono S16LE, Ctrl+C to stop\n");
    vosk_recognizer_reset(rec);
    while ((k = fread(buf, 2, RATE / 5, stdin)) > 0) {
        total += (long)k;
        if (vosk_recognizer_accept_waveform_s(rec, buf, (int)k)) {
            printf("  %6.1f s ", (double)total / RATE);
            one_line(vosk_recognizer_result(rec));
            fflush(stdout);
        }
    }
    printf("  final  ");
    one_line(vosk_recognizer_final_result(rec));
    printf("  %.1f s of audio in %.1f s\n", (double)total / RATE, now_s() - t0);
    return 0;
}

int main(int argc, char **argv)
{
    VoskModel      *model;
    VoskRecognizer *rec;
    double          t0;
    double          c0;
    char           *grammar = NULL;
    int             phrases = 0;

    if (argc < 4) {
        fprintf(stderr, "usage: %s MODEL_DIR GRAMMAR|none FILE.mp3|FILE.wav|- ...\n", argv[0]);
        return 2;
    }
    setvbuf(stdout, NULL, _IOLBF, 0);
    vosk_set_log_level(-1);

    if (strcmp(argv[2], "none") != 0) {
        grammar = read_grammar(argv[2], &phrases);
        if (grammar == NULL) {
            fprintf(stderr, "cannot read grammar %s\n", argv[2]);
            return 1;
        }
    }

    printf("model  %s\n", argv[1]);
    t0 = now_s();
    c0 = cpu_s();
    model = vosk_model_new(argv[1]);
    if (model == NULL) {
        fprintf(stderr, "cannot load the model from %s\n", argv[1]);
        return 1;
    }
    printf("  loaded in %.1f s (CPU %.1f s), memory %ld MB\n", now_s() - t0, cpu_s() - c0,
           mem_kb("VmRSS:") / 1024);

    if (grammar) {
        /* words the model does not know are dropped from the grammar */
        char *copy = strdup(grammar);
        int   unknown = 0;

        for (char *w = strtok(copy, "[]\", "); w; w = strtok(NULL, "[]\", ")) {
            if (strcmp(w, "unk") != 0 && vosk_model_find_word(model, w) < 0) {
                printf("  NOT IN MODEL: %s\n", w);
                unknown++;
            }
        }
        free(copy);
        printf("grammar %s: %d phrases, %d unknown words\n", argv[2], phrases, unknown);
        rec = vosk_recognizer_new_grm(model, RATE, grammar);
    } else {
        printf("grammar none: free speech\n");
        rec = vosk_recognizer_new(model, RATE);
    }
    if (rec == NULL) {
        fprintf(stderr, "cannot create the recogniser\n");
        return 1;
    }
    vosk_recognizer_set_words(rec, 1);

    for (int i = 3; i < argc; i++) {
        audio_t  a = {0};
        int16_t *x;
        long     n;
        size_t   l = strlen(argv[i]);

        if (strcmp(argv[i], "-") == 0) {
            run_stdin(rec);
            continue;
        }
        printf("\n%s\n", argv[i]);
        if ((l > 4 && strcasecmp(argv[i] + l - 4, ".mp3") == 0) ? load_mp3(argv[i], &a)
                                                                 : load_wav(argv[i], &a)) {
            printf("  cannot read it (MP3, or 16-bit PCM WAV)\n");
            continue;
        }
        x = to_16k(&a, &n);
        recognise(rec, x, n, (double)n / RATE);
        free(x);
        free(a.x);
    }

    printf("\nmemory peak %ld MB\n", mem_kb("VmHWM:") / 1024);
    vosk_recognizer_free(rec);
    vosk_model_free(model);
    free(grammar);
    return 0;
}
