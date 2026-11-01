/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 *  Copyright (c) 2026 Krzysztof Myszkowski SP2KMO
 *  Part of OpenX6100 (github.com/OpenX6100)
 *
 *  OpenVoiceCommand - the spoken commands and how a stretch of words
 *  becomes one
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version. See COPYING.
 */

#ifndef OVC_COMMANDS_H
#define OVC_COMMANDS_H

#include <stdbool.h>
#include <stddef.h>

#define OVC_FREQ_WAIT_S 1.2     /* after digits or a short command: more coming? */

/* Only the commands whose token is in `tokens` (comma separated, what the
 * radio's GUI can carry out; "*" for all) are listened for. */
void ovc_commands_enable(const char *tokens);

/* Every phrase that can be heard, as Vosk's grammar JSON (malloc'ed). */
char *ovc_grammar_json(void);

/* The phrases one a line, for checking them against a model. */
void ovc_print_phrases(void);

/* The commands for people: "token<TAB>phrase" a line, each phrase once,
 * then "FREQ<TAB>frequency ..." and "POWER<TAB>power ..." with examples. */
void ovc_print_list(void);

/* One command being said. */
typedef struct {
    char   heard[160];          /* the words so far, without [unk] */
    int    unknown;             /* [unk] so far */
    int    peak;                /* loudest sample so far, percent of full scale */
    double t_part;              /* when the last words came */
    bool   done;                /* decided: nothing more until the next one */
} ovc_session_t;

void ovc_session_start(ovc_session_t *s, double now);
void ovc_session_audio(ovc_session_t *s, const short *pcm, size_t n);
void ovc_session_words(ovc_session_t *s, const char *words, double now);

/*
 * Decides on what has been heard so far; `last`: the microphone is closed
 * and these were the last words. Writes the line for the GUI into `out`
 * and returns true when decided:
 *
 *   C <token> <phrase>     a command
 *   FREQ <hz>              "frequency seven one five five [point five]"
 *   POWER <mw>             "power five watts", "power two hundred"
 *   N QUIET                nothing heard, the microphone too quiet
 *   N NOTCMD               only words that are not commands
 *   N UNKNOWN [<heard>]    not understood
 */
bool ovc_decide(ovc_session_t *s, bool last, double now, char *out, size_t size);

#endif
