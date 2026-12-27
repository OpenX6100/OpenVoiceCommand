/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 *  Copyright (c) 2026 Kris SP2KMO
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

#include "ovc_commands.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define QUIET_PCT 5     /* peak below this: "microphone too quiet" */

typedef struct {
    const char *phrase;
    const char *token;  /* what the GUI carries out */
    bool        on;     /* the GUI has it */
} cmd_t;

/*
 * Every word here is in vosk-model-small-en-us-0.15 (checked with
 * vosk_test on the radio): one the model lacks would not drop the phrase
 * but leave the rest of it, e.g. "attenuator on" would become "on".
 * "blanker", "attenuator", "preamplifier" and "preamp" are not in it,
 * hence "n b", "a t t", "pre amp" and "p r e".
 *
 * Left out on purpose: anything that keys the transmitter (tune, SWR
 * scan, even its window, VOX on, a CQ in a digital window).
 *
 * A window can be named alone ("settings") or with "open" before it.
 * "power" followed by a value is not here: see the power lists below.
 */
static cmd_t cmds[] = {
    /* bands */
    {"band up",                 "band_up"},
    {"band down",               "band_down"},
    {"one sixty meters",        "band_160"},
    {"eighty meters",           "band_80"},
    {"sixty meters",            "band_60"},
    {"forty meters",            "band_40"},
    {"thirty meters",           "band_30"},
    {"twenty meters",           "band_20"},
    {"seventeen meters",        "band_17"},
    {"fifteen meters",          "band_15"},
    {"twelve meters",           "band_12"},
    {"ten meters",              "band_10"},
    {"six meters",              "band_6"},
    /* the same with "band" first, as many say it */
    {"band one sixty meters",   "band_160"},
    {"band eighty meters",      "band_80"},
    {"band sixty meters",       "band_60"},
    {"band forty meters",       "band_40"},
    {"band thirty meters",      "band_30"},
    {"band twenty meters",      "band_20"},
    {"band seventeen meters",   "band_17"},
    {"band fifteen meters",     "band_15"},
    {"band twelve meters",      "band_12"},
    {"band ten meters",         "band_10"},
    {"band six meters",         "band_6"},
    {"one hundred sixty meters", "band_160"},
    {"band one hundred sixty meters", "band_160"},

    /* modes */
    {"mode upper side band",    "mode_usb"},
    {"mode lower side band",    "mode_lsb"},
    {"mode u s b",              "mode_usb"},
    {"mode l s b",              "mode_lsb"},
    {"mode c w",                "mode_cw"},
    {"mode c w reverse",        "mode_cwr"},
    {"mode a m",                "mode_am"},
    {"mode f m",                "mode_fm"},
    {"mode digital",            "mode_dig"},
    {"mode lower digital",      "mode_ldig"},
    {"upper side band",         "mode_usb"},
    {"lower side band",         "mode_lsb"},
    {"u s b",                   "mode_usb"},
    {"l s b",                   "mode_lsb"},
    {"c w",                     "mode_cw"},
    {"c w reverse",             "mode_cwr"},
    {"a m",                     "mode_am"},
    {"f m",                     "mode_fm"},
    {"digital",                 "mode_dig"},
    {"lower digital",           "mode_ldig"},

    /* digital mode and other windows */
    {"open f t eight",          "app_ft8"},
    {"open f t four",           "app_ft4"},
    {"f t eight",               "app_ft8"},
    {"f t four",                "app_ft4"},
    {"open f t two",            "app_ft2"},
    {"f t two",                 "app_ft2"},
    {"open r t t y",            "app_rtty"},
    {"r t t y",                 "app_rtty"},
    {"teletype",                "app_rtty"},
    {"open w s p r",            "app_wspr"},
    {"w s p r",                 "app_wspr"},
    {"whisper",                 "app_wspr"},
    {"open p s k thirty one",   "app_psk"},
    {"open p s k",              "app_psk"},
    {"p s k thirty one",        "app_psk"},
    {"p s k",                   "app_psk"},
    {"open olivia",             "app_olivia"},
    {"olivia",                  "app_olivia"},
    {"open j t t y",            "app_jtty"},
    {"j t t y",                 "app_jtty"},
    {"open j s eight",          "app_js8"},
    {"j s eight",               "app_js8"},
    {"open weather fax",        "app_wefax"},
    {"weather fax",             "app_wefax"},
    {"open s s t v",            "app_sstv"},
    {"s s t v",                 "app_sstv"},
    {"open nav tex",            "app_navtex"},
    {"nav tex",                 "app_navtex"},
    {"open d s c",              "app_dsc"},
    {"d s c",                   "app_dsc"},
    {"open channels",           "app_channels"},
    {"channels",                "app_channels"},
    {"open voice commands",     "app_voice"},
    {"voice commands",          "app_voice"},
    {"command list",            "app_voice"},
    {"open settings",           "app_settings"},
    {"settings",                "app_settings"},
    {"open g p s",              "app_gps"},
    {"g p s",                   "app_gps"},
    {"open recorder",           "app_recorder"},
    {"recorder",                "app_recorder"},
    {"open wifi",               "app_wifi"},
    {"open wi fi",              "app_wifi"},
    {"wifi",                    "app_wifi"},
    {"wi fi",                   "app_wifi"},
    {"open bluetooth",          "app_bt"},
    {"bluetooth",               "app_bt"},
    {"open q t h",              "app_qth"},
    {"q t h",                   "app_qth"},
    {"locator",                 "app_qth"},
    {"open call sign",          "app_callsign"},
    {"call sign",               "app_callsign"},
    {"close window",            "close"},
    {"close",                   "close"},
    {"exit",                    "close"},
    {"back",                    "back"},
    {"go back",                 "back"},

    /* audio */
    {"volume up",               "vol_up"},
    {"louder",                  "vol_up"},
    {"volume down",             "vol_down"},
    {"quieter",                 "vol_down"},
    {"mute",                    "mute"},
    {"volume zero",             "vol_0"},
    {"volume five",             "vol_5"},
    {"volume ten",              "vol_10"},
    {"volume fifteen",          "vol_15"},
    {"volume twenty",           "vol_20"},
    {"volume twenty five",      "vol_25"},
    {"volume thirty",           "vol_30"},
    {"volume thirty five",      "vol_35"},
    {"volume forty",            "vol_40"},
    {"volume forty five",       "vol_45"},
    {"volume fifty",            "vol_50"},
    {"volume fifty five",       "vol_55"},
    {"squelch up",              "sql_up"},
    {"squelch down",            "sql_down"},
    {"squelch off",             "sql_off"},
    {"r f gain up",             "rfg_up"},
    {"r f gain down",           "rfg_down"},
    {"filter wide",             "filter_wide"},
    {"filter narrow",           "filter_narrow"},
    /* 0.3.0: filter widths, IF shift, auto notch, NR and NB levels.
     * "filter up / down", not "wider / narrower": "narrower" was heard as
     * "narrow" (500 Hz). No "three thousand": with it in the grammar,
     * "power three hundred" could be heard as "power three thousand". */
    {"filter up",               "filter_wider"},
    {"filter down",             "filter_narrower"},
    {"filter two fifty",        "filter_250"},
    {"filter two hundred fifty", "filter_250"},
    {"filter five hundred",     "filter_500"},
    {"filter eighteen hundred", "filter_1800"},
    {"filter one point eight",  "filter_1800"},
    {"filter twenty four hundred", "filter_2400"},
    {"filter two point four",   "filter_2400"},
    {"filter twenty seven hundred", "filter_2700"},
    {"filter two point seven",  "filter_2700"},
    {"shift up",                "shift_up"},
    {"shift down",              "shift_down"},
    {"i f shift up",            "shift_up"},
    {"i f shift down",          "shift_down"},
    {"shift center",            "shift_center"},
    {"shift zero",              "shift_center"},
    {"noise reduction on",      "nr_on"},
    {"noise reduction off",     "nr_off"},
    {"n r on",                  "nr_on"},
    {"n r off",                 "nr_off"},
    {"n b on",                  "nb_on"},
    {"n b off",                 "nb_off"},
    {"notch on",                "notch_on"},
    {"notch off",               "notch_off"},
    {"notch auto on",           "notch_auto_on"},
    {"notch auto off",          "notch_auto_off"},
    {"auto notch on",           "notch_auto_on"},
    {"auto notch off",          "notch_auto_off"},
    {"noise reduction up",      "nr_up"},
    {"noise reduction down",    "nr_down"},
    {"n r up",                  "nr_up"},
    {"n r down",                "nr_down"},
    {"n b up",                  "nb_up"},
    {"n b down",                "nb_down"},
    {"a g c off",               "agc_off"},
    {"a g c slow",              "agc_slow"},
    {"a g c fast",              "agc_fast"},
    {"a g c auto",              "agc_auto"},
    {"a t t on",                "att_on"},
    {"a t t off",               "att_off"},
    {"pre amp on",              "pre_on"},
    {"pre amp off",             "pre_off"},
    {"p r e on",                "pre_on"},
    {"p r e off",               "pre_off"},

    /* transmitter settings (none of them transmits) */
    {"power up",                "pwr_up"},
    {"power down",              "pwr_down"},
    {"compressor up",           "comp_up"},
    {"compressor down",         "comp_down"},
    {"tuner on",                "atu_on"},
    {"tuner off",               "atu_off"},
    {"vox off",                 "vox_off"},
    {"v o x off",               "vox_off"},

    /* CW key and decoder (0.3.0); not "c w decoder": a pause after "c w"
     * would switch the mode and drop the rest */
    {"key speed up",            "key_speed_up"},
    {"key speed down",          "key_speed_down"},
    {"key speed fifteen",       "key_speed_15"},
    {"key speed twenty",        "key_speed_20"},
    {"key speed twenty five",   "key_speed_25"},
    {"key speed thirty",        "key_speed_30"},
    {"key speed thirty five",   "key_speed_35"},
    {"decoder on",              "cw_decoder_on"},
    {"decoder off",             "cw_decoder_off"},

    /* VFO */
    {"split on",                "split_on"},
    {"split off",               "split_off"},
    {"v f o a",                 "vfo_a"},
    {"v f o b",                 "vfo_b"},
    {"v f o copy",              "vfo_copy"},
    {"copy v f o",              "vfo_copy"},
    {"a equals b",              "vfo_copy"},
    {"step up",                 "step_up"},
    {"step down",               "step_down"},
    {"zoom in",                 "zoom_in"},
    {"zoom out",                "zoom_out"},
    {"r i t off",               "rit_off"},
    {"x i t off",               "xit_off"},
    {"r i t up",                "rit_up"},
    {"r i t down",              "rit_down"},
    {"clarifier up",            "rit_up"},
    {"clarifier down",          "rit_down"},
    {"x i t up",                "xit_up"},
    {"x i t down",              "xit_down"},

    /* display */
    {"text large",              "text_large"},
    {"text compact",            "text_compact"},
    {"a l c on",                "alc_on"},
    {"a l c off",               "alc_off"},
    {"brightness up",           "bright_up"},
    {"brightness down",         "bright_down"},
    {"brighter",                "bright_up"},
    {"dimmer",                  "bright_down"},

    /* WiFi and Bluetooth (one chip: WiFi off takes Bluetooth with it) */
    {"wifi on",                 "wifi_on"},
    {"wifi off",                "wifi_off"},
    {"wifi scan",               "wifi_scan"},
    {"wi fi on",                "wifi_on"},
    {"wi fi off",               "wifi_off"},
    {"wi fi scan",              "wifi_scan"},
    {"bluetooth on",            "bt_on"},
    {"bluetooth off",           "bt_off"},
    {"bluetooth scan",          "bt_scan"},
    {"bluetooth connect",       "bt_connect"},
    {"bluetooth disconnect",    "bt_disconnect"},
    {"bluetooth forget",        "bt_forget"},
    {"next device",             "bt_next"},
    {"previous device",         "bt_prev"},

    /* other */
    {"start recording",         "rec_start"},
    {"stop recording",          "rec_stop"},
    {"screenshot",              "screenshot"},
    {"screen shot",             "screenshot"},
    {"battery",                 "battery"},
    {"what frequency",          "what_freq"},
    {"what power",              "what_power"},
    {"what mode",               "what_mode"},
    {"what band",               "what_band"},
    {"what volume",             "what_volume"},
    {"what time",               "what_time"},
    {"s meter",                 "s_meter"},
    {"signal",                  "s_meter"},
    {"what filter",             "what_filter"},
    {"what a g c",              "what_agc"},
    {"what step",               "what_step"},
    {"what squelch",            "what_squelch"},
    {"what grid",               "what_locator"},
    {"what locator",            "what_locator"},
    {"what address",            "what_address"},
    {"what i p",                "what_address"},
    {"status",                  "status"},
    {"radio status",            "status"},
    {"repeat",                  "repeat"},
    {"say again",               "repeat"},
    {"frequency up",            "freq_up"},
    {"frequency down",          "freq_down"},
    {"memory one",              "mem_1"},
    {"memory two",              "mem_2"},
    {"memory three",            "mem_3"},
    {"memory four",             "mem_4"},
    {"memory five",             "mem_5"},
    {"memory six",              "mem_6"},
    {"memory seven",            "mem_7"},
    {"memory eight",            "mem_8"},
    {"memory nine",             "mem_9"},
    {"next channel",            "ch_next"},
    {"previous channel",        "ch_prev"},
    {"save channel",            "ch_save"},
    {"help",                    "help"},
    {"help bands",              "help_bands"},
    {"help modes",              "help_modes"},
    {"help windows",            "help_windows"},
    {"help audio",              "help_audio"},
    {"help questions",          "help_questions"},
    {"cancel",                  "cancel"},
};

#define NCMDS (sizeof(cmds) / sizeof(cmds[0]))

/* "frequency seven one five five [point five]": kHz, digit by digit */
static const char *const digits[] = {
    "zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine",
};

/*
 * "power" and a value: watts (0.1 to 10) or, in the WSPR window, the
 * WSPR transmit power (100 mW to 2 W). The recogniser's grammar is a
 * two-word language model built from these phrases, so they are all
 * listed; parse_power() reads any of them. Watts with and without
 * "watts"; milliwatts only as "two hundred" and so on, since the model
 * has no "milliwatts" (a value with hundred or thousand is in mW).
 */
static const char *const power_w[] = {
    "point one", "point two", "point three", "point four", "point five",
    "point six", "point seven", "point eight", "point nine",
    "one", "one point five", "two", "two point five", "three", "four", "five",
    "six", "seven", "eight", "nine", "ten",
};

static const char *const power_mw[] = {
    "one hundred", "two hundred", "three hundred", "four hundred", "five hundred",
    "six hundred", "seven hundred", "eight hundred", "nine hundred",
    "one thousand", "fifteen hundred", "two thousand",
};

#define NPOWER_W  (sizeof(power_w) / sizeof(power_w[0]))
#define NPOWER_MW (sizeof(power_mw) / sizeof(power_mw[0]))

static bool power_on = true;    /* the GUI takes "POWER" */
static bool freq_on = true;     /* the GUI takes "FREQ" */

static bool in_list(const char *list, const char *token)
{
    size_t n = strlen(token);

    for (const char *p = list; (p = strstr(p, token)) != NULL; p += n) {
        if ((p == list || p[-1] == ',') && (p[n] == ',' || p[n] == '\0')) {
            return true;
        }
    }
    return false;
}

void ovc_commands_enable(const char *tokens)
{
    bool all = tokens == NULL || strcmp(tokens, "*") == 0;

    for (size_t i = 0; i < NCMDS; i++) {
        cmds[i].on = all || in_list(tokens, cmds[i].token);
    }
    power_on = all || in_list(tokens, "POWER");
    freq_on = all || in_list(tokens, "FREQ");
}

static void add(char **s, size_t *n, size_t *cap, const char *fmt, const char *a, const char *b)
{
    size_t need = strlen(fmt) + strlen(a) + (b ? strlen(b) : 0) + 8;

    if (*n + need >= *cap) {
        *cap = (*cap + need) * 2;
        *s = realloc(*s, *cap);
    }
    *n += (size_t)snprintf(*s + *n, *cap - *n, fmt, a, b ? b : "");
}

char *ovc_grammar_json(void)
{
    size_t cap = 4096;
    size_t n = 0;
    char  *s = malloc(cap);

    add(&s, &n, &cap, "[%s%s", "", NULL);
    for (size_t i = 0; i < NCMDS; i++) {
        if (cmds[i].on) {
            add(&s, &n, &cap, "\"%s\", %s", cmds[i].phrase, NULL);
        }
    }
    if (power_on) {
        for (size_t i = 0; i < NPOWER_W; i++) {
            add(&s, &n, &cap, "\"power %s\", %s", power_w[i], NULL);
            add(&s, &n, &cap, "\"power %s %s\", ", power_w[i],
                strcmp(power_w[i], "one") == 0 ? "watt" : "watts");
        }
        for (size_t i = 0; i < NPOWER_MW; i++) {
            add(&s, &n, &cap, "\"power %s\", %s", power_mw[i], NULL);
        }
    }
    if (freq_on) {
        add(&s, &n, &cap, "\"frequency\", \"point\", %s%s", "", NULL);
    }
    if (freq_on || power_on) {
        for (int i = 0; i < 10; i++) {
            add(&s, &n, &cap, "\"%s\", %s", digits[i], NULL);
        }
    }
    add(&s, &n, &cap, "\"[unk]\"]%s%s", "", NULL);
    return s;
}

void ovc_print_phrases(void)
{
    for (size_t i = 0; i < NCMDS; i++) {
        bool seen = false;

        for (size_t j = 0; j < i; j++) {
            seen |= strcmp(cmds[j].phrase, cmds[i].phrase) == 0;
        }
        if (cmds[i].on && !seen) {
            printf("%s\n", cmds[i].phrase);
        }
    }
    if (power_on) {
        for (size_t i = 0; i < NPOWER_W; i++) {
            printf("power %s\npower %s %s\n", power_w[i], power_w[i],
                   strcmp(power_w[i], "one") == 0 ? "watt" : "watts");
        }
        for (size_t i = 0; i < NPOWER_MW; i++) {
            printf("power %s\n", power_mw[i]);
        }
    }
    printf("frequency\npoint\n");
    for (int i = 0; i < 10; i++) {
        printf("%s\n", digits[i]);
    }
}

/* ---- what was heard ----------------------------------------------------- */

typedef enum {
    P_NOTHING,          /* not a command (yet) */
    P_CMD,              /* a whole command: *cmd */
    P_FREQ,             /* a frequency, more digits may follow: *val Hz */
    P_FREQ_PART,        /* "frequency" and too few digits so far */
    P_POWER,            /* a power, more words may follow: *val mW */
    P_POWER_DONE,       /* a power with its unit: *val mW */
    P_POWER_PART        /* "power" and no value yet */
} parse_t;

static int digit_of(const char *w)
{
    for (int i = 0; i < 10; i++) {
        if (strcmp(w, digits[i]) == 0) {
            return i;
        }
    }
    return -1;
}

/* "power one point five watts", "power two hundred [milliwatts]": *mw */
static parse_t parse_power(const char *text, long *mw)
{
    char  buf[160];
    float whole = 0.0f;         /* thousands done */
    float cur = 0.0f;
    float frac = 0.0f;
    float scale = 0.1f;
    bool  any = false;
    bool  point = false;
    bool  milli = false;        /* the value is in mW */
    bool  unit = false;         /* said: nothing more to wait for */

    snprintf(buf, sizeof(buf), "%s", text + 5);
    for (char *w = strtok(buf, " "); w; w = strtok(NULL, " ")) {
        int d = digit_of(w);

        if (d >= 0) {
            if (point) {
                frac += d * scale;
                scale /= 10.0f;
            } else {
                cur += (float)d;
            }
            any = true;
        } else if (strcmp(w, "ten") == 0 && !point) {
            cur += 10.0f;
            any = true;
        } else if (strcmp(w, "fifteen") == 0 && !point) {
            cur += 15.0f;
            any = true;
        } else if (strcmp(w, "hundred") == 0 && !point) {
            cur = (cur > 0.0f ? cur : 1.0f) * 100.0f;
            milli = any = true;
        } else if (strcmp(w, "thousand") == 0 && !point) {
            whole += (cur > 0.0f ? cur : 1.0f) * 1000.0f;
            cur = 0.0f;
            milli = any = true;
        } else if (strcmp(w, "point") == 0 && !point) {
            point = true;
        } else if (strcmp(w, "watt") == 0 || strcmp(w, "watts") == 0) {
            unit = true;
            milli = false;
        } else if (strcmp(w, "milliwatts") == 0 || strcmp(w, "milliwatt") == 0) {
            unit = milli = true;
        } else {
            return P_NOTHING;
        }
    }
    if (!any) {
        return P_POWER_PART;
    }
    cur += whole + frac;
    *mw = lroundf(milli ? cur : cur * 1000.0f);
    return unit ? P_POWER_DONE : P_POWER;
}

static parse_t parse(const char *text, const cmd_t **cmd, long *val)
{
    for (size_t i = 0; i < NCMDS; i++) {
        if (cmds[i].on && strcmp(text, cmds[i].phrase) == 0) {
            *cmd = &cmds[i];
            return P_CMD;
        }
    }
    if (freq_on && strncmp(text, "frequency", 9) == 0 && (text[9] == ' ' || text[9] == '\0')) {
        char   buf[160];
        char   num[24] = "";
        size_t k = 0;
        int    int_digits = 0;
        int    dec_digits = 0;
        bool   point = false;

        snprintf(buf, sizeof(buf), "%s", text + 9);
        for (char *w = strtok(buf, " "); w; w = strtok(NULL, " ")) {
            int d = digit_of(w);

            if (strcmp(w, "point") == 0 && !point) {
                point = true;
                num[k++] = '.';
            } else if (d >= 0 && k + 2 < sizeof(num)) {
                num[k++] = (char)('0' + d);
                if (point) {
                    dec_digits++;
                } else {
                    int_digits++;
                }
            } else {
                return P_NOTHING;
            }
            num[k] = '\0';
        }
        if (int_digits < 4 || (point && dec_digits == 0)) {
            return P_FREQ_PART;
        }
        *val = lround(atof(num) * 1000.0);
        return P_FREQ;
    }
    if (power_on && strncmp(text, "power", 5) == 0 && (text[5] == ' ' || text[5] == '\0')) {
        return parse_power(text, val);
    }
    return P_NOTHING;
}

/* Another command starts with this one and a word more ("bluetooth" and
 * "bluetooth on", "volume twenty" and "volume twenty five"). The words come
 * in stretches between pauses, so after "bluetooth" and a pause "on" may
 * still follow: wait a moment before taking the short one. */
static bool starts_longer(const char *phrase)
{
    size_t n = strlen(phrase);

    for (size_t i = 0; i < NCMDS; i++) {
        if (cmds[i].on && strncmp(cmds[i].phrase, phrase, n) == 0 && cmds[i].phrase[n] == ' ') {
            return true;
        }
    }
    return false;
}

/* ---- one command being said --------------------------------------------- */

void ovc_session_start(ovc_session_t *s, double now)
{
    memset(s, 0, sizeof(*s));
    s->t_part = now;
}

void ovc_session_audio(ovc_session_t *s, const short *pcm, size_t n)
{
    int peak = 0;

    for (size_t i = 0; i < n; i++) {
        int a = pcm[i] < 0 ? -pcm[i] : pcm[i];

        if (a > peak) {
            peak = a;
        }
    }
    peak = peak * 100 / 32768;
    if (peak > s->peak) {
        s->peak = peak;
    }
}

void ovc_session_words(ovc_session_t *s, const char *words, double now)
{
    char buf[200];

    snprintf(buf, sizeof(buf), "%s", words);
    for (char *w = strtok(buf, " "); w; w = strtok(NULL, " ")) {
        if (strcmp(w, "[unk]") == 0) {
            s->unknown++;
        } else if (strlen(s->heard) + strlen(w) + 2 < sizeof(s->heard)) {
            if (s->heard[0]) {
                strcat(s->heard, " ");
            }
            strcat(s->heard, w);
        }
    }
    s->t_part = now;
}

bool ovc_decide(ovc_session_t *s, bool last, double now, char *out, size_t size)
{
    const cmd_t *cmd = NULL;
    long         val = 0;           /* Hz, or mW for a power */
    bool         waited = now - s->t_part >= OVC_FREQ_WAIT_S;
    parse_t      p;

    if (s->done) {
        return false;
    }
    p = parse(s->heard, &cmd, &val);
    switch (p) {
        case P_CMD:
            if (!last && starts_longer(cmd->phrase) && !waited) {
                return false;   /* "bluetooth" ... "on"? */
            }
            snprintf(out, size, "C %s %s", cmd->token, cmd->phrase);
            break;

        case P_FREQ:
            if (!last && !waited) {
                return false;
            }
            snprintf(out, size, "FREQ %ld", val);
            break;

        case P_POWER_DONE:
            snprintf(out, size, "POWER %ld", val);
            break;

        case P_POWER:
            if (!last && !waited) {
                return false;
            }
            snprintf(out, size, "POWER %ld", val);
            break;

        case P_POWER_PART:
        case P_FREQ_PART:
        case P_NOTHING:
            if (last) {
                if (s->heard[0] == '\0' && s->peak < QUIET_PCT) {
                    snprintf(out, size, "N QUIET");
                } else {
                    snprintf(out, size, "N UNKNOWN%s%s", s->heard[0] ? " " : "", s->heard);
                }
            } else if (p == P_NOTHING && s->heard[0] == '\0' && s->unknown > 0) {
                snprintf(out, size, "N NOTCMD");
            } else {
                return false;
            }
            break;
    }
    s->done = true;
    return true;
}

void ovc_print_list(void)
{
    for (size_t i = 0; i < NCMDS; i++) {
        bool seen = false;

        for (size_t j = 0; j < i; j++) {
            seen |= strcmp(cmds[j].phrase, cmds[i].phrase) == 0;
        }
        if (cmds[i].on && !seen) {
            printf("%s\t%s\n", cmds[i].token, cmds[i].phrase);
        }
    }
    if (freq_on) {
        printf("FREQ\tfrequency seven one five five\n"
               "FREQ\tfrequency one four zero seven four point five\n");
    }
    if (power_on) {
        printf("POWER\tpower five watts\n"
               "POWER\tpower one watt\n");
        if (NPOWER_MW > 0) {
            printf("POWER\tpower %s\n", power_mw[0]);
        }
    }
}
