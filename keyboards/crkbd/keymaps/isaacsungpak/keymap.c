/*
Copyright 2019 @foostan
Copyright 2020 Drashna Jaelre <@drashna>

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#include QMK_KEYBOARD_H
#include <string.h>
#include "transactions.h"
#include "eyes.h"

// ========================INPUTS========================

enum tap_dances {
    TD_SHIFT_CAPS,
    TD_CTRL_ALT,
};

// Ctrl/Alt tap dance: Ctrl goes down the moment the key is pressed (no tap-dance delay).
// Tap then press-and-hold within the tapping term = LALT, held until release.
// td_ctrl_alt_is_alt also makes the key glow while Alt is held.
static bool td_ctrl_alt_is_alt = false;

static void td_ctrl_alt_each_tap(tap_dance_state_t *state, void *user_data) {
    if (state->count == 1) {
        register_code(KC_LCTL);
    } else if (state->count == 2) {
        unregister_code(KC_LCTL);  // already released by the first tap; this is a safety net
        register_code(KC_LALT);
        td_ctrl_alt_is_alt = true;
        state->finished = true;
    }
}

// Release Ctrl as soon as the key comes up, instead of waiting for the tapping term to run out.
static void td_ctrl_alt_each_release(tap_dance_state_t *state, void *user_data) {
    if (state->count == 1) unregister_code(KC_LCTL);
}

static void td_ctrl_alt_reset(tap_dance_state_t *state, void *user_data) {
    unregister_code(KC_LCTL);
    if (td_ctrl_alt_is_alt) {
        unregister_code(KC_LALT);
        td_ctrl_alt_is_alt = false;
    }
}

// OLED eyes animation: one step counter per half, 0-7.
// [0] = left half, [1] = right half. Only the USB (master) half sees keypresses,
// so it counts for both halves and sends the counts to the other half below.
static uint8_t eyes_step[2] = {0, 0};

// ---- sync state to the non-USB half so its LEDs and OLED can show it ----
typedef struct {
    uint8_t alt;           // td_ctrl_alt_is_alt
    uint8_t eyes_step[2];  // eyes_step
} user_sync_t;

static void sync_state_slave_handler(uint8_t in_buflen, const void *in_data, uint8_t out_buflen, void *out_data) {
    if (in_buflen != sizeof(user_sync_t)) return;
    const user_sync_t *in = (const user_sync_t *)in_data;
    td_ctrl_alt_is_alt = in->alt;
    eyes_step[0]       = in->eyes_step[0];
    eyes_step[1]       = in->eyes_step[1];
}

void keyboard_post_init_user(void) {
    transaction_register_rpc(USER_SYNC_STATE, sync_state_slave_handler);
}

void housekeeping_task_user(void) {
    if (!is_keyboard_master()) return;

    static user_sync_t last_sent = {0};
    static uint32_t    last_sync = 0;
    user_sync_t now = {
        .alt       = td_ctrl_alt_is_alt,
        .eyes_step = {eyes_step[0], eyes_step[1]},
    };
    // send on change, and resend periodically in case a transfer was dropped
    if (memcmp(&now, &last_sent, sizeof(now)) != 0 || timer_elapsed32(last_sync) > 500) {
        if (transaction_rpc_send(USER_SYNC_STATE, sizeof(now), &now)) {
            last_sent = now;
            last_sync = timer_read32();
        }
    }
}

bool process_record_user(uint16_t keycode, keyrecord_t *record) {
    if (record->event.pressed) {
        // Rows 0 to MATRIX_ROWS/2 - 1 are the left half; the rest are the right half.
        uint8_t half = record->event.key.row < MATRIX_ROWS / 2 ? 0 : 1;
        eyes_step[half] = (eyes_step[half] + 1) & 7;  // 8-step cycle: 0-1-0-2-0-3-0-4
    }
    return true;
}

tap_dance_action_t tap_dance_actions[] = {
    [TD_SHIFT_CAPS] = ACTION_TAP_DANCE_DOUBLE(KC_LSFT, KC_CAPS),
    [TD_CTRL_ALT] = ACTION_TAP_DANCE_FN_ADVANCED_WITH_RELEASE(td_ctrl_alt_each_tap, td_ctrl_alt_each_release, NULL, td_ctrl_alt_reset),
};

uint16_t get_tapping_term(uint16_t keycode, keyrecord_t *record) {
    // Allow a comfortable double tap on the tap dances without changing TT(4)'s timing.
    switch (keycode) {
        case TD(TD_SHIFT_CAPS):
            return 150;
        case TD(TD_CTRL_ALT):
            return 100;  // window for the second press that turns the key into Alt
        default:
            return TAPPING_TERM;
    }
}

const uint16_t PROGMEM keymaps[][MATRIX_ROWS][MATRIX_COLS] = {
    // Layer 0: Base
    [0] = LAYOUT_split_3x6_3(
        KC_TAB,            KC_Q,    KC_W,    KC_E,    KC_R,    KC_T,         KC_Y,    KC_U,    KC_I,    KC_O,    KC_P,    KC_BSPC,
        TD(TD_SHIFT_CAPS), KC_A,    KC_S,    KC_D,    KC_F,    KC_G,         KC_H,    KC_J,    KC_K,    KC_L,    KC_SCLN, KC_ENT,
        TD(TD_CTRL_ALT),   KC_Z,    KC_X,    KC_C,    KC_V,    KC_B,         KC_N,    KC_M,    KC_COMM, KC_DOT,  KC_SLSH, KC_ESC,
                                             KC_LGUI, KC_SPC,  MO(1),        MO(2),   KC_SPC,  TT(4)
    ),

    // Layer 1: Symbols
    [1] = LAYOUT_split_3x6_3(
        KC_TAB,            KC_AT,   KC_HASH, KC_LBRC, KC_LT,   KC_UNDS,      KC_EQL,  KC_GT,   KC_RBRC, KC_DLR,  KC_PERC, KC_BSPC,
        TD(TD_SHIFT_CAPS), KC_MINS, KC_BSLS, KC_LCBR, KC_LPRN, KC_ASTR,      KC_AMPR, KC_RPRN, KC_RCBR, KC_PIPE, KC_PLUS, KC_ENT,
        TD(TD_CTRL_ALT),   KC_LALT, KC_GRV,  KC_EXLM, KC_SCLN, KC_QUOT,      KC_DQUO, KC_COLN, KC_QUES, KC_TILD, KC_DEL,  KC_ESC,
                                             KC_LGUI, KC_SPC,  KC_TRNS,      MO(3),   KC_SPC,  TT(4)
    ),

    // Layer 2: Symbols
    [2] = LAYOUT_split_3x6_3(
        KC_TAB,            KC_AT,   KC_HASH, KC_LBRC, KC_LT,   KC_UNDS,      KC_EQL,  KC_GT,   KC_RBRC, KC_DLR,  KC_PERC, KC_BSPC,
        TD(TD_SHIFT_CAPS), KC_MINS, KC_BSLS, KC_LCBR, KC_LPRN, KC_ASTR,      KC_AMPR, KC_RPRN, KC_RCBR, KC_PIPE, KC_PLUS, KC_ENT,
        TD(TD_CTRL_ALT),   KC_LALT, KC_GRV,  KC_EXLM, KC_SCLN, KC_QUOT,      KC_DQUO, KC_COLN, KC_QUES, KC_TILD, KC_DEL,  KC_ESC,
                                             KC_LGUI, KC_SPC,  MO(3),        KC_TRNS, KC_SPC,  TT(4)
    ),

    // Layer 3: Numbers
    [3] = LAYOUT_split_3x6_3(
        KC_TAB,            KC_F1,   KC_F2,   KC_F3,   KC_F4,   KC_F5,        KC_1,    KC_2,    KC_3,    KC_4,    KC_5,    KC_BSPC,
        TD(TD_SHIFT_CAPS), KC_F6,   KC_F7,   KC_F8,   KC_F9,   KC_F10,       KC_6,    KC_7,    KC_8,    KC_9,    KC_0,    KC_ENT,
        TD(TD_CTRL_ALT),   KC_LALT, KC_D,    KC_F11,  KC_F12,  KC_PGDN,      KC_PGUP, KC_VOLD, KC_VOLU, MO(5),   KC_DEL,  KC_ESC,
                                             KC_LGUI, KC_SPC,  KC_TRNS,      KC_TRNS, KC_SPC,  TT(4)
    ),

    // Layer 4: Arrows
    [4] = LAYOUT_split_3x6_3(
        KC_TAB,            KC_Q,    KC_W,    KC_E,    KC_R,    KC_T,         KC_INS,  KC_DEL,  KC_I,    KC_O,    KC_P,    KC_BSPC,
        TD(TD_SHIFT_CAPS), KC_A,    KC_S,    KC_D,    KC_F,    KC_G,         KC_LEFT, KC_DOWN, KC_UP,   KC_RGHT, KC_HOME, KC_ENT,
        TD(TD_CTRL_ALT),   KC_Z,    KC_X,    KC_C,    KC_V,    KC_B,         KC_N,    KC_M,    KC_COMM, KC_DOT,  KC_SLSH, KC_ESC,
                                             KC_LGUI, KC_SPC,  MO(1),        MO(3),   KC_SPC,  KC_TRNS
    ),

    // Layer 5: Lighting
    [5] = LAYOUT_split_3x6_3(
        KC_TAB,            BL_TOGG, BL_STEP, BL_BRTG, BL_DOWN, BL_UP,        BL_UP,   BL_DOWN, BL_BRTG, BL_STEP, BL_TOGG, KC_BSPC,
        TD(TD_SHIFT_CAPS), RM_TOGG, RM_PREV, RM_NEXT, RM_HUED, RM_HUEU,      RM_SATD, RM_SATU, RM_VALD, RM_VALU, KC_SCLN, KC_ENT,
        TD(TD_CTRL_ALT),   UG_SPDD, UG_SPDU, KC_C,    KC_V,    KC_B,         KC_N,    KC_M,    KC_COMM, KC_DOT,  KC_SLSH, KC_ESC,
                                             KC_LGUI, KC_SPC,  KC_NO,        KC_NO,   KC_SPC,  KC_NO
    ),
};

// ========================LIGHTS========================

#ifdef RGB_MATRIX_ENABLE
// color names; '___' means "no override; show the normal effect"
enum { ___, RED, GRN, BLU, YEL, PUR, CYN, WHT };

static const uint8_t palette[][3] = {
    [___] = {0, 0, 0},
    [RED] = {RGB_RED},    [GRN] = {RGB_GREEN}, [BLU] = {RGB_BLUE},
    [YEL] = {RGB_YELLOW}, [PUR] = {RGB_PURPLE}, [CYN] = {RGB_CYAN},
    [WHT] = {RGB_WHITE},
};

// TODO: configure layer colors
const uint8_t PROGMEM ledmap[][MATRIX_ROWS][MATRIX_COLS] = {
    // skip base layer
    // symbols
    [1] = LAYOUT_split_3x6_3(
        ___, BLU, BLU, GRN, GRN, PUR,      PUR, GRN, GRN, BLU, BLU, ___,
        ___, PUR, BLU, GRN, GRN, PUR,      PUR, GRN, GRN, BLU, PUR, ___,
        ___, YEL, BLU, BLU, BLU, BLU,      BLU, BLU, BLU, BLU, YEL, ___,
                       ___, ___, RED,      ___, ___, ___
    ),
    // symbols
    [2] = LAYOUT_split_3x6_3(
        ___, BLU, BLU, GRN, GRN, PUR,      PUR, GRN, GRN, BLU, BLU, ___,
        ___, PUR, BLU, GRN, GRN, PUR,      PUR, GRN, GRN, BLU, PUR, ___,
        ___, YEL, BLU, BLU, BLU, BLU,      BLU, BLU, BLU, BLU, YEL, ___,
                       ___, ___, ___,      RED, ___, ___
    ),
    // numbers
    [3] = LAYOUT_split_3x6_3(
        ___, GRN, GRN, GRN, GRN, GRN,      YEL, YEL, YEL, YEL, YEL, ___,
        ___, GRN, GRN, GRN, GRN, GRN,      YEL, YEL, YEL, YEL, YEL, ___,
        ___, ___, ___, GRN, GRN, CYN,      CYN, WHT, WHT, BLU, ___, ___,
                       ___, ___, RED,      RED, ___, ___
    ),
    // arrows
    [4] = LAYOUT_split_3x6_3(
        ___, ___, ___, ___, ___, ___,      BLU, BLU, ___, ___, ___, ___,
        ___, ___, ___, ___, ___, ___,      GRN, GRN, GRN, GRN, PUR, ___,
        ___, ___, ___, ___, ___, ___,      ___, ___, ___, ___, ___, ___,
                       ___, ___, ___,      ___, ___, RED
    ),
    // color mgmt
    [5] = LAYOUT_split_3x6_3(
        ___, ___, ___, ___, ___, ___,      ___, ___, ___, ___, ___, ___,
        ___, ___, ___, ___, ___, ___,      ___, ___, ___, ___, ___, ___,
        ___, ___, ___, ___, ___, ___,      ___, ___, ___, ___, ___, ___,
                       ___, ___, ___,      ___, ___, ___
    ),
};

bool rgb_matrix_indicators_advanced_user(uint8_t led_min, uint8_t led_max) {
    // per-layer color
    uint8_t layer = get_highest_layer(layer_state);
    if (layer >= ARRAY_SIZE(ledmap)) return false;

    uint8_t v = rgb_matrix_get_val();  // respect the brightness set with RM_VALU/RM_VALD
    for (uint8_t row = 0; row < MATRIX_ROWS; row++) {
        for (uint8_t col = 0; col < MATRIX_COLS; col++) {
            uint8_t i = g_led_config.matrix_co[row][col];
            if (i == NO_LED || i < led_min || i >= led_max) continue;

            uint8_t c = pgm_read_byte(&ledmap[layer][row][col]);
            if (c == ___) continue;

            rgb_matrix_set_color(i, palette[c][0] * v / 255,
                                    palette[c][1] * v / 255,
                                    palette[c][2] * v / 255);
        }
    }

    // caps lock highlighting when on
    if (host_keyboard_led_state().caps_lock) {
        uint8_t i = g_led_config.matrix_co[1][0];   // left Shift: row 1, col 0
        if (i != NO_LED && i >= led_min && i < led_max) {
            // this is where the shift highlight color is set
            rgb_matrix_set_color(i, RGB_RED);
        }
    }

    // Ctrl/Alt tap dance highlighting while held as LALT
    if (td_ctrl_alt_is_alt) {
        uint8_t i = g_led_config.matrix_co[2][0];   // left Ctrl: row 2, col 0
        if (i != NO_LED && i >= led_min && i < led_max) {
            rgb_matrix_set_color(i, RGB_RED);
        }
    }

    return false;
}
#endif

// ========================OLED========================

#ifdef OLED_ENABLE
oled_rotation_t oled_init_user(oled_rotation_t rotation) {
    // Portrait mode, same rotation on both halves (90 showed the image upside down on the right).
    return OLED_ROTATION_270;
}

// Step 0-7 -> frame: even steps show frame 0, odd steps show frames 1, 2, 3, 4.
static uint8_t eyes_frame(uint8_t step) {
    return (step & 1) ? (step >> 1) + 1 : 0;
}

static void draw_pages(const char *data, uint8_t first_page, uint8_t page_count) {
    uint16_t start = (uint16_t)first_page * 32;  // 32 bytes per page in portrait mode
    uint16_t len   = (uint16_t)page_count * 32;
    for (uint16_t i = 0; i < len; i++) {
        oled_write_raw_byte(pgm_read_byte(data + i), start + i);
    }
}

bool oled_task_user(void) {
    static uint8_t drawn = 0xFF;  // frame currently on screen; 0xFF = nothing yet
    uint8_t frame = eyes_frame(eyes_step[is_keyboard_left() ? 0 : 1]);

    if (frame != drawn) {
        draw_pages(eyes_base, EYES_FIRST_PAGE, EYES_PAGE_COUNT);  // all eyes open
        if (frame > 0) {
            const eyes_patch_t *p = &eyes_patches[frame - 1];       // close one eye
            draw_pages(p->data, p->first_page, p->page_count);
        }
        drawn = frame;
    }
    return false;  // skip the keyboard's built-in OLED drawing
}
#endif
