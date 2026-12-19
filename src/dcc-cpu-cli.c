// SPDX-License-Identifier: GPL-2.0-only
/*
 * dcc-cpu-cli.c
 * Command-line interface for controlling CPU frequency profiles
 *
 * Usage:
 *   ./dcc-cpu-cli                    - Show CPU status (default)
 *   ./dcc-cpu-cli --list-profiles    - List custom CPU profiles
 *   ./dcc-cpu-cli --apply-profile 0  - Apply custom profile by index
 *   ./dcc-cpu-cli --governor performance - Set governor
 *   ./dcc-cpu-cli --hard-limit 3.8   - Set hard limit (GHz)
 *   ./dcc-cpu-cli --hard-limit-get   - Get hard limit
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/stat.h>
#include <errno.h>
#include <poll.h>
#include <stdint.h>
#include <inttypes.h>

#ifndef CPU_SOCKET_PATH   /* overridable for tests */
#define CPU_SOCKET_PATH "/run/dcc-cpu.sock"
#endif
#define CPU_BUFFER_SIZE 16384    /* the daemon's longest reply */
#define REPLY_TIMEOUT_MS 5000
#define PROGRAM_NAME "dcc-cpu-cli"

/* --- Daemon socket communication --- */

static int connect_to_cpu_daemon(void) {
    struct stat st;
    if (stat(CPU_SOCKET_PATH, &st) != 0) {
        fprintf(stderr, "Error: CPU daemon socket not found at %s. Is the daemon running?\n", CPU_SOCKET_PATH);
        return -1;
    }

    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) {
        fprintf(stderr, "Error: Failed to create socket: %s\n", strerror(errno));
        return -1;
    }

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, CPU_SOCKET_PATH, sizeof(addr.sun_path) - 1);

    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        fprintf(stderr, "Error: Failed to connect to CPU daemon: %s\n", strerror(errno));
        close(fd);
        return -1;
    }

    return fd;
}

/* One command, one reply. The daemon ends every reply with a NUL byte; it may
 * arrive in parts (1.52.7: one read() without a time limit before). */
static const char *send_command(int fd, const char *cmd, char *response, size_t resp_size) {
    if (fd < 0) return NULL;

    /* The daemon reads newline-terminated commands */
    char line[1024];
    int n = snprintf(line, sizeof(line), "%s\n", cmd);
    if (n < 0 || (size_t)n >= sizeof line) {
        fprintf(stderr, "Error: Command too long\n");
        return NULL;
    }
    if (send(fd, line, (size_t)n, MSG_NOSIGNAL) != n) {
        fprintf(stderr, "Error: Failed to send command: %s\n", strerror(errno));
        return NULL;
    }

    size_t got = 0;
    while (got < resp_size - 1) {
        struct pollfd p = { .fd = fd, .events = POLLIN };
        int r = poll(&p, 1, REPLY_TIMEOUT_MS);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) {
            fprintf(stderr, "Error: No answer from the CPU daemon\n");
            return NULL;
        }
        ssize_t k = read(fd, response + got, resp_size - 1 - got);
        if (k < 0) {
            fprintf(stderr, "Error: Failed to read response: %s\n", strerror(errno));
            return NULL;
        }
        if (k == 0) break;                       /* closed, e.g. after "Permission denied" */
        if (memchr(response + got, '\0', (size_t)k)) return response;
        got += (size_t)k;
    }
    response[got] = '\0';
    if (got == 0) {
        fprintf(stderr, "Error: The CPU daemon closed the connection\n");
        return NULL;
    }
    return response;
}

/* Print the daemon's answer to a change; an error is the exit code as well */
static int print_answer(const char *resp) {
    int ok = strncmp(resp, "OK", 2) == 0;
    fputs(resp, ok ? stdout : stderr);
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}

/* --- Mode implementations --- */

static void print_value(const char *resp, const char *key) {
    const char *tmp = strstr(resp, key);
    if (!tmp) return;
    tmp += strlen(key);
    /* Print up to newline */
    const char *nl = strchr(tmp, '\n');
    if (nl) {
        fwrite(tmp, 1, nl - tmp, stdout);
    } else {
        fputs(tmp, stdout);
    }
    putchar('\n');
}

static int run_default_mode(int fd) {
    char response[CPU_BUFFER_SIZE];
    const char *resp = send_command(fd, "STATUS", response, sizeof(response));
    if (!resp) return EXIT_FAILURE;

    if (!strncmp(resp, "ERROR", 5)) return print_answer(resp);
    printf("=== Dudes Control Center - CPU Status ===\n");

    const char *tmp = strstr(resp, "NUM_CPUS=");
    if (tmp) {
        int num_cpus = atoi(tmp + 9);
        printf("CPU Cores: %d\n", num_cpus);
    }

    tmp = strstr(resp, "CPU_TEMP=");
    if (tmp) {
        int temp = atoi(tmp + 9);
        printf("CPU Temperature: %d°C\n", temp);
    }

    tmp = strstr(resp, "CPU_LOAD=");
    if (tmp) {
        double load = atof(tmp + 9);
        printf("CPU Load: %.1f%%\n", load);
    }

    tmp = strstr(resp, "CPU_POWER_W=");
    if (tmp && atof(tmp + 12) >= 0) {
        const char *lim = strstr(resp, "CPU_POWER_LIMIT_W=");
        int l = lim ? atoi(lim + 18) : -1;
        if (l > 0) printf("Package Power: %.1f W (sustained limit %d W)\n", atof(tmp + 12), l);
        else printf("Package Power: %.1f W\n", atof(tmp + 12));
    }

    tmp = strstr(resp, "ON_AC=");
    if (tmp) {
        int on_ac = atoi(tmp + 6);
        printf("Power: %s\n", on_ac ? "AC" : "Battery");
    }

    printf("Active Profile: ");
    print_value(resp, "ACTIVE_GOVERNOR=");

    printf("Min Frequency: ");
    print_value(resp, "MIN_FREQ=");

    printf("Max Frequency: ");
    print_value(resp, "MAX_FREQ=");

    /* battery charge limit (1.46.0), only where the battery offers one */
    tmp = strstr(resp, "BATTERY_LIMIT=");
    if (tmp && atoi(tmp + 14) >= 0) {
        int lim = atoi(tmp + 14);
        const char *dev = strstr(resp, "BATTERY_LIMIT_DEVICE=");
        char name[64] = "";
        if (dev) sscanf(dev + 21, "%63[^\n]", name);
        if (lim >= 100) printf("Charge Limit: off (%s)\n", name);
        else printf("Charge Limit: %d%% (%s)\n", lim, name);
    }

    return EXIT_SUCCESS;
}

static int run_battery_limit(int fd, const char *arg) {
    char *end = NULL;
    long pct = !strcmp(arg, "off") ? 100 : strtol(arg, &end, 10);
    if (strcmp(arg, "off") && (end == arg || *end || pct < 50 || pct > 100)) {
        fprintf(stderr, "Error: --battery-limit takes a percentage from 50 to 100, or off\n");
        return EXIT_FAILURE;
    }
    char cmd[64], response[CPU_BUFFER_SIZE];
    snprintf(cmd, sizeof cmd, "SET_BATTERY_LIMIT|%ld", pct);
    const char *resp = send_command(fd, cmd, response, sizeof response);
    if (!resp) return EXIT_FAILURE;
    return print_answer(resp);
}

static int run_list_profiles(int fd) {
    char response[CPU_BUFFER_SIZE];
    const char *resp = send_command(fd, "LIST_CUSTOM_PROFILES", response, sizeof(response));
    if (!resp) return EXIT_FAILURE;

    if (!strncmp(resp, "ERROR", 5)) return print_answer(resp);
    printf("=== Custom CPU Profiles ===\n");
    printf("%s", resp);
    return EXIT_SUCCESS;
}

static int run_apply_profile(int fd, int idx) {
    char cmd[64];
    char response[CPU_BUFFER_SIZE];

    snprintf(cmd, sizeof(cmd), "APPLY_CUSTOM_PROFILE|%d", idx);
    const char *resp = send_command(fd, cmd, response, sizeof(response));
    if (!resp) return EXIT_FAILURE;

    return print_answer(resp);
}

static int run_set_governor(int fd, const char *governor) {
    char cmd[128];
    char response[CPU_BUFFER_SIZE];

    snprintf(cmd, sizeof(cmd), "SET_GOVERNOR|%s", governor);
    const char *resp = send_command(fd, cmd, response, sizeof(response));
    if (!resp) return EXIT_FAILURE;

    return print_answer(resp);
}

static int run_set_hard_limit(int fd, double ghz) {
    uint64_t hz = (uint64_t)(ghz * 1000000000.0 + 0.5);
    char cmd[64];
    char response[CPU_BUFFER_SIZE];

    snprintf(cmd, sizeof(cmd), "SET_HARD_LIMIT|%" PRIu64, hz);
    const char *resp = send_command(fd, cmd, response, sizeof(response));
    if (!resp) return EXIT_FAILURE;

    return print_answer(resp);
}

/* Daemon log level (1.34.3): SET_LOG_LEVEL|<level>, GET_LOG_LEVEL */
static int run_log_level(int fd, const char *level) {
    char cmd[64];
    char response[CPU_BUFFER_SIZE];
    if (level) snprintf(cmd, sizeof(cmd), "SET_LOG_LEVEL|%.20s", level);
    else snprintf(cmd, sizeof(cmd), "GET_LOG_LEVEL");
    const char *resp = send_command(fd, cmd, response, sizeof(response));
    if (!resp) return EXIT_FAILURE;
    printf("%s", resp);
    return strncmp(resp, "ERROR", 5) == 0 ? EXIT_FAILURE : EXIT_SUCCESS;
}

static int run_get_hard_limit(int fd) {
    char response[CPU_BUFFER_SIZE];
    const char *resp = send_command(fd, "GET_HARD_LIMIT", response, sizeof(response));
    if (!resp) return EXIT_FAILURE;

    const char *tmp = strstr(resp, "HARD_LIMIT=");
    if (tmp) {
        uint64_t hz = (uint64_t)strtoull(tmp + 11, NULL, 10);
        double ghz = (double)hz / 1000000000.0;
        printf("Hard Limit: %.2f GHz\n", ghz);
    } else {
        return print_answer(resp);
    }
    return EXIT_SUCCESS;
}

static void print_usage(void) {
    printf("Usage: %s [OPTIONS]\n", PROGRAM_NAME);
    printf("\n");
    printf("Dudes Control Center - CLI interface for CPU frequency control\n");
    printf("\n");
    printf("Options:\n");
    printf("  (none)               Show CPU status (default)\n");
    printf("  --list-profiles      List custom CPU frequency profiles\n");
    printf("  --apply-profile <N>  Apply custom profile by index\n");
    printf("  --governor <name>    Set governor (performance, schedutil, powersave, etc.)\n");
    printf("  --hard-limit <GHz>   Set hard frequency limit in GHz (e.g. 3.8)\n");
    printf("  --hard-limit-get     Show current hard frequency limit\n");
    printf("  --battery-limit <N|off>  Stop charging the battery at N%% (50-100), or off\n");
    printf("  --log-level <LEVEL>  Set the daemon log level (ERROR, WARN, INFO, DEBUG)\n");
    printf("  --log-level-get      Show the daemon log level\n");
    printf("  --help               Show this help message\n");
    printf("\n");
    printf("Examples:\n");
    printf("  %s                     # Show current CPU status\n", PROGRAM_NAME);
    printf("  %s --list-profiles     # List all custom profiles\n", PROGRAM_NAME);
    printf("  %s --apply-profile 0   # Apply first custom profile\n", PROGRAM_NAME);
    printf("  %s --governor performance  # Set performance governor\n", PROGRAM_NAME);
    printf("  %s --hard-limit 3.8    # Set hard limit to 3.8 GHz\n", PROGRAM_NAME);
    printf("  %s --hard-limit-get    # Show current hard limit\n", PROGRAM_NAME);
    printf("  %s --log-level DEBUG   # Log every command, also STATUS\n", PROGRAM_NAME);
}

int main(int argc, char *argv[]) {
    /* Check for help first (no connection needed) */
    if (argc > 1) {
        for (int i = 1; i < argc; i++) {
            if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
                print_usage();
                return EXIT_SUCCESS;
            }
        }
    }

    /* Connect to CPU daemon */
    int fd = connect_to_cpu_daemon();
    if (fd < 0) {
        return EXIT_FAILURE;
    }

    /* Default mode - show status */
    if (argc == 1) {
        int result = run_default_mode(fd);
        close(fd);
        return result;
    }

    /* Parse arguments */
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--list-profiles") == 0) {
            int result = run_list_profiles(fd);
            close(fd);
            return result;
        }

        if (strcmp(argv[i], "--apply-profile") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Error: --apply-profile requires an index argument\n");
                print_usage();
                close(fd);
                return EXIT_FAILURE;
            }
            const char *num = argv[++i];
            char *end = NULL;
            long idx = strtol(num, &end, 10);
            if (end == num || *end || idx < 0 || idx > 9999) {
                fprintf(stderr, "Error: '%s' is not a profile index (see --list-profiles)\n", num);
                close(fd);
                return EXIT_FAILURE;
            }
            int result = run_apply_profile(fd, (int)idx);
            close(fd);
            return result;
        }

        if (strcmp(argv[i], "--governor") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Error: --governor requires a name argument\n");
                print_usage();
                close(fd);
                return EXIT_FAILURE;
            }
            int result = run_set_governor(fd, argv[++i]);
            close(fd);
            return result;
        }

        if (strcmp(argv[i], "--hard-limit") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Error: --hard-limit requires a GHz value argument\n");
                print_usage();
                close(fd);
                return EXIT_FAILURE;
            }
            const char *num = argv[++i];
            char *end = NULL;
            double ghz = strtod(num, &end);
            if (end == num || *end || !(ghz > 0 && ghz < 1000)) {
                fprintf(stderr, "Error: Hard limit must be a positive GHz value\n");
                close(fd);
                return EXIT_FAILURE;
            }
            int result = run_set_hard_limit(fd, ghz);
            close(fd);
            return result;
        }

        if (strcmp(argv[i], "--log-level") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Error: --log-level requires a level argument (ERROR, WARN, INFO, DEBUG)\n");
                close(fd);
                return EXIT_FAILURE;
            }
            int result = run_log_level(fd, argv[++i]);
            close(fd);
            return result;
        }

        if (strcmp(argv[i], "--log-level-get") == 0) {
            int result = run_log_level(fd, NULL);
            close(fd);
            return result;
        }

        if (strcmp(argv[i], "--battery-limit") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Error: --battery-limit requires a percentage (50-100) or off\n");
                close(fd);
                return EXIT_FAILURE;
            }
            int result = run_battery_limit(fd, argv[++i]);
            close(fd);
            return result;
        }

        if (strcmp(argv[i], "--hard-limit-get") == 0) {
            int result = run_get_hard_limit(fd);
            close(fd);
            return result;
        }

        fprintf(stderr, "Error: Unknown option '%s'\n", argv[i]);
        print_usage();
        close(fd);
        return EXIT_FAILURE;
    }

    close(fd);
    return EXIT_SUCCESS;
}
