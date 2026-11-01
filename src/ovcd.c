/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 *  Copyright (c) 2026 Krzysztof Myszkowski SP2KMO
 *  Part of OpenX6100 (github.com/OpenX6100)
 *
 *  ovcd - OpenVoiceCommand, the spoken commands of the Xiegu X6100
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See COPYING.
 *
 *  A separate program, started once by the radio's GUI: it hears the
 *  audio the GUI sends (Vosk, a grammar of the commands only) and tells
 *  the GUI which command was said. The GUI carries it out. Idle it uses
 *  no CPU. It runs with its own C library (runtime/lib), as Vosk needs
 *  glibc.
 *
 *    ovcd MODEL_DIR TOKENS      TOKENS: what the GUI can carry out,
 *                               comma separated ("*": everything)
 *    ovcd --phrases [TOKENS]    the phrases, one a line
 *    ovcd --list [TOKENS]       the commands, "token<TAB>phrase" a line,
 *                               for the GUI's list of commands
 *
 *  GUI -> stdin, binary records:
 *    'S'                        a command starts (forget what came before)
 *    'A' u16 n, n x s16         n samples, 16 kHz mono, host byte order
 *    'E'                        the microphone is closed: decide
 *
 *  stdout -> GUI, one line each:
 *    READY <seconds> <MB>       model loaded
 *    ERR <text>                 cannot go on
 *    H <words>                  heard so far (for the screen)
 *    C <token> <phrase>         a command
 *    FREQ <hz>                  a frequency
 *    POWER <mw>                 a power
 *    N QUIET | N NOTCMD | N UNKNOWN [<words>]   no command
 *  After 'E' exactly one of C, FREQ, POWER or N comes, unless one came
 *  already for this command.
 */

#define _GNU_SOURCE
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "ovc_commands.h"
#include "vosk_api.h"

#define RATE    16000
#define MAX_N   4096

static double now_s(void)
{
    struct timespec t;

    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec * 1e-9;
}

static long rss_mb(void)
{
    FILE *f = fopen("/proc/self/status", "r");
    char  line[128];
    long  v = -1;

    if (f == NULL) {
        return -1;
    }
    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, "VmRSS:", 6) == 0) {
            v = atol(line + 6) / 1024;
            break;
        }
    }
    fclose(f);
    return v;
}

static int read_all(void *buf, size_t n)
{
    uint8_t *p = buf;

    while (n > 0) {
        ssize_t r = read(0, p, n);

        if (r == 0) {
            return -1;                  /* the GUI has gone */
        }
        if (r < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        p += r;
        n -= (size_t)r;
    }
    return 0;
}

/* The "text" field of a Vosk JSON result. */
static void text_of(const char *json, char *out, size_t size)
{
    const char *t = strstr(json, "\"text\"");
    const char *q;
    const char *e;

    out[0] = '\0';
    if (t && (t = strchr(t + 6, ':')) && (q = strchr(t, '"')) && (e = strchr(q + 1, '"'))) {
        size_t n = (size_t)(e - q - 1);

        if (n >= size) {
            n = size - 1;
        }
        memcpy(out, q + 1, n);
        out[n] = '\0';
    }
}

static void line(const char *text)
{
    puts(text);
    fflush(stdout);
}

static ovc_session_t session;

static void words(const char *json, bool last)
{
    char text[200];
    char out[220];

    if (session.done) {
        return;
    }
    text_of(json, text, sizeof(text));
    ovc_session_words(&session, text, now_s());
    if (session.heard[0]) {
        snprintf(out, sizeof(out), "H %s", session.heard);
        line(out);
    }
    if (ovc_decide(&session, last, now_s(), out, sizeof(out))) {
        line(out);
    }
}

int main(int argc, char **argv)
{
    VoskModel      *model;
    VoskRecognizer *rec;
    double          t0 = now_s();
    char           *grammar;
    static int16_t  buf[MAX_N];

    if (argc >= 2 && strcmp(argv[1], "--phrases") == 0) {
        ovc_commands_enable(argc >= 3 ? argv[2] : "*");
        ovc_print_phrases();
        return 0;
    }
    if (argc >= 2 && strcmp(argv[1], "--list") == 0) {
        ovc_commands_enable(argc >= 3 ? argv[2] : "*");
        ovc_print_list();
        return 0;
    }
    if (argc != 3) {
        fprintf(stderr, "usage: %s MODEL_DIR TOKENS\n       %s --phrases [TOKENS]\n"
                "       %s --list [TOKENS]\n", argv[0], argv[0], argv[0]);
        return 2;
    }
    ovc_commands_enable(argv[2]);
    grammar = ovc_grammar_json();
    vosk_set_log_level(-1);

    model = vosk_model_new(argv[1]);
    if (model == NULL) {
        printf("ERR cannot load the model from %s\n", argv[1]);
        fflush(stdout);
        return 1;
    }
    rec = vosk_recognizer_new_grm(model, RATE, grammar);
    free(grammar);
    if (rec == NULL) {
        line("ERR cannot use the command list");
        return 1;
    }
    printf("READY %.1f %ld\n", now_s() - t0, rss_mb());
    fflush(stdout);
    session.done = true;                /* until the first 'S' */

    for (;;) {
        uint8_t  type;
        uint16_t n;
        char     out[220];

        if (read_all(&type, 1) < 0) {
            break;
        }
        switch (type) {
            case 'S':
                vosk_recognizer_reset(rec);
                ovc_session_start(&session, now_s());
                break;

            case 'A':
                if (read_all(&n, 2) < 0 || n > MAX_N || read_all(buf, (size_t)n * 2) < 0) {
                    goto out;
                }
                if (session.done) {
                    break;              /* decided: the rest is not listened to */
                }
                ovc_session_audio(&session, buf, n);
                if (vosk_recognizer_accept_waveform_s(rec, buf, n)) {
                    words(vosk_recognizer_result(rec), false);
                } else if (ovc_decide(&session, false, now_s(), out, sizeof(out))) {
                    line(out);          /* a short command, and the pause was long enough */
                }
                break;

            case 'E':
                if (!session.done) {
                    words(vosk_recognizer_final_result(rec), true);
                }
                break;

            default:
                printf("ERR bad record %d\n", type);
                fflush(stdout);
                goto out;
        }
    }
out:
    vosk_recognizer_free(rec);
    vosk_model_free(model);
    return 0;
}
