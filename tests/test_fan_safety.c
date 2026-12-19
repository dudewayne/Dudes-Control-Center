// SPDX-License-Identifier: GPL-2.0-only
/*
 * test_fan_safety.c - fan daemon safety logic with mocked sensors and EC
 * (fail-safe, emergency override, profile handling, client I/O, sd_notify).
 * Build: see "make test".
 */
#define get_cpu_temp mock_cpu_temp
#define get_gpu_temp mock_gpu_temp
#define set_fan_duty mock_set_fan_duty
#define get_cpu_fan_rpm mock_cpu_rpm
#define get_gpu_fan_rpm mock_gpu_rpm
#define get_cpu_fan_duty mock_cpu_duty
#define get_gpu_fan_duty mock_gpu_duty
#define ec_backend_name mock_backend_name
#define main daemon_main
#include "dcc-fan-daemon.c"
#undef main
#include <sys/prctl.h>
#include <sys/wait.h>

static int m_cpu = 50, m_gpu = -1, m_fail_write = 0, m_last_write = -1, m_writes = 0, m_write_ms = 0;
int mock_cpu_temp(void) { return m_cpu; }
int mock_gpu_temp(void) { return m_gpu; }
int mock_set_fan_duty(int pct) { if (m_fail_write) return -1; if (m_write_ms) usleep((useconds_t)m_write_ms * 1000); m_last_write = pct; m_writes++; return 0; }
int mock_cpu_rpm(void) { return 3011; }
int mock_gpu_rpm(void) { return 2930; }
static int m_cpu_duty = 50, m_gpu_duty = -1;   /* -1: EC did not answer */
int mock_cpu_duty(void) { return m_cpu_duty; }
int mock_gpu_duty(void) { return m_gpu_duty; }
static const char *m_backend = "module";
const char *mock_backend_name(void) { return m_backend; }

static int fails = 0;
#define CHECK(cond, msg) do { if (cond) printf("PASS  %s\n", msg); else { printf("FAIL  %s (duty=%d override=%d active=%d)\n", msg, current_fan_duty, override_reason, active_profile_idx); fails++; } } while (0)

static void steps(int n) { for (int i = 0; i < n; i++) fan_control_step(); }
static char resp[RESPONSE_SIZE];
static const char *cmd(const char *c) { resp[0] = 0; handle_command(c, resp, sizeof resp); return resp; }

int main(void) {
    init_default_profile();
    auto_mode_enabled = 1; current_fan_duty = 20;

    /* 1. normal auto mode follows the curve */
    m_cpu = 70; steps(6);
    CHECK(current_fan_duty == 50, "auto mode reaches curve value at 70C (50%)");

    /* 2. sensor failure */
    m_cpu = -1; steps(1);
    CHECK(current_fan_duty == 50 && override_reason == OVERRIDE_NONE, "single bad reading holds current duty");
    steps(1);
    CHECK(current_fan_duty == 100 && override_reason == OVERRIDE_SENSOR_FAILURE, "2 bad readings -> fail-safe 100%");
    cmd("SET_MANUAL 30\n");
    CHECK(current_fan_duty == 100 && strstr(resp, "held at 100%"), "SET_MANUAL during fail-safe is held at 100%");
    auto_mode_enabled = 1;
    m_cpu = 50; steps(1);
    CHECK(override_reason == OVERRIDE_NONE && current_fan_duty < 100, "valid reading clears fail-safe and ramps down (auto)");

    /* 3. emergency override in manual mode */
    cmd("SET_MANUAL 0\n");
    CHECK(current_fan_duty == 0 && !auto_mode_enabled, "manual 0% applied");
    m_cpu = 96; steps(1);
    CHECK(current_fan_duty == 100 && override_reason == OVERRIDE_EMERGENCY_TEMP, "manual mode: 96C -> emergency 100%");
    CHECK(auto_mode_enabled && emergency_auto_count == 1,
          "emergency ends manual mode as soon as it starts (v1.18.4)");
    m_cpu = 92; steps(1);
    CHECK(current_fan_duty == 100, "hysteresis: still 100% at 92C");
    m_cpu = 89; steps(1);
    CHECK(override_reason == OVERRIDE_NONE && auto_mode_enabled && emergency_auto_count == 1,
          "below 90C after an emergency: auto mode takes over (v1.18.4)");
    CHECK(current_fan_duty > 0, "fans do not stop again after the emergency");
    cmd("SET_MANUAL 0\n");
    m_cpu = -1; steps(2);
    CHECK(current_fan_duty == 100, "manual mode: sensor failure -> 100%");
    m_cpu = 50; steps(1);
    CHECK(current_fan_duty == 0, "manual mode: recovery restores manual duty");
    m_gpu = 97; steps(1);
    CHECK(current_fan_duty == 100, "GPU at 97C also triggers emergency");
    cmd("SET_MANUAL 20\n");
    CHECK(current_fan_duty == 100 && !auto_mode_enabled, "manual set during the emergency is held at 100%");
    m_gpu = -1; steps(1);
    CHECK(auto_mode_enabled && override_reason == OVERRIDE_NONE,
          "manual set during the emergency -> auto mode when it clears");

    /* 3b. a missing or invalid number is refused and changes nothing
     * (1.52.3: it was taken as 0, so SET_MANUAL abc stopped the fans) */
    m_cpu = 70; steps(6);
    {
        static const char *bad[] = { "SET_MANUAL", "SET_MANUAL ", "SET_MANUAL abc", "SET_MANUAL 5x", "SET_MANUAL x5",
            "SET_MANUAL -1", "SET_MANUAL 101", "SET_MANUAL 50.5", "SET_MANUAL 99999999999999999999", "SET_MANUAL 4294967296",
            "SET_AUTO", "SET_AUTO off", "SET_AUTO 2", "ACTIVATE_PROFILE", "SET_ACTIVE_PROFILE x", "GET_PROFILE", "GET_PROFILE x",
            "DELETE_PROFILE", "DELETE_PROFILE x", "RENAME_PROFILE x New", "ADD_CURVE_POINT x 50 50", "ADD_CURVE_POINT 0 x 50",
            "ADD_CURVE_POINT 0 50", "ADD_CURVE_POINT 0 50 x", "DELETE_CURVE_POINT 0", "DELETE_CURVE_POINT 0 x",
            "SET_CURVE_POINTS 0", "SET_CURVE_POINTS x 0", "SET_CURVE_POINTS 0 x", "SET_CURVE_POINTS 0 1x,50,50", "GET_CURVE_FOR_TEMP x" };
        FanProfile was = profiles[0];
        int duty = current_fan_duty, w = m_writes, wrong = 0;
        for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++)
            if (strncmp(cmd(bad[i]), "ERROR", 5) != 0) { printf("accepted: %s -> %s", bad[i], resp); wrong++; }
        CHECK(wrong == 0, "missing or invalid numbers are refused (1.52.3)");
        CHECK(auto_mode_enabled && current_fan_duty == duty && m_writes == w && num_profiles == 1 &&
              !memcmp(&was, &profiles[0], sizeof was), "refused commands change nothing");
        CHECK(!strncmp(cmd("SET_MANUAL 0\n"), "OK", 2) && !strncmp(cmd("SET_MANUAL 100\n"), "OK", 2) &&
              !strncmp(cmd("SET_AUTO 1\n"), "OK", 2), "0, 100 and SET_AUTO 1 still work");
    }

    /* 4. SET_AUTO 0 keeps current speed */
    cmd("SET_ACTIVE_PROFILE 0\n"); m_cpu = 70; steps(6);
    int before = current_fan_duty;
    cmd("SET_AUTO 0\n"); steps(2);
    CHECK(current_fan_duty == before, "SET_AUTO 0 holds the current speed");

    /* 5. profile index handling */
    cmd("CREATE_PROFILE Default\n");
    CHECK(strncmp(resp, "ERROR", 5) == 0 && num_profiles == 1, "duplicate profile name refused (1.50.2)");
    cmd("CREATE_PROFILE   \n");
    CHECK(strncmp(resp, "ERROR", 5) == 0 && num_profiles == 1, "empty profile name refused (1.50.2)");
    cmd("CREATE_PROFILE Quiet\n");   /* idx 1, empty */
    cmd("CREATE_PROFILE Loud\n");    /* idx 2 */
    cmd("SET_ACTIVE_PROFILE 1\n");
    CHECK(strstr(resp, "no curve points") && active_profile_idx == 0, "activating an empty profile is refused");
    cmd("SET_CURVE_POINTS 2 2 ,30,90,90,100\n");
    cmd("SET_ACTIVE_PROFILE 2\n");
    CHECK(active_profile_idx == 2, "profile with points can be activated");
    cmd("DELETE_PROFILE 1\n");
    CHECK(active_profile_idx == 1 && strcmp(profiles[active_profile_idx].name, "Loud") == 0,
          "deleting an earlier profile keeps the same active profile");
    cmd("DELETE_PROFILE 1\n");
    CHECK(active_profile_idx == 0 && strcmp(profiles[0].name, "Default") == 0,
          "deleting the active profile falls back to Default");

    /* 6. empty active curve -> built-in safe curve, not 20% */
    cmd("SET_CURVE_POINTS 0 0\n");
    CHECK(profiles[0].num_points == 0, "active profile emptied");
    CHECK(get_target_duty_from_temp(90) == 100, "empty active curve uses built-in curve (90C -> 100%)");
    init_default_profile();

    /* 7. curve evaluation does not reorder the stored points */
    cmd("SET_CURVE_POINTS 0 3 ,80,90,40,20,60,50\n");
    get_target_duty_from_temp(55);
    CHECK(profiles[0].points[0].temperature == 80 && profiles[0].points[2].temperature == 60,
          "evaluation does not sort the profile in place");
    CHECK(get_target_duty_from_temp(50) == 35, "unsorted curve still interpolates correctly (50C -> 35%)");
    init_default_profile();

    /* 8. EC write failure keeps the last known duty */
    auto_mode_enabled = 0; manual_duty = 40; current_fan_duty = 60; m_cpu = 50;
    m_fail_write = 1; steps(1);
    CHECK(current_fan_duty == 60, "failed EC write does not fake a new duty");
    m_fail_write = 0; steps(1);
    CHECK(current_fan_duty == 40, "write is retried on the next step");

    /* 9. client handling: pipelined commands and a client that stops reading */
    for (int i = 0; i < MAX_CLIENTS; i++) client_fds[i] = -1;
    int sv[2]; socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0, sv);
    client_fds[0] = sv[0]; num_clients = 1;
    const char *two = "GET_LOG_LEVEL\nLIST_PROFILES\n";
    (void)!write(sv[1], two, strlen(two));
    handle_client(sv[0], 0);
    char rb[4096] = {0}; ssize_t n = read(sv[1], rb, sizeof rb - 1);
    /* each answer ends with a NUL byte (1.50.1): search all bytes received */
    CHECK(n > 0 && memmem(rb, (size_t)n, "LOG_LEVEL=", 10) && memmem(rb, (size_t)n, "PROFILES_START", 14),
          "two pipelined commands both answered");
    CHECK(n > 0 && rb[n - 1] == '\0' && memchr(rb, '\0', (size_t)n) != rb + n - 1,
          "every answer ends with a NUL byte (1.50.1)");

    int small = 4096; setsockopt(sv[0], SOL_SOCKET, SO_SNDBUF, &small, sizeof small);
    int dropped = 0;
    for (int i = 0; i < 2000 && !dropped; i++) {
        (void)!write(sv[1], "GET_PROFILE 0\n", 14);
        dropped = handle_client(sv[0], 0);
    }
    CHECK(dropped && client_fds[0] == -1, "client that never reads is dropped instead of blocking");
    close(sv[1]);

    /* 9b. a packet full of slow commands (1.52.3: 78 x SET_MANUAL blocked the
     * loop for 39 s): one turn at a time, nothing lost, also when the client
     * has closed the connection already */
    int sb[2]; socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0, sb);
    client_fds[0] = sb[0]; num_clients = 1; client_buffer_len[0] = 0;
    m_write_ms = 300; m_writes = 0; m_cpu = 50;
    (void)!write(sb[1], "SET_MANUAL 41\nSET_MANUAL 42\nSET_MANUAL 43\nGET_LOG", 49);
    shutdown(sb[1], SHUT_WR);
    handle_client(sb[0], 0);
    CHECK(m_writes == 1 && client_has_command(0), "a slow command ends the client's turn, the rest waits (1.52.3)");
    handle_client(sb[0], 0);
    handle_client(sb[0], 0);
    CHECK(m_writes == 3 && m_last_write == 43 && !client_has_command(0) && client_fds[0] >= 0,
          "waiting commands run in order, also after the client closed its side");
    handle_client(sb[0], 0);
    CHECK(client_fds[0] == -1, "then the closed connection is dropped");
    close(sb[1]); m_write_ms = 0;

    /* 10. systemd notify message reaches NOTIFY_SOCKET */
    int ns = socket(AF_UNIX, SOCK_DGRAM, 0);
    struct sockaddr_un a = {.sun_family = AF_UNIX};
    const char *name = "dcc-test-notify";
    memcpy(a.sun_path + 1, name, strlen(name));
    bind(ns, (struct sockaddr *)&a, (socklen_t)(offsetof(struct sockaddr_un, sun_path) + 1 + strlen(name)));
    setenv("NOTIFY_SOCKET", "@dcc-test-notify", 1);
    sd_notify_msg("WATCHDOG=1");
    char nb[64] = {0}; recv(ns, nb, sizeof nb - 1, MSG_DONTWAIT);
    CHECK(strcmp(nb, "WATCHDOG=1") == 0, "sd_notify WATCHDOG=1 delivered");

    /* STATUS reports the EC duty of each fan (v1.19.2) */
    char want[64];
    cmd("STATUS\n");
    snprintf(want, sizeof want, "GPU_FAN_DUTY=%d\n", current_fan_duty);
    CHECK(strstr(resp, "CPU_FAN_DUTY=50\n") && strstr(resp, want) && strstr(resp, "CPU_FAN_RPM=3011\n"),
          "STATUS: EC duty where the EC answers, the daemon's duty where it does not");
    m_cpu_duty = 0;                     /* EC driven via command 0x99: register stays 0 while spinning */
    cmd("STATUS\n");
    snprintf(want, sizeof want, "CPU_FAN_DUTY=%d\n", current_fan_duty);
    CHECK(strstr(resp, want) != NULL, "EC duty register reading 0 at 3011 RPM -> the daemon's duty is shown, not 0%");

    /* 11. no fan control (no module, no allowed direct EC access, v1.41.0):
     * monitoring only, nothing is written, not even the fail-safe */
    CHECK(strstr(resp, "EC_DIRECT=disabled\n") && !strstr(resp, "EC_REASON="), "STATUS: EC_DIRECT reported, no reason while controlling");
    monitor_only = 1;
    m_writes = 0;
    m_cpu = -1; steps(6);                /* sensor failure would normally force 100% */
    m_cpu = 99; steps(3);                /* emergency temperature */
    CHECK(m_writes == 0, "monitor only: no fan writes, also not for sensor failure or emergency");
    CHECK(strncmp(cmd("SET_MANUAL 50\n"), "ERROR Fan control not available", 31) == 0, "monitor only: SET_MANUAL refused with the reason");
    CHECK(m_writes == 0, "monitor only: refused command wrote nothing");
    cmd("STATUS\n");
    CHECK(strstr(resp, "EC_ACCESS=") && strstr(resp, "EC_REASON=") && strstr(resp, "GPU_STATE="),
          "monitor only: STATUS carries EC_REASON and still the GPU state");
    monitor_only = 0; m_cpu = 50;

    /* 12. the module goes away while the daemon runs, no direct EC access:
     * monitoring only from then on, the fail-safe on shutdown writes nothing */
    steps(2);
    m_backend = "none"; m_writes = 0;
    steps(3);
    CHECK(monitor_only == 1 && m_writes == 0, "module gone: monitoring only, no fan writes");
    fail_safe_fan_max("daemon shutting down");
    CHECK(m_writes == 0, "module gone: the shutdown fail-safe writes nothing");
    cmd("STATUS\n");
    CHECK(strstr(resp, "EC_ACCESS=none\n") && strstr(resp, "EC_REASON="), "module gone: STATUS reports no access with the reason");
    m_backend = "module"; monitor_only = 0;

    /* 1.52.7: the PID file of a crashed daemon may name any other program */
    pid_t other = fork();
    if (other == 0) { prctl(PR_SET_NAME, "dcc-fan-daemon"); pause(); _exit(0); }
    usleep(200000);
    CHECK(is_fan_daemon((int)other), "PID file: another running fan daemon is recognized");
    kill(other, SIGKILL);
    waitpid(other, NULL, 0);
    CHECK(!is_fan_daemon((int)other) && !is_fan_daemon((int)getppid()) && !is_fan_daemon((int)getpid()) &&
          !is_fan_daemon(0) && !is_fan_daemon(-1), "PID file: an ended process or another program does not stop the start");

    printf("\n%d failure(s)\n", fails);
    return fails != 0;
}
