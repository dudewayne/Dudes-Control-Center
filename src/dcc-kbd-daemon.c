// SPDX-License-Identifier: GPL-2.0-only
/*
 * dcc-kbd-daemon.c
 * Keyboard Backlight Control Daemon for Dudes Control Center
 * Runs as a systemd service and provides IPC via Unix socket
 */

#define _POSIX_C_SOURCE 200809L
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <errno.h>
#include <time.h>
#include <sys/time.h>

#include "dcc-kbd-common.h"
#include "dcc-log.h"
#include "dcc-secure.h"

#define PROGRAM_NAME "dcc-kbd-daemon"

/* Global state */
static volatile sig_atomic_t g_running = 1;
static int server_fd = -1;

/* Signal handlers only set flags: logging (stdio, localtime, locks) is not
 * async-signal-safe and could deadlock the daemon on shutdown. */
static volatile sig_atomic_t g_stop_signal = 0;
static volatile sig_atomic_t g_got_sighup = 0;

static void on_sigint(int sig) {
    g_stop_signal = sig;
    g_running = 0;
}

static void on_sighup(int sig) {
    (void)sig;
    g_got_sighup = 1;
}

/* Copy the text up to the next delimiter (all the rest if last) and return
 * what follows it, NULL at the end. An argument that is missing stays empty
 * (1.52.7: it used to repeat the one before). */
static const char *next_field(const char *pos, const char *delim, char *out, size_t size, int last) {
    const char *sep = last ? NULL : strstr(pos, delim);
    size_t len = sep ? (size_t)(sep - pos) : strlen(pos);
    if (len >= size) len = size - 1;
    memcpy(out, pos, len);
    out[len] = '\0';
    return sep ? sep + strlen(delim) : NULL;
}

/* A whole number from lo to hi, nothing else (1.52.7: text counted as 0) */
static int arg_int(const char *text, int lo, int hi, int *out) {
    char *end = NULL;
    long v = strtol(text, &end, 10);
    if (end == text || *end || v < lo || v > hi) return -1;
    *out = (int)v;
    return 0;
}

#define BAD_PROFILE_NAME "ERROR Invalid profile name: 1 to %d bytes expected\n", KBD_PROFILE_NAME_MAX - 1

/* Three arguments 0-255 */
static int arg_rgb(const char *rs, const char *gs, const char *bs, uint8_t *r, uint8_t *g, uint8_t *b) {
    int v[3];
    if (arg_int(rs, 0, 255, &v[0]) != 0 || arg_int(gs, 0, 255, &v[1]) != 0 || arg_int(bs, 0, 255, &v[2]) != 0)
        return -1;
    *r = (uint8_t)v[0]; *g = (uint8_t)v[1]; *b = (uint8_t)v[2];
    return 0;
}

/* Parse command from client */
static int handle_command(const char *cmd, char *response, size_t resp_size) {
    char cmd_copy[KBD_MAX_CMD_LEN];
    strncpy(cmd_copy, cmd, sizeof(cmd_copy) - 1);
    cmd_copy[sizeof(cmd_copy) - 1] = '\0';

    /* Remove trailing newline */
    size_t len = strlen(cmd_copy);
    if (len > 0 && cmd_copy[len - 1] == '\n') {
        cmd_copy[len - 1] = '\0';
    }

    /* Parse command using :: as delimiter to support zone names with spaces */
    char action[32] = "";
    char arg1[KBD_MAX_CMD_LEN] = "";
    char arg2[KBD_MAX_CMD_LEN] = "";
    char arg3[64] = "";
    char arg4[64] = "";

    {
        struct { char *buf; size_t size; } field[] = {
            { action, sizeof action }, { arg1, sizeof arg1 }, { arg2, sizeof arg2 },
            { arg3, sizeof arg3 }, { arg4, sizeof arg4 } };
        const char *delim = strstr(cmd_copy, "::") ? "::" : " ";
        const char *pos = cmd_copy;
        for (size_t i = 0; pos && i < sizeof field / sizeof field[0]; i++)
            pos = next_field(pos, delim, field[i].buf, field[i].size, i + 1 == sizeof field / sizeof field[0]);
    }

    /* Read-only polling commands (the GUI asks regularly) only at DEBUG level */
    int quiet = strcmp(action, "STATUS") == 0 || strcmp(action, "PING") == 0 ||
                strcmp(action, "GET_ZONES") == 0 || strncmp(action, "LIST_", 5) == 0 ||
                strncmp(action, "GET_", 4) == 0;
    if (quiet)
        LOG_DEBUG("[KBD_DAEMON] Received command: '%s' args='%s'", action, arg1);
    else
        LOG_INFO("[KBD_DAEMON] Received command: '%s' args='%s' '%s' '%s' '%s'",
                  action, arg1, arg2, arg3, arg4);

    const KbdLedState *state = kbd_led_get_state();

    /* Command: STATUS */
    if (strcmp(action, "STATUS") == 0) {
        int led_count = get_led_count();
        snprintf(response, resp_size,
            "STATUS OK\n"
            "LED_COUNT=%d\n"
            "GLOBAL_R=%u\n"
            "GLOBAL_G=%u\n"
            "GLOBAL_B=%u\n"
            "MODE=%d\n"
            "IS_ON=%d\n"
            "BRIGHTNESS=%d\n"
            "BRIGHTNESS_MAX=%d\n"
            "EFFECTS=%d\n"
            "KBD_TYPE=%s\n"
            "KBD_DRIVER=%s\n",
            led_count,
            state->global_r,
            state->global_g,
            state->global_b,
            state->mode,
            state->is_on, kbd_hw_brightness_get(), kbd_hw_brightness_max(), kbd_fx_running(),
            kbd_kind_name(kbd_led_kind()), kbd_led_driver());
        return 0;
    }

    /* Command: SET_COLOR <R> <G> <B> */
    if (strcmp(action, "SET_COLOR") == 0) {
        uint8_t r, g, b;
        if (arg_rgb(arg1, arg2, arg3, &r, &g, &b) != 0) {
            snprintf(response, resp_size, "ERROR Invalid color: three numbers from 0 to 255 expected\n");
            return -1;
        }

        LOG_INFO("[KBD_DAEMON] SET_COLOR: RGB(%u, %u, %u)", r, g, b);

        if (set_all_leds_color(r, g, b) == 0) {
            kbd_led_set_power((r != 0 || g != 0 || b != 0));
            kbd_led_set_mode(KBD_LED_MODE_STATIC);
            snprintf(response, resp_size, "OK Color set to %u,%u,%u\n", r, g, b);
            return 0;
        } else {
            snprintf(response, resp_size, "ERROR Failed to set color\n");
            return -1;
        }
    }

    /* Command: SET_ALL_LEDS <R> <G> <B> */
    if (strcmp(action, "SET_ALL_LEDS") == 0) {
        uint8_t r, g, b;
        if (arg_rgb(arg1, arg2, arg3, &r, &g, &b) != 0) {
            snprintf(response, resp_size, "ERROR Invalid color: three numbers from 0 to 255 expected\n");
            return -1;
        }

        LOG_INFO("[KBD_DAEMON] SET_ALL_LEDS: RGB(%u, %u, %u)", r, g, b);

        if (set_all_leds_with_brightness(r, g, b) == 0) {
            kbd_led_set_power((r != 0 || g != 0 || b != 0));
            kbd_led_set_mode(KBD_LED_MODE_STATIC);
            snprintf(response, resp_size, "OK All LEDs set to %u,%u,%u\n", r, g, b);
            return 0;
        } else {
            snprintf(response, resp_size, "ERROR Failed to set LED colors\n");
            return -1;
        }
    }

    /* Command: SET_ALL_ZONES_COLOR <R> <G> <B> */
    if (strcmp(action, "SET_ALL_ZONES_COLOR") == 0) {
        uint8_t r, g, b;
        if (arg_rgb(arg1, arg2, arg3, &r, &g, &b) != 0) {
            snprintf(response, resp_size, "ERROR Invalid color: three numbers from 0 to 255 expected\n");
            return -1;
        }

        LOG_INFO("[KBD_DAEMON] SET_ALL_ZONES_COLOR: RGB(%u, %u, %u)", r, g, b);

        if (set_all_zones_color(r, g, b) == 0) {
            kbd_led_set_power((r != 0 || g != 0 || b != 0));
            kbd_led_set_mode(KBD_LED_MODE_STATIC);
            snprintf(response, resp_size, "OK All zones set to %u,%u,%u\n", r, g, b);
            return 0;
        } else {
            snprintf(response, resp_size, "ERROR Failed to set zone colors\n");
            return -1;
        }
    }

    /* Command: SET_COLOR_RGB <R,G,B or #RRGGBB> */
    if (strcmp(action, "SET_COLOR_RGB") == 0) {
        uint8_t r, g, b;
        if (parse_rgb(arg1, &r, &g, &b) != 0) {
            snprintf(response, resp_size, "ERROR Invalid color format: %s\n", arg1);
            return -1;
        }

        if (set_all_leds_color(r, g, b) == 0) {
            kbd_led_set_power((r != 0 || g != 0 || b != 0));
            kbd_led_set_mode(KBD_LED_MODE_STATIC);
            snprintf(response, resp_size, "OK Color set to %s\n", arg1);
            return 0;
        } else {
            snprintf(response, resp_size, "ERROR Failed to set color\n");
            return -1;
        }
    }

    /* Command: TURN_OFF */
    if (strcmp(action, "TURN_OFF") == 0) {
        if (turn_off_all_leds() == 0) {
            kbd_led_set_power(0);
            kbd_led_set_mode(KBD_LED_MODE_OFF);
            snprintf(response, resp_size, "OK All LEDs turned off\n");
            return 0;
        } else {
            snprintf(response, resp_size, "ERROR Failed to turn off LEDs\n");
            return -1;
        }
    }

    /* Command: TURN_ON - restore the current colors (white if there are none) */
    if (strcmp(action, "TURN_ON") == 0) {
        if (kbd_has_colors() && apply_zones() == 0) {
            kbd_led_set_power(1);
            kbd_led_set_mode(KBD_LED_MODE_STATIC);
            snprintf(response, resp_size, "OK All LEDs turned on (%d zones)\n", g_num_zones);
            return 0;
        }
        if (set_all_leds_color(255, 255, 255) == 0) {
            kbd_led_set_power(1);
            kbd_led_set_mode(KBD_LED_MODE_STATIC);
            snprintf(response, resp_size, "OK All LEDs turned on (white)\n");
            return 0;
        } else {
            snprintf(response, resp_size, "ERROR Failed to turn on LEDs\n");
            return -1;
        }
    }

    /* Command: LIST_LEDS */
    if (strcmp(action, "LIST_LEDS") == 0) {
        int led_count = get_led_count();
        snprintf(response, resp_size, "LED_LIST_START COUNT=%d\n", led_count);

        static const char end_marker[] = "LED_LIST_END\n";
        if (resp_size <= sizeof(end_marker)) return -1;
        const size_t limit = resp_size - sizeof(end_marker);

        size_t offset = strlen(response);
        if (offset >= limit) offset = 0;
        for (int i = 0; i < led_count; i++) {
            char line[KBD_LED_NAME_MAX + 32];
            int written = snprintf(line, sizeof(line), "LED %d %s %d\n",
                                   i, state->leds[i].name, state->leds[i].max_brightness);
            if (written < 0 || (size_t)written >= sizeof(line) || offset + (size_t)written >= limit) break;
            memcpy(response + offset, line, (size_t)written);
            offset += (size_t)written;
        }

        /* offset < limit, so the marker and its NUL always fit */
        memcpy(response + offset, end_marker, sizeof(end_marker));
        return 0;
    }

    /* Command: GET_CURRENT_COLOR */
    if (strcmp(action, "GET_CURRENT_COLOR") == 0) {
        snprintf(response, resp_size, "CURRENT_COLOR R=%u G=%u B=%u\n",
            state->global_r, state->global_g, state->global_b);
        return 0;
    }

    /* Command: GET_BRIGHTNESS -> "BRIGHTNESS <level> MAX <max>" */
    if (strcmp(action, "GET_BRIGHTNESS") == 0) {
        snprintf(response, resp_size, "BRIGHTNESS %d MAX %d\n", kbd_hw_brightness_get(), kbd_hw_brightness_max());
        return 0;
    }

    /* Command: SET_BRIGHTNESS <level 0..max> (keyboard hardware brightness) */
    if (strcmp(action, "SET_BRIGHTNESS") == 0) {
        char *end = NULL;
        long level = strtol(arg1, &end, 10);
        if (end == arg1 || level < 0) {
            snprintf(response, resp_size, "ERROR Invalid brightness: %s\n", arg1);
            return -1;
        }
        if (kbd_hw_brightness_set((int)level) == 0) {
            snprintf(response, resp_size, "OK Brightness %d of %d\n", kbd_hw_brightness_get(), kbd_hw_brightness_max());
            return 0;
        }
        snprintf(response, resp_size, "ERROR Failed to set brightness\n");
        return -1;
    }

    /* Command: PING */
    if (strcmp(action, "PING") == 0) {
        snprintf(response, resp_size, "PONG\n");
        return 0;
    }

    /* Command: TEST_LED <led_id> */
    if (strcmp(action, "TEST_LED") == 0) {
        int led_id = 0;
        if (arg_int(arg1, 0, KBD_MAX_LEDS - 1, &led_id) != 0) {
            snprintf(response, resp_size, "ERROR Invalid LED ID: %s\n", arg1);
            return -1;
        }
        LOG_INFO("[KBD_DAEMON] TEST_LED: LED %d", led_id);

        if (!state) {
            snprintf(response, resp_size, "ERROR LED subsystem not initialized\n");
            return -1;
        }

        int led_count = get_led_count();
        if (led_id < 0 || led_id >= led_count) {
            snprintf(response, resp_size, "ERROR Invalid LED ID: %d (must be 0-%d)\n", led_id, led_count - 1);
            return -1;
        }

        if (set_led_color(state->leds[led_id].path, 0, 255, 255, state->leds[led_id].max_brightness) == 0) {
            snprintf(response, resp_size, "OK LED %d set to cyan\n", led_id);
            return 0;
        } else {
            snprintf(response, resp_size, "ERROR Failed to set LED %d\n", led_id);
            return -1;
        }
    }

    /* Command: SET_LED <led_id> <R> <G> <B> */
    if (strcmp(action, "SET_LED") == 0) {
        int led_id = 0;
        uint8_t r, g, b;
        if (arg_int(arg1, 0, KBD_MAX_LEDS - 1, &led_id) != 0) {
            snprintf(response, resp_size, "ERROR Invalid LED ID: %s\n", arg1);
            return -1;
        }
        if (arg_rgb(arg2, arg3, arg4, &r, &g, &b) != 0) {
            snprintf(response, resp_size, "ERROR Invalid color: three numbers from 0 to 255 expected\n");
            return -1;
        }

        LOG_INFO("[KBD_DAEMON] SET_LED: LED %d RGB(%u, %u, %u)", led_id, r, g, b);

        if (!state) {
            snprintf(response, resp_size, "ERROR LED subsystem not initialized\n");
            return -1;
        }

        int led_count = get_led_count();
        if (led_id < 0 || led_id >= led_count) {
            snprintf(response, resp_size, "ERROR Invalid LED ID: %d (must be 0-%d)\n", led_id, led_count - 1);
            return -1;
        }

        if (set_led_color(state->leds[led_id].path, r, g, b, state->leds[led_id].max_brightness) == 0) {
            snprintf(response, resp_size, "OK LED %d set to RGB(%u,%u,%u)\n", led_id, r, g, b);
            return 0;
        } else {
            snprintf(response, resp_size, "ERROR Failed to set LED %d\n", led_id);
            return -1;
        }
    }

    /* Command: CLEAR_LEDS */
    if (strcmp(action, "CLEAR_LEDS") == 0) {
        LOG_INFO("[KBD_DAEMON] CLEAR_LEDS");
        if (set_all_leds_color(0, 0, 0) == 0) {
            snprintf(response, resp_size, "OK All LEDs turned off\n");
            return 0;
        } else {
            snprintf(response, resp_size, "ERROR Failed to clear LEDs\n");
            return -1;
        }
    }

    /* === ZONE COMMANDS === */

    /* Command: SET_KEYS_COLOR::<R,G,B>::<led,led,...|all>
     * Per-key lighting: colors the listed LEDs and keeps the other keys. */
    if (strcmp(action, "SET_KEYS_COLOR") == 0) {
        uint8_t r, g, b;
        if (parse_rgb(arg1, &r, &g, &b) != 0) {
            snprintf(response, resp_size, "ERROR Invalid color format: %s\n", arg1);
            return -1;
        }
        int leds[KBD_MAX_LEDS];
        int n = 0;
        if (strcmp(arg2, "all") == 0) {
            n = -1;
        } else {
            char *save = NULL;
            for (char *t = strtok_r(arg2, ",", &save); t && n < KBD_MAX_LEDS; t = strtok_r(NULL, ",", &save)) {
                char *end = NULL;
                long v = strtol(t, &end, 10);
                if (end == t || v < 0 || v >= KBD_MAX_LEDS) continue;
                leds[n++] = (int)v;
            }
            if (n == 0) {
                snprintf(response, resp_size, "ERROR No valid LED indices\n");
                return -1;
            }
        }
        if (zone_assign_leds(leds, n, r, g, b) != 0 || apply_zones() != 0) {
            snprintf(response, resp_size, "ERROR Failed to set key colors\n");
            return -1;
        }
        kbd_led_set_power(1);
        kbd_led_set_mode(KBD_LED_MODE_STATIC);
        snprintf(response, resp_size, "OK %s set to %u,%u,%u (%d zones)\n",
                 n < 0 ? "All keys" : "Keys", r, g, b, g_num_zones);
        return 0;
    }

    /* Command: CREATE_ZONE <name> <key_indices_csv> <R,G,B> [is_preset] */
    if (strcmp(action, "CREATE_ZONE") == 0) {
        int key_indices[256];
        int num_keys = 0;
        int is_preset = 0;

        if (arg4[0] != '\0') {
            is_preset = atoi(arg4);
        }

        char *save = NULL;   /* arg2 is our own copy: tokenized in place (1.50.2) */
        for (char *token = strtok_r(arg2, ",", &save); token && num_keys < 256; token = strtok_r(NULL, ",", &save))
            if (arg_int(token, 0, KBD_MAX_LEDS - 1, &key_indices[num_keys]) == 0) num_keys++;

        LOG_INFO("[KBD_DAEMON] CREATE_ZONE: '%s' with %d keys (is_preset=%d)", arg1, num_keys, is_preset);

        if (num_keys == 0) {
            snprintf(response, resp_size, "ERROR No keys specified for zone\n");
            return -1;
        }

        uint8_t r, g, b;
        if (parse_rgb(arg3, &r, &g, &b) != 0) {
            snprintf(response, resp_size, "ERROR Invalid color format: %s\n", arg3);
            return -1;
        }

        if (zone_create(arg1, key_indices, num_keys, r, g, b, is_preset) == 0) {
            snprintf(response, resp_size, "OK Zone created: %s\n", arg1);
            return 0;
        } else {
            snprintf(response, resp_size, "ERROR Failed to create zone\n");
            return -1;
        }
    }

    /* Command: DELETE_ZONE <name> */
    if (strcmp(action, "DELETE_ZONE") == 0) {
        if (zone_delete(arg1) == 0) {
            snprintf(response, resp_size, "OK Zone deleted: %s\n", arg1);
            return 0;
        } else {
            snprintf(response, resp_size, "ERROR Zone not found: %s\n", arg1);
            return -1;
        }
    }

    /* Command: RENAME_ZONE <old_name> <new_name> */
    if (strcmp(action, "RENAME_ZONE") == 0) {
        if (arg2[0] == '\0') {
            snprintf(response, resp_size, "ERROR New name required\n");
            return -1;
        }
        LOG_INFO("[KBD_DAEMON] RENAME_ZONE: '%s' -> '%s'", arg1, arg2);
        if (zone_rename(arg1, arg2) == 0) {
            snprintf(response, resp_size, "OK Zone renamed: %s -> %s\n", arg1, arg2);
            return 0;
        } else {
            snprintf(response, resp_size, "ERROR Failed to rename zone\n");
            return -1;
        }
    }

    /* Command: SET_ZONE_COLOR <name> <R,G,B> */
    if (strcmp(action, "SET_ZONE_COLOR") == 0) {
        uint8_t r, g, b;
        if (parse_rgb(arg2, &r, &g, &b) != 0) {
            snprintf(response, resp_size, "ERROR Invalid color format: %s\n", arg2);
            return -1;
        }

        if (zone_set_color(arg1, r, g, b) == 0) {
            snprintf(response, resp_size, "OK Zone color set: %s -> RGB(%d,%d,%d)\n", arg1, r, g, b);
            return 0;
        } else {
            snprintf(response, resp_size, "ERROR Zone not found: %s\n", arg1);
            return -1;
        }
    }

    /* Command: ADD_KEY_TO_ZONE <zone_name> <key_index> */
    if (strcmp(action, "ADD_KEY_TO_ZONE") == 0) {
        int key_idx = 0;
        if (arg_int(arg2, 0, KBD_MAX_LEDS - 1, &key_idx) != 0) {
            snprintf(response, resp_size, "ERROR Invalid key index: %s\n", arg2);
            return -1;
        }
        if (zone_add_key(arg1, key_idx) == 0) {
            snprintf(response, resp_size, "OK Key %d added to zone: %s\n", key_idx, arg1);
            return 0;
        } else {
            snprintf(response, resp_size, "ERROR Failed to add key to zone\n");
            return -1;
        }
    }

    /* Command: REMOVE_KEY_FROM_ZONE <zone_name> <key_index> */
    if (strcmp(action, "REMOVE_KEY_FROM_ZONE") == 0) {
        int key_idx = 0;
        if (arg_int(arg2, 0, KBD_MAX_LEDS - 1, &key_idx) != 0) {
            snprintf(response, resp_size, "ERROR Invalid key index: %s\n", arg2);
            return -1;
        }
        if (zone_remove_key(arg1, key_idx) == 0) {
            snprintf(response, resp_size, "OK Key %d removed from zone: %s\n", key_idx, arg1);
            return 0;
        } else {
            snprintf(response, resp_size, "ERROR Failed to remove key from zone\n");
            return -1;
        }
    }

    /* Command: LIST_ZONES */
    if (strcmp(action, "LIST_ZONES") == 0) {
        char zones_buf[KBD_MAX_RESPONSE_LEN];
        zone_list(zones_buf, sizeof(zones_buf));
        snprintf(response, resp_size, "%s", zones_buf);
        return 0;
    }

    /* Command: CLEAR_ZONES */
    if (strcmp(action, "CLEAR_ZONES") == 0) {
        zone_clear_all();
        snprintf(response, resp_size, "OK All zones cleared\n");
        return 0;
    }

    /* === PROFILE COMMANDS === */

    /* Command: SAVE_PROFILE <name> */
    if (strcmp(action, "SAVE_PROFILE") == 0) {
        LOG_INFO("[KBD_DAEMON] SAVE_PROFILE: '%s'", arg1);
        if (!kbd_profile_name_ok(arg1)) {
            snprintf(response, resp_size, BAD_PROFILE_NAME);
            return -1;
        }
        if (kbd_profile_save_json(arg1) == 0) {
            snprintf(response, resp_size, "OK Profile saved: %s\n", arg1);
            return 0;
        } else {
            snprintf(response, resp_size, "ERROR Failed to save profile\n");
            return -1;
        }
    }

    /* Command: LOAD_PROFILE <name> */
    if (strcmp(action, "LOAD_PROFILE") == 0) {
        LOG_INFO("[KBD_DAEMON] LOAD_PROFILE: '%s'", arg1);
        if (profile_apply(arg1) == 0) {
            if (kbd_has_colors()) {          /* activating a profile with colors switches the light on */
                kbd_led_set_power(1);
                kbd_led_set_mode(KBD_LED_MODE_STATIC);
            }
            snprintf(response, resp_size, "OK Profile loaded: %s\n", arg1);
            return 0;
        } else {
            snprintf(response, resp_size, "ERROR Profile not found: %s\n", arg1);
            return -1;
        }
    }

    /* Command: DELETE_PROFILE <name> */
    if (strcmp(action, "DELETE_PROFILE") == 0) {
        LOG_INFO("[KBD_DAEMON] DELETE_PROFILE: '%s'", arg1);
        if (kbd_profile_delete_json(arg1) == 0) {
            snprintf(response, resp_size, "OK Profile deleted: %s\n", arg1);
            return 0;
        } else {
            snprintf(response, resp_size, "ERROR Profile not found: %s\n", arg1);
            return -1;
        }
    }

    /* Command: RENAME_PROFILE <old_name> <new_name> */
    if (strcmp(action, "RENAME_PROFILE") == 0) {
        LOG_INFO("[KBD_DAEMON] RENAME_PROFILE: '%s' -> '%s'", arg1, arg2);
        if (!kbd_profile_name_ok(arg2)) {
            snprintf(response, resp_size, BAD_PROFILE_NAME);
            return -1;
        }
        if (kbd_profile_rename_json(arg1, arg2) == 0) {
            snprintf(response, resp_size, "OK Profile renamed: %s to %s\n", arg1, arg2);
            return 0;
        } else {
            snprintf(response, resp_size, "ERROR Profile not found or duplicate name: %s\n", arg1);
            return -1;
        }
    }

    /* Command: CREATE_PROFILE <name> */
    if (strcmp(action, "CREATE_PROFILE") == 0) {
        LOG_INFO("[KBD_DAEMON] CREATE_PROFILE: '%s'", arg1);
        if (!kbd_profile_name_ok(arg1)) {
            snprintf(response, resp_size, BAD_PROFILE_NAME);
            return -1;
        }
        if (kbd_profile_create_json(arg1) == 0) {
            snprintf(response, resp_size, "OK Profile created: %s\n", arg1);
            return 0;
        } else {
            snprintf(response, resp_size, "ERROR Failed to create profile\n");
            return -1;
        }
    }

    /* Command: LIST_PROFILES */
    if (strcmp(action, "LIST_PROFILES") == 0) {
        char profiles_buf[KBD_MAX_RESPONSE_LEN];
        kbd_profile_list_json(profiles_buf, sizeof(profiles_buf));
        snprintf(response, resp_size, "%s", profiles_buf);
        return 0;
    }

    /* Command: GET_ZONES */
    if (strcmp(action, "GET_ZONES") == 0) {
        char zones_buf[KBD_MAX_RESPONSE_LEN];
        zone_list(zones_buf, sizeof(zones_buf));
        snprintf(response, resp_size, "%s", zones_buf);
        return 0;
    }

    /* Command: PREVIEW::<base r,g,b or ->::<name|r,g,b|leds;...>[::on]
     * The GUI's profile being edited (1.24.0): replaces the live colors and
     * shows them while the light is on; "on" switches the light on (a color
     * was chosen). Nothing is saved; SAVE_PROFILE stores the live colors. */
    if (strcmp(action, "PREVIEW") == 0) {
        if (kbd_preview_set(arg1, arg2) != 0) {
            snprintf(response, resp_size, "ERROR Invalid preview data\n");
            return -1;
        }
        int on = strcmp(arg3, "on") == 0;
        if (on) {
            kbd_led_set_power(1);
            kbd_led_set_mode(KBD_LED_MODE_STATIC);
        }
        if (on || state->is_on) kbd_show_colors();
        snprintf(response, resp_size, "OK Preview: %d zone(s)\n", g_num_zones);
        return 0;
    }

    /* Command: GET_PROFILE::<name> - a saved profile's base color and zones */
    if (strcmp(action, "GET_PROFILE") == 0) {
        char buf[KBD_MAX_RESPONSE_LEN];
        if (kbd_profile_describe(arg1, buf, sizeof buf) != 0) {
            snprintf(response, resp_size, "ERROR Profile not found: %s\n", arg1);
            return -1;
        }
        snprintf(response, resp_size, "%s", buf);
        return 0;
    }

    /* Command: SET_EFFECT::<effect> (1.35.0) - every zone and the base color
     * get this effect ("static", "breathing:5", "rainbow:5", "wave:5:right");
     * live only, like SET_KEYS_COLOR; SAVE_PROFILE stores it */
    if (strcmp(action, "SET_EFFECT") == 0) {
        KbdEffect fx;
        if (kbd_fx_parse(arg1, &fx) != 0) {
            snprintf(response, resp_size, "ERROR Invalid effect: %s (static, breathing:N, rainbow:N, wave:N:right|left|down|up; N = 1-10)\n", arg1);
            return -1;
        }
        kbd_led_set_power(1);
        kbd_led_set_mode(KBD_LED_MODE_STATIC);
        kbd_fx_set_all(&fx);
        char t[32];
        kbd_fx_format(&fx, t, sizeof t);
        snprintf(response, resp_size, "OK Effect %s\n", t);
        return 0;
    }

    /* Command: RESTORE_ACTIVE - live colors back to the active profile */
    if (strcmp(action, "RESTORE_ACTIVE") == 0) {
        kbd_restore_active(0);
        snprintf(response, resp_size, "OK Active profile restored\n");
        return 0;
    }

    /* Command: APPLY_ZONES */
    if (strcmp(action, "APPLY_ZONES") == 0) {
        apply_zones();
        snprintf(response, resp_size, "OK Zones applied\n");
        return 0;
    }

    /* Unknown command */
    snprintf(response, resp_size, "ERROR Unknown command: %s\n", action);
    return -1;
}

/* --- Clients: several at once, newline-framed commands (like the CPU daemon).
 * Before 1.18.5 every new connection closed the previous one, and a command
 * split across two reads was lost. --- */
#define KBD_UNTERMINATED_CMD_MS 200

typedef struct {
    int fd;
    char buf[KBD_BUFFER_SIZE];
    size_t len;
    double last_rx;          /* monotonic time of the last received data */
} KbdClient;

static KbdClient g_clients[KBD_MAX_CLIENTS];

static double mono_now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + ts.tv_nsec / 1e9;
}

static void client_drop(KbdClient *c, const char *why) {
    if (c->fd < 0) return;
    LOG_INFO("[KBD_DAEMON] Client fd %d disconnected: %s", c->fd, why);
    close(c->fd);
    c->fd = -1;
    c->len = 0;
}

/* Never block the daemon on a client that stopped reading */
static int client_send(KbdClient *c, const char *data, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        ssize_t w = send(c->fd, data + sent, len - sent, MSG_NOSIGNAL | MSG_DONTWAIT);
        if (w < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        sent += (size_t)w;
    }
    return 0;
}

/* Run one command and send its response. Returns -1 if the client was dropped. */
static int client_run_command(KbdClient *c, const char *cmd) {
    static char response[KBD_MAX_RESPONSE_LEN];
    response[0] = '\0';
    handle_command(cmd, response, sizeof(response));
    /* The reply ends with its NUL byte: an end marker, so clients can stop
     * reading at once instead of waiting for the connection to go quiet */
    if (client_send(c, response, strlen(response) + 1) != 0) {
        client_drop(c, "not reading responses");
        return -1;
    }
    return 0;
}

/* Process every complete (newline-terminated) command in the client buffer */
static void client_process_lines(KbdClient *c) {
    char *nl;
    while (c->fd >= 0 && (nl = memchr(c->buf, '\n', c->len)) != NULL) {
        size_t line_len = (size_t)(nl - c->buf);
        char cmd[KBD_BUFFER_SIZE];
        memcpy(cmd, c->buf, line_len);
        cmd[line_len] = '\0';
        if (line_len > 0 && cmd[line_len - 1] == '\r') cmd[line_len - 1] = '\0';

        size_t rest = c->len - line_len - 1;
        memmove(c->buf, nl + 1, rest);
        c->len = rest;

        if (cmd[0] != '\0' && client_run_command(c, cmd) != 0) return;
    }
}

static void client_read(KbdClient *c) {
    if (c->len >= sizeof(c->buf) - 1) {
        client_drop(c, "command too long");
        return;
    }
    ssize_t n = recv(c->fd, c->buf + c->len, sizeof(c->buf) - 1 - c->len, MSG_DONTWAIT);
    if (n == 0) { client_drop(c, "closed by peer"); return; }
    if (n < 0) {
        if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) client_drop(c, strerror(errno));
        return;
    }
    c->len += (size_t)n;
    c->last_rx = mono_now();
    client_process_lines(c);
}

/* A command without a trailing newline runs once the client has been quiet
 * for KBD_UNTERMINATED_CMD_MS */
static void client_flush_unterminated(KbdClient *c, double now) {
    if (c->fd < 0 || c->len == 0) return;
    if ((now - c->last_rx) * 1000.0 < KBD_UNTERMINATED_CMD_MS) return;
    char cmd[KBD_BUFFER_SIZE];
    memcpy(cmd, c->buf, c->len);
    cmd[c->len] = '\0';
    c->len = 0;
    client_run_command(c, cmd);
}

static void client_accept(void) {
    int fd = accept4(server_fd, NULL, NULL, SOCK_NONBLOCK | SOCK_CLOEXEC);
    if (fd < 0) {
        if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)
            LOG_ERROR("[KBD_DAEMON] accept() failed: %s", strerror(errno));
        return;
    }
    if (!dcc_peer_authorized(fd)) {
        dcc_reject_client(fd);
        return;
    }
    for (int i = 0; i < KBD_MAX_CLIENTS; i++) {
        if (g_clients[i].fd < 0) {
            g_clients[i].fd = fd;
            g_clients[i].len = 0;
            g_clients[i].last_rx = mono_now();
            LOG_INFO("[KBD_DAEMON] Client connected (fd %d, slot %d)", fd, i);
            return;
        }
    }
    LOG_WARN("[KBD_DAEMON] Too many clients (%d), rejecting fd %d", KBD_MAX_CLIENTS, fd);
    close(fd);
}

/* Initialize Unix socket */
static int init_socket(void) {
    struct sockaddr_un addr;
    int sock_fd;

    unlink(KBD_SOCKET_PATH);

    sock_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (sock_fd < 0) {
        LOG_ERROR("[KBD_DAEMON] Failed to create socket: %s", strerror(errno));
        return -1;
    }

    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, KBD_SOCKET_PATH, sizeof(addr.sun_path) - 1);

    if (bind(sock_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        LOG_ERROR("[KBD_DAEMON] Failed to bind socket: %s", strerror(errno));
        close(sock_fd);
        return -1;
    }

    /* Anyone may connect; dcc_peer_authorized() decides who may send commands */
    chmod(KBD_SOCKET_PATH, 0666);

    if (listen(sock_fd, SOMAXCONN) < 0) {
        LOG_ERROR("[KBD_DAEMON] Failed to listen on socket: %s", strerror(errno));
        close(sock_fd);
        return -1;
    }

    LOG_INFO("[KBD_DAEMON] Socket created at %s", KBD_SOCKET_PATH);
    return sock_fd;
}

/* Start in the state the user left: off if switched off, otherwise the
 * active profile's colors (lost at reboot; a profile without colors keeps
 * the keys off), otherwise - no profile at all - white. The GUI no longer
 * turns the backlight on when it starts (1.18.6). A single-color keyboard
 * (1.44.0) has no colors: just on or off. */
static void kbd_start_lighting(void) {
    if (kbd_led_kind() == KBD_KIND_PER_KEY)
        kbd_led_migrate_numbering();   /* once: data saved with the old LED numbering */
    if (kbd_led_off_flag_set()) {
        LOG_INFO("[KBD_DAEMON] Backlight was switched off - keeping it off");
        turn_off_all_leds();
        kbd_led_set_power(0);
        kbd_led_set_mode(KBD_LED_MODE_OFF);
    } else if (kbd_led_kind() != KBD_KIND_WHITE && kbd_active_profile_valid()) {
        kbd_restore_active(1);
        kbd_led_set_power(1);
        kbd_led_set_mode(KBD_LED_MODE_STATIC);
    } else if (set_all_leds_color(255, 255, 255) == 0) {
        kbd_led_set_power(1);
        kbd_led_set_mode(KBD_LED_MODE_STATIC);
    }
    /* Keyboard brightness: the last level (also one set with the desktop's
     * keyboard slider), or the maximum */
    kbd_hw_brightness_restore();
}

int main(int argc, char *argv[]) {
    (void)argc;
    (void)argv;

    /* Initialize logging */
    if (log_init("KBD_BACKLIGHT_DAEMON", LOG_LEVEL_INFO, KBD_LOG_DIR) != 0) {
        fprintf(stderr, "[KBD_DAEMON] Failed to initialize logging\n");
        return 1;
    }

    LOG_INFO("[KBD_DAEMON] Starting %s (version %s)...", PROGRAM_NAME, APP_VERSION);

    /* Initialize LED subsystem. Without a keyboard backlight the daemon
     * keeps running and looks again every few seconds (1.44.0; it used to
     * exit, and systemd restarted it every 3 seconds). */
    int have_leds = kbd_led_init() == 0;

    /* Load saved profiles from profiles.json */
    LOG_INFO("[KBD_DAEMON] Loading saved profiles...");
    kbd_profiles_load_json();
    LOG_INFO("[KBD_DAEMON] Loaded %d keyboard profiles", g_num_profiles);
    if (have_leds) kbd_start_lighting();

    /* Set up signal handlers */
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sigemptyset(&sa.sa_mask);
    sa.sa_handler = on_sigint;          /* no SA_RESTART: select() returns EINTR */
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    sa.sa_handler = on_sighup;
    sigaction(SIGHUP, &sa, NULL);
    dcc_ignore_sigpipe();

    /* Initialize socket */
    server_fd = init_socket();
    if (server_fd < 0) {
        LOG_ERROR("[KBD_DAEMON] Failed to initialize socket");
        kbd_led_cleanup();
        return 1;
    }

    LOG_INFO("[KBD_DAEMON] Daemon started successfully");

    for (int i = 0; i < KBD_MAX_CLIENTS; i++) g_clients[i].fd = -1;

    /* Main loop */
    while (g_running) {
        fd_set read_fds;
        FD_ZERO(&read_fds);
        FD_SET(server_fd, &read_fds);
        int max_fd = server_fd;
        int pending_unterminated = 0;
        for (int i = 0; i < KBD_MAX_CLIENTS; i++) {
            if (g_clients[i].fd >= 0) {
                FD_SET(g_clients[i].fd, &read_fds);
                if (g_clients[i].fd > max_fd) max_fd = g_clients[i].fd;
                if (g_clients[i].len > 0) pending_unterminated = 1;
            }
        }

        struct timeval timeout;
        timeout.tv_sec = pending_unterminated ? 0 : 1;
        timeout.tv_usec = pending_unterminated ? 50000 : 0;
        /* Effects (1.35.0): wake up for the next frame. A frame that took
         * longer than the frame time just makes the next one start at once;
         * clients are still served between frames. */
        static double next_frame = 0;
        int animating = kbd_fx_running() && kbd_hw_brightness_cached() != 0;
        if (animating) {
            double wait = next_frame - mono_now();
            if (wait < 0) wait = 0;
            if (wait < timeout.tv_sec + timeout.tv_usec / 1e6) {
                timeout.tv_sec = (time_t)wait;
                timeout.tv_usec = (suseconds_t)((wait - (double)timeout.tv_sec) * 1e6);
            }
        }

        int activity = select(max_fd + 1, &read_fds, NULL, NULL, &timeout);
        if (g_got_sighup) {
            g_got_sighup = 0;
            LOG_INFO("[KBD_DAEMON] Received SIGHUP");
        }
        if (!g_running) break;

        if (activity < 0) {
            if (errno == EINTR) continue;
            LOG_ERROR("[KBD_DAEMON] select() failed: %s", strerror(errno));
            break;
        }

        if (activity > 0) {
            if (FD_ISSET(server_fd, &read_fds)) client_accept();
            for (int i = 0; i < KBD_MAX_CLIENTS; i++) {
                if (g_clients[i].fd >= 0 && FD_ISSET(g_clients[i].fd, &read_fds))
                    client_read(&g_clients[i]);
            }
        }

        double now = mono_now();
        for (int i = 0; i < KBD_MAX_CLIENTS; i++) client_flush_unterminated(&g_clients[i], now);

        if (animating && kbd_fx_running() && now >= next_frame) {
            kbd_fx_frame();
            next_frame = now + KBD_FX_FRAME_SEC;
        }

        /* Notice brightness changes made outside the daemon (desktop slider) */
        static double last_poll = 0;
        if (have_leds && now - last_poll >= 1.0) {
            last_poll = now;
            kbd_hw_brightness_poll();
        }
        /* No keyboard backlight yet (driver loaded later): look again */
        static double last_scan = 0;
        /* The LEDs are gone (driver unloaded, controller reset): back to
         * looking for them; the saved lighting returns with them (1.52.7) */
        if (have_leds && kbd_led_lost()) {
            have_leds = 0;
            last_scan = now;
        }
        if (!have_leds && now - last_scan >= KBD_RESCAN_SEC) {
            if (last_scan > 0 && kbd_led_rescan() == 0) {
                have_leds = 1;
                kbd_start_lighting();
            }
            last_scan = now;
        }
    }

    for (int i = 0; i < KBD_MAX_CLIENTS; i++) client_drop(&g_clients[i], "daemon shutting down");

    /* Cleanup */
    if (g_stop_signal)
        LOG_INFO("[KBD_DAEMON] Received %s, shutting down...", g_stop_signal == SIGTERM ? "SIGTERM" : "SIGINT");
    LOG_INFO("[KBD_DAEMON] Shutting down...");

    if (server_fd >= 0) {
        close(server_fd);
        unlink(KBD_SOCKET_PATH);
    }

    kbd_led_cleanup();

    LOG_INFO("[KBD_DAEMON] Daemon stopped (version %s)", APP_VERSION);
    log_cleanup();
    return 0;
}
