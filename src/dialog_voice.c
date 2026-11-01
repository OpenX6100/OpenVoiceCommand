/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 *  Copyright (c) 2026 Krzysztof Myszkowski SP2KMO
 *  Part of OpenX6100 (github.com/OpenX6100)
 *
 *  Xiegu X6100 LVGL GUI - OpenVoiceCommand window (APP > Voice)
 *
 *  The way in to OpenVoiceCommand for anyone who doesn't know it is
 *  there, and for radios without a hand microphone with F keys:
 *
 *    Press & Speak   listens for one command, as the OVC key does
 *    Info            every command this build can carry out, grouped
 *                    (from "ovcd --list"); press again for the start page
 *
 *  MFK or the arrows scroll, VOL is the volume, ESC closes. A spoken
 *  "close" closes it too, as any window.
 */

#include "dialog_voice.h"

#include "buttons.h"
#include "events.h"
#include "keyboard.h"
#include "radio.h"
#include "styles.h"
#include "voice_cmd.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TITLE_H     40
#define STEP_LINES  3
#define C_TITLE     0xffffff
#define C_TEXT      0xe8edf2

static void construct_cb(lv_obj_t *parent);
static void destruct_cb(void);
static void key_cb(lv_event_t *e);
static void rotary_cb(int32_t diff, uint16_t dt);
static void speak_cb(button_data_t *data);
static void info_cb(button_data_t *data);
static const char *info_label(void);

static button_data_t btn_speak = {
    .type = BTN_TEXT,
    .label = "Press &\nSpeak",
    .press = speak_cb,
};

static button_data_t btn_info = {
    .type = BTN_TEXT_FN,
    .label_fn = info_label,
    .press = info_cb,
};

static buttons_page_t page = {{&btn_speak, &btn_info}};

static dialog_t dialog = {
    .run = false,
    .construct_cb = construct_cb,
    .destruct_cb = destruct_cb,
    .rotary_cb = rotary_cb,
    .key_cb = key_cb,
    .btn_page = &page,
};

dialog_t *dialog_voice = &dialog;

static lv_obj_t   *body;
static lv_obj_t   *text;
static lv_timer_t *status_timer;
static bool        showing_list;
static char        home_text[1400];
static char       *list_text;           /* built at the first Info, kept */

/* ---- the start page -------------------------------------------------------- */

static void make_home(void)
{
    snprintf(home_text, sizeof(home_text),
             "#00FF80 How to use it#\n"
             "Press #FFFFFF Press & Speak# (or the OpenVoiceCommand key, HMic F2 by default). "
             "After the high beep, say one command: the radio carries it out and shows what it "
             "did, and with Voice mode on it also says it. A low beep means it stopped listening.\n"
             "\n"
             "#00FF80 Try#\n"
             "\"forty meters\"   \"u s b\"   \"power five watts\"   \"what frequency\"   "
             "\"settings\"   \"close\"\n"
             "\n"
             "#00FF80 Good to know#\n"
             "English only. Recognition runs on the radio itself, without the internet. No "
             "command keys the transmitter. Letters are spoken one by one: \"u s b\", "
             "\"r t t y\". Settings > Voice: which microphone it uses and when it loads.\n"
             "\n"
             "#00FF80 Info# lists every command.\n"
             "\n"
             "Recogniser: %s",
             voice_cmd_status());
}

/* ---- the list of commands -------------------------------------------------- */

typedef struct {
    const char *word;           /* the token up to its first '_', or all of it */
    int         section;
} word_section_t;

enum {
    S_BANDS,
    S_MODES,
    S_WINDOWS,
    S_AUDIO,
    S_TX,
    S_DISPLAY,
    S_RADIO_LINKS,
    S_QUESTIONS,
    S_OTHER,
    S_COUNT
};

static const char *const section_title[S_COUNT] = {
    [S_BANDS] = "Bands and frequency",
    [S_MODES] = "Modes",
    [S_WINDOWS] = "Windows (say the name, or \"open\" and the name)",
    [S_AUDIO] = "Audio and receiving",
    [S_TX] = "Power, transmitting and VFO",
    [S_DISPLAY] = "Display",
    [S_RADIO_LINKS] = "WiFi and Bluetooth",
    [S_QUESTIONS] = "Questions and help",
    [S_OTHER] = "Other",
};

static const word_section_t words[] = {
    {"band", S_BANDS},     {"freq", S_BANDS},      {"FREQ", S_BANDS},   {"mem", S_BANDS},
    {"step", S_BANDS},     {"mode", S_MODES},      {"app", S_WINDOWS},  {"close", S_WINDOWS},
    {"vol", S_AUDIO},      {"mute", S_AUDIO},      {"sql", S_AUDIO},    {"filter", S_AUDIO},
    {"nr", S_AUDIO},       {"nb", S_AUDIO},        {"notch", S_AUDIO},  {"agc", S_AUDIO},
    {"att", S_AUDIO},      {"pre", S_AUDIO},       {"rfg", S_AUDIO},    {"rec", S_AUDIO},
    {"pwr", S_TX},         {"POWER", S_TX},        {"comp", S_TX},      {"alc", S_TX},
    {"atu", S_TX},         {"vox", S_TX},          {"split", S_TX},     {"rit", S_TX},
    {"xit", S_TX},         {"vfo", S_TX},          {"zoom", S_DISPLAY}, {"text", S_DISPLAY},
    {"screenshot", S_DISPLAY}, {"wifi", S_RADIO_LINKS}, {"bt", S_RADIO_LINKS},
    {"what", S_QUESTIONS}, {"s", S_QUESTIONS},     {"battery", S_QUESTIONS},
    {"help", S_QUESTIONS}, {"cancel", S_QUESTIONS},
};

static int section_of(const char *token)
{
    size_t n = strcspn(token, "_");

    for (size_t i = 0; i < sizeof(words) / sizeof(words[0]); i++) {
        if (strlen(words[i].word) == n && strncmp(token, words[i].word, n) == 0) {
            return words[i].section;
        }
    }
    return S_OTHER;
}

typedef struct {
    char *token;
    char *phrase;
} item_t;

/* Appends to a growing string. */
static void put(char **s, size_t *len, size_t *cap, const char *t)
{
    size_t n = strlen(t);

    if (*len + n + 1 > *cap) {
        *cap = (*len + n + 1) * 2;
        *s = realloc(*s, *cap);
    }
    memcpy(*s + *len, t, n + 1);
    *len += n;
}

/* The length of a token's base: "band_40" and "vol_15" have a number
 * after their last '_', and a series of them (bands, memories, volume
 * values) goes on one line; any other token is a base of its own. */
static size_t base_len(const char *token)
{
    const char *u = strrchr(token, '_');

    if (u && u[1] && strspn(u + 1, "0123456789") == strlen(u + 1)) {
        return (size_t)(u - token);
    }
    return strlen(token);
}

static bool same_base(const char *a, const char *b)
{
    size_t n = base_len(a);

    return n == base_len(b) && strncmp(a, b, n) == 0;
}

/* Whether the token has a phrase that does not start with "open ". */
static bool has_plain(const item_t *items, size_t n, const char *token)
{
    for (size_t i = 0; i < n; i++) {
        if (strcmp(items[i].token, token) == 0 && strncmp(items[i].phrase, "open ", 5) != 0) {
            return true;
        }
    }
    return false;
}

/* "token<TAB>phrase" lines into the text of the window: one line for each
 * token, its phrases after one another; "open X" left out when "X" is
 * there (the section title says it). */
static char *build_list(char *raw)
{
    item_t *items = NULL;
    size_t  n = 0;
    size_t  cap_items = 0;
    char   *s = NULL;
    size_t  len = 0;
    size_t  cap = 0;
    char   *save = NULL;

    for (char *l = strtok_r(raw, "\n", &save); l; l = strtok_r(NULL, "\n", &save)) {
        char *tab = strchr(l, '\t');

        if (!tab || tab == l || !tab[1]) {
            continue;
        }
        *tab = '\0';
        if (n == cap_items) {
            cap_items = cap_items ? cap_items * 2 : 128;
            items = realloc(items, cap_items * sizeof(items[0]));
        }
        items[n].token = l;
        items[n].phrase = tab + 1;
        n++;
    }

    put(&s, &len, &cap, "");
    for (int sec = 0; sec < S_COUNT; sec++) {
        bool titled = false;

        for (size_t i = 0; i < n; i++) {
            bool first = true;

            if (section_of(items[i].token) != sec) {
                continue;
            }
            /* the first item of this token, or of its series, gathers the rest */
            for (size_t j = 0; j < i; j++) {
                first &= !same_base(items[j].token, items[i].token);
            }
            if (!first) {
                continue;
            }
            if (!titled) {
                put(&s, &len, &cap, len ? "\n#00FF80 " : "#00FF80 ");
                put(&s, &len, &cap, section_title[sec]);
                put(&s, &len, &cap, "#\n");
                titled = true;
            }
            /* FREQ and POWER are examples, one a line */
            bool one_a_line = strcmp(items[i].token, "FREQ") == 0 ||
                              strcmp(items[i].token, "POWER") == 0;
            bool plain = has_plain(items, n, items[i].token);
            bool started = false;

            for (size_t j = i; j < n; j++) {
                bool series;

                if (!same_base(items[j].token, items[i].token)) {
                    continue;
                }
                if (plain && strncmp(items[j].phrase, "open ", 5) == 0) {
                    continue;
                }
                series = strcmp(items[j].token, items[i].token) != 0;
                put(&s, &len, &cap,
                    started ? (one_a_line ? "\n" : series ? ",   " : "   /   ") : "");
                put(&s, &len, &cap, items[j].phrase);
                started = true;
            }
            if (strcmp(items[i].token, "POWER") == 0) {
                put(&s, &len, &cap, "   (milliwatts)\n"
                                    "power and a value: 0.1 to 10 watts, or 100 to 2000 "
                                    "milliwatts");
            } else if (strcmp(items[i].token, "FREQ") == 0) {
                put(&s, &len, &cap, "\nfrequency and the digits in kilohertz, "
                                    "\"point\" for the decimal point");
            }
            put(&s, &len, &cap, "\n");
        }
    }
    free(items);
    return s;
}

static const char *list(void)
{
    if (!list_text) {
        char *raw = voice_cmd_list();

        if (raw) {
            list_text = build_list(raw);
            free(raw);
        }
    }
    return list_text ? list_text
                     : "#FF4040 No list of commands#\n"
                       "It comes from OpenVoiceCommand, which is not installed in this image, "
                       "or is too old for it.";
}

/* ---- the window ------------------------------------------------------------ */

static void show(const char *t)
{
    lv_label_set_text_static(text, t);
    lv_obj_scroll_to_y(body, 0, LV_ANIM_OFF);
}

static void scroll(int dir)
{
    lv_coord_t step = STEP_LINES * lv_font_get_line_height(&sony_22);
    lv_coord_t room = dir > 0 ? lv_obj_get_scroll_bottom(body) : lv_obj_get_scroll_y(body);

    if (room > step) {
        room = step;
    }
    if (room > 0) {
        lv_obj_scroll_by(body, 0, -dir * room, LV_ANIM_OFF);
    }
}

static void status_timer_cb(lv_timer_t *t)
{
    static char shown[96];
    const char *now = voice_cmd_status();

    (void)t;
    if (showing_list || strcmp(now, shown) == 0) {
        return;
    }
    snprintf(shown, sizeof(shown), "%s", now);
    make_home();
    lv_label_set_text_static(text, home_text);
}

static void construct_cb(lv_obj_t *parent)
{
    lv_obj_t *title;

    dialog.obj = dialog_init(parent);
    lv_obj_update_layout(dialog.obj);
    showing_list = false;

    title = lv_label_create(dialog.obj);
    lv_obj_set_style_text_font(title, &sony_22, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(C_TITLE), 0);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 18, 8);
    lv_label_set_text_static(title, "OpenVoiceCommand");

    body = lv_obj_create(dialog.obj);
    lv_obj_remove_style_all(body);
    lv_obj_set_size(body, lv_pct(100), lv_obj_get_height(dialog.obj) - TITLE_H - 10);
    lv_obj_align(body, LV_ALIGN_TOP_MID, 0, TITLE_H);
    lv_obj_set_style_pad_hor(body, 18, 0);
    lv_obj_set_scroll_dir(body, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(body, LV_SCROLLBAR_MODE_AUTO);

    text = lv_label_create(body);
    lv_obj_set_width(text, lv_pct(100));
    lv_label_set_long_mode(text, LV_LABEL_LONG_WRAP);
    lv_label_set_recolor(text, true);
    lv_obj_set_style_text_font(text, &sony_22, 0);
    lv_obj_set_style_text_color(text, lv_color_hex(C_TEXT), 0);

    make_home();
    show(home_text);

    lv_group_add_obj(keyboard_group, dialog.obj);
    lv_group_focus_obj(dialog.obj);
    lv_group_set_editing(keyboard_group, true);
    lv_obj_add_event_cb(dialog.obj, key_cb, LV_EVENT_KEY, NULL);
    status_timer = lv_timer_create(status_timer_cb, 500, NULL);
}

static void destruct_cb(void)
{
    if (status_timer) {
        lv_timer_del(status_timer);
        status_timer = NULL;
    }
}

static void key_cb(lv_event_t *e)
{
    uint32_t key = *((uint32_t *)lv_event_get_param(e));

    switch (key) {
        case LV_KEY_ESC:
            dialog_destruct();
            break;

        case LV_KEY_UP:
        case LV_KEY_LEFT:
            scroll(-1);
            break;

        case LV_KEY_DOWN:
        case LV_KEY_RIGHT:
            scroll(1);
            break;

        case KEY_VOL_LEFT_EDIT:
        case KEY_VOL_LEFT_SELECT:
            radio_change_vol(-1);
            break;

        case KEY_VOL_RIGHT_EDIT:
        case KEY_VOL_RIGHT_SELECT:
            radio_change_vol(1);
            break;
    }
}

static void rotary_cb(int32_t diff, uint16_t dt)
{
    (void)dt;
    scroll(diff > 0 ? 1 : -1);
}

static void speak_cb(button_data_t *data)
{
    (void)data;
    voice_cmd_action();
}

static const char *info_label(void)
{
    return showing_list ? "How to\nuse it" : "Info";
}

static void info_cb(button_data_t *data)
{
    showing_list = !showing_list;
    if (showing_list) {
        show(list());
    } else {
        make_home();
        show(home_text);
    }
    buttons_refresh(data);
}
