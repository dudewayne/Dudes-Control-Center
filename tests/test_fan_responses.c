// SPDX-License-Identifier: GPL-2.0-only
/*
 * test_fan_responses.c - fan daemon response building (regression for the
 * GET_PROFILE stack overflow fixed in v1.16.1). No hardware access.
 * Build: see "make test".
 */
#define main daemon_main
#include "dcc-fan-daemon.c"
#undef main

static int fails = 0;
#define CHECK(c, m) do { if (c) printf("PASS  %s\n", m); else { printf("FAIL  %s\n", m); fails++; } } while (0)

static int count_lines(const char *s) {
    int n = 0;
    for (; *s; s++) if (*s == '\n') n++;
    return n;
}

int main(void) {
    char resp[RESPONSE_SIZE];
    char small[200];
    char cmd[64];

    init_default_profile();

    /* 60 ADD_CURVE_POINTs are capped at 50 */
    for (int i = 0; i < 60; i++) {
        snprintf(cmd, sizeof cmd, "ADD_CURVE_POINT 0 %d 100\n", 30 + i);
        handle_command(cmd, resp, sizeof resp);
    }
    CHECK(profiles[0].num_points == 50, "curve capped at 50 points");
    handle_command("ADD_CURVE_POINT 1 -5 100\n", resp, sizeof resp);
    CHECK(strncmp(resp, "ERROR", 5) == 0, "ADD_CURVE_POINT out of range refused (1.50.1)");
    /* the longest numbers a point can hold (only the protocol checks the
     * range, so fill the profile directly), to test the response size */
    for (int i = 0; i < 50; i++) {
        profiles[0].points[i].temperature = -1000000000 + i;
        profiles[0].points[i].fan_percent = -1000000000;
    }

    handle_command("GET_PROFILE 0\n", resp, sizeof resp);
    CHECK(count_lines(resp) == 52 && strstr(resp, "PROFILE_END\n"), "full 50-point profile fits in the response");

    /* A buffer far too small must truncate cleanly, never overflow (ASan checks this) */
    handle_command("GET_PROFILE 0\n", small, sizeof small);
    CHECK(strlen(small) < sizeof small && strstr(small, "PROFILE_END\n"), "tiny buffer truncates and keeps the end marker");

    handle_command("LIST_PROFILES\n", small, sizeof small);
    CHECK(strstr(small, "PROFILES_END\n") != NULL, "LIST_PROFILES keeps the end marker");

    /* Missing point data: refused, the curve stays (1.50.1; it used to
     * store what arrived and answer OK) */
    init_default_profile();
    handle_command("SET_CURVE_POINTS 0 3\n", resp, sizeof resp);
    CHECK(strncmp(resp, "ERROR", 5) == 0 && profiles[0].num_points == 6,
          "SET_CURVE_POINTS without data refused, curve unchanged");

    /* 1.50.1: a full 50-point curve as the GUI sends it (longest values) is stored completely */
    char big[BUFFER_SIZE];
    int n = snprintf(big, sizeof big, "SET_CURVE_POINTS 0 50");
    for (int i = 0; i < 50; i++) n += snprintf(big + n, sizeof big - n, ",%d,100", 71 + i);
    snprintf(big + n, sizeof big - n, "\n");
    handle_command(big, resp, sizeof resp);
    CHECK(strstr(resp, "OK Curve points updated: 50 points") && profiles[0].num_points == 50 &&
          profiles[0].points[49].temperature == 120 && profiles[0].points[49].fan_percent == 100,
          "50-point curve stored completely, last point intact");
    handle_command("SET_CURVE_POINTS 0 3 ,40,20,60,50,80\n", resp, sizeof resp);
    CHECK(strncmp(resp, "ERROR", 5) == 0 && profiles[0].num_points == 50, "incomplete last point: refused, curve unchanged");
    handle_command("SET_CURVE_POINTS 0 2 ,40,20,60,150\n", resp, sizeof resp);
    CHECK(strncmp(resp, "ERROR", 5) == 0 && profiles[0].num_points == 50, "fan above 100%: refused");
    handle_command("SET_CURVE_POINTS 0 2 ,40,20,60,5x\n", resp, sizeof resp);
    CHECK(strncmp(resp, "ERROR", 5) == 0, "garbage in a value: refused");
    handle_command("SET_CURVE_POINTS 0 1 ,40,20,60,50\n", resp, sizeof resp);
    CHECK(strncmp(resp, "ERROR", 5) == 0, "more points than announced: refused");
    handle_command("SET_CURVE_POINTS 0 2 ,40,20,85,100\n", resp, sizeof resp);
    CHECK(strstr(resp, "2 points") && profiles[0].points[1].fan_percent == 100, "valid 2-point curve stored");

    /* fan text: percent = EC duty, no RPM-based guess (v1.19.2) */
    char ft[96];
    format_fan_text(ft, sizeof ft, "CPU Fan", 3011, 50);
    CHECK(strcmp(ft, "CPU Fan: 3011 RPM (50%)") == 0, "fan text shows RPM and EC duty");
    format_fan_text(ft, sizeof ft, "GPU Fan", 2930, -1);
    CHECK(strcmp(ft, "GPU Fan: 2930 RPM") == 0, "unknown duty -> RPM only, no made-up percentage");
    CHECK(!fan_duty_plausible(0, 3500) && fan_duty_plausible(0, 0) && fan_duty_plausible(54, 3500) &&
          !fan_duty_plausible(-1, 0), "EC duty 0 while spinning is not believed");
    format_fan_text(ft, sizeof ft, "CPU Fan", 0, 0);
    CHECK(strcmp(ft, "CPU Fan: 0 RPM (0%)") == 0, "fans off: 0 RPM (0%)");

    printf("\n%d failure(s)\n", fails);
    return fails != 0;
}
