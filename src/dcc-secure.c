// SPDX-License-Identifier: GPL-2.0-only
/*
 * dcc-secure.c
 * Security helpers shared by the root daemons (see header for details).
 */

#define _GNU_SOURCE
#include "dcc-secure.h"
#include "dcc-log.h"

#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <limits.h>
#include <pwd.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/fsuid.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

/* ------------------------------------------------------------------------ */
/* Socket client authorization                                              */
/* ------------------------------------------------------------------------ */

static int user_in_group(const struct passwd *pw, gid_t gid) {
    if (pw->pw_gid == gid) return 1;

    int ngroups = 64;
    gid_t *groups = malloc(sizeof(gid_t) * (size_t)ngroups);
    if (!groups) return 0;

    if (getgrouplist(pw->pw_name, pw->pw_gid, groups, &ngroups) < 0) {
        /* ngroups now holds the required size */
        gid_t *bigger = realloc(groups, sizeof(gid_t) * (size_t)ngroups);
        if (!bigger) { free(groups); return 0; }
        groups = bigger;
        if (getgrouplist(pw->pw_name, pw->pw_gid, groups, &ngroups) < 0) {
            free(groups);
            return 0;
        }
    }

    int found = 0;
    for (int i = 0; i < ngroups; i++) {
        if (groups[i] == gid) { found = 1; break; }
    }
    free(groups);
    return found;
}

/* Rejected connections (1.52.7): anyone may connect, so anyone could fill the
 * log. At most AUTH_LOG_MAX lines a minute, then their number. */
#define AUTH_LOG_MAX 5
#define AUTH_LOG_SEC 60

static int auth_log_allowed(void) {
    static time_t since = 0;
    static unsigned lines = 0, left_out = 0;
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    if (since == 0 || ts.tv_sec - since >= AUTH_LOG_SEC) {
        if (left_out)
            LOG_WARN("[AUTH] %u more rejected connections not logged", left_out);
        since = ts.tv_sec ? ts.tv_sec : 1;
        lines = left_out = 0;
    }
    if (lines < AUTH_LOG_MAX) {
        if (++lines == AUTH_LOG_MAX)
            LOG_WARN("[AUTH] Many rejected connections: the next ones within %d s are only counted", AUTH_LOG_SEC);
        return 1;
    }
    left_out++;
    return 0;
}

#define AUTH_WARN(...) do { if (auth_log_allowed()) LOG_WARN(__VA_ARGS__); } while (0)

int dcc_peer_authorized(int client_fd) {
    struct ucred cred;
    socklen_t len = sizeof(cred);

    if (getsockopt(client_fd, SOL_SOCKET, SO_PEERCRED, &cred, &len) != 0 || len != sizeof(cred)) {
        AUTH_WARN("[AUTH] Cannot read peer credentials: %s - rejecting client", strerror(errno));
        return 0;
    }

    if (cred.uid == 0) return 1;

    struct group *gr = getgrnam(DCC_AUTH_GROUP);
    if (!gr) {
        AUTH_WARN("[AUTH] Group '%s' does not exist - only root may connect (rejected uid=%u pid=%d)",
                  DCC_AUTH_GROUP, (unsigned)cred.uid, (int)cred.pid);
        return 0;
    }
    gid_t auth_gid = gr->gr_gid;   /* copy before the next NSS call reuses the buffer */

    /* 1.50.2: the peer's own groups (from the kernel) first. The user
     * database lookups below can be slow with LDAP/SSSD, and the fan daemon
     * runs them in its control loop. They stay as the fallback: a user just
     * added to the group has it there before logging in again. */
    if (cred.gid == auth_gid) return 1;
#ifdef SO_PEERGROUPS
    {
        gid_t pg[256];
        socklen_t pl = sizeof pg;
        if (getsockopt(client_fd, SOL_SOCKET, SO_PEERGROUPS, pg, &pl) == 0) {
            for (size_t i = 0; i < pl / sizeof pg[0]; i++)
                if (pg[i] == auth_gid) return 1;
        }
    }
#endif

    struct passwd *pw = getpwuid(cred.uid);
    if (!pw) {
        AUTH_WARN("[AUTH] Unknown uid %u (pid %d) - rejecting client", (unsigned)cred.uid, (int)cred.pid);
        return 0;
    }

    if (user_in_group(pw, auth_gid)) return 1;

    AUTH_WARN("[AUTH] Rejected client uid=%u (%s) pid=%d: not a member of group '%s'",
              (unsigned)cred.uid, pw->pw_name, (int)cred.pid, DCC_AUTH_GROUP);
    return 0;
}

void dcc_reject_client(int client_fd) {
    static const char msg[] = "ERROR Permission denied: user is not in group '" DCC_AUTH_GROUP "'\n";
    /* Best effort; never block and never raise SIGPIPE */
    (void)!send(client_fd, msg, sizeof(msg) - 1, MSG_NOSIGNAL | MSG_DONTWAIT);
    close(client_fd);
}

void dcc_ignore_sigpipe(void) {
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = SIG_IGN;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGPIPE, &sa, NULL);
}

/* ------------------------------------------------------------------------ */
/* File I/O with the identity of the file's owner                           */
/* ------------------------------------------------------------------------ */

typedef struct {
    int switched;
} FsIdentity;

/* A symlink on the way to the config directory may only be root's (e.g.
 * /home -> /var/home) or belong to the directory's owner (dotfile setups). One
 * owned by someone else - e.g. ~/.config pointed into another user's home -
 * would make root act on that user's file with that user's identity (1.50.2). */
typedef struct {
    int found;              /* a symlink that is not root's */
    int mixed;              /* of more than one user */
    uid_t uid;
} LinkOwners;

/* Open a directory step by step, each component relative to the open one
 * before it (1.52.7). What was checked is what is used: checking the path by
 * name and opening it by name again left a moment in between to exchange a
 * component. Returns an O_PATH descriptor, -1 with errno otherwise. */
static int walk_to_dir(const char *dir, LinkOwners *links) {
    char rest[PATH_MAX];
    if (snprintf(rest, sizeof rest, "%s", dir) >= (int)sizeof rest) { errno = ENAMETOOLONG; return -1; }
    int cur = open(rest[0] == '/' ? "/" : ".", O_PATH | O_DIRECTORY | O_CLOEXEC);
    if (cur < 0) return -1;

    int followed = 0;
    for (;;) {
        char *p = rest;
        while (*p == '/') p++;
        if (!*p) return cur;
        size_t len = strcspn(p, "/");
        char name[NAME_MAX + 1];
        if (len > NAME_MAX) { close(cur); errno = ENAMETOOLONG; return -1; }
        memcpy(name, p, len);
        name[len] = '\0';
        p += len;
        while (*p == '/') p++;
        int last = *p == '\0';
        memmove(rest, p, strlen(p) + 1);

        struct stat st;
        int next = openat(cur, name, O_PATH | O_NOFOLLOW | O_CLOEXEC);
        if (next < 0 || fstat(next, &st) != 0) {
            int err = errno;
            if (next >= 0) close(next);
            close(cur);
            errno = err;
            return -1;
        }
        if (S_ISLNK(st.st_mode) && !last) {
            char target[PATH_MAX], joined[PATH_MAX];
            ssize_t n = readlinkat(next, "", target, sizeof target - 1);
            close(next);
            if (n <= 0 || ++followed > 40) { close(cur); errno = ELOOP; return -1; }
            target[n] = '\0';
            if (snprintf(joined, sizeof joined, "%s/%s", target, rest) >= (int)sizeof joined) {
                close(cur);
                errno = ENAMETOOLONG;
                return -1;
            }
            memcpy(rest, joined, strlen(joined) + 1);
            if (st.st_uid != 0) {
                if (links->found && links->uid != st.st_uid) links->mixed = 1;
                links->found = 1;
                links->uid = st.st_uid;
            }
            if (target[0] == '/') {
                close(cur);
                cur = open("/", O_PATH | O_DIRECTORY | O_CLOEXEC);
                if (cur < 0) return -1;
            }
            continue;
        }
        close(cur);
        if (!S_ISDIR(st.st_mode)) { close(next); errno = ENOTDIR; return -1; }
        cur = next;
    }
}

/* Open the directory that contains path and find its owner. It must be a real
 * directory (not a symlink) owned by a non-root user. *name is the file's
 * name in it. Returns a descriptor for the *at() functions, -1 otherwise. */
static int open_user_dir(const char *path, const char **name, uid_t *uid, gid_t *gid) {
    char dir[PATH_MAX];
    size_t n = strlen(path);
    if (n == 0 || n >= sizeof(dir)) return -1;
    memcpy(dir, path, n + 1);

    char *slash = strrchr(dir, '/');
    if (!slash) return -1;
    *name = path + (slash - dir) + 1;
    if (slash == dir) slash[1] = '\0'; else *slash = '\0';

    LinkOwners links = {0};
    struct stat st;
    int fd = walk_to_dir(dir, &links);
    if (fd < 0 && errno == ENOTDIR) {
        LOG_ERROR("[SECURE] %s is not a real directory (symlink or other) - refusing file access", dir);
        errno = EPERM;
        return -1;
    }
    if (fd < 0 || fstat(fd, &st) != 0) {
        int err = errno;
        LOG_WARN("[SECURE] Cannot open directory %s: %s", dir, strerror(err));
        if (fd >= 0) close(fd);
        errno = err;
        return -1;
    }
    if (links.found && (links.mixed || links.uid != st.st_uid)) {
        LOG_ERROR("[SECURE] The path %s has a symlink of uid %u, the directory belongs to uid %u - refusing file access",
                  dir, (unsigned)links.uid, (unsigned)st.st_uid);
        close(fd);
        errno = EPERM;
        return -1;
    }
    if (st.st_uid == 0 && geteuid() == 0) {
        LOG_ERROR("[SECURE] %s is owned by root; expected the desktop user. "
                  "Fix with: sudo chown <user>: %s", dir, dir);
        close(fd);
        errno = EPERM;
        return -1;
    }
    *uid = st.st_uid;
    *gid = st.st_gid;
    return fd;
}

/* Switch file-system uid/gid to the target user. While the fsuid is non-zero
 * the kernel also drops CAP_DAC_OVERRIDE & co., so every access is checked
 * exactly as if the user had made it. No-op when not running as root. */
static int fs_switch(uid_t uid, gid_t gid, FsIdentity *id) {
    id->switched = 0;
    if (geteuid() != 0) return 0;

    /* Root's supplementary groups would still apply after setfsgid.
     * The daemons never need them, so drop them once (process-wide). */
    static int groups_dropped = 0;
    if (!groups_dropped) {
        if (setgroups(0, NULL) != 0) {
            LOG_ERROR("[SECURE] setgroups(0) failed: %s", strerror(errno));
            return -1;
        }
        groups_dropped = 1;
    }

    setfsgid(gid);
    setfsuid(uid);
    /* setfsuid/setfsgid return the previous value; calling with -1 queries */
    if ((uid_t)setfsuid((uid_t)-1) != uid || (gid_t)setfsgid((gid_t)-1) != gid) {
        LOG_ERROR("[SECURE] Failed to switch file-system identity to %u:%u", (unsigned)uid, (unsigned)gid);
        setfsuid(0);
        setfsgid(0);
        return -1;
    }
    id->switched = 1;
    return 0;
}

static void fs_restore(FsIdentity *id) {
    if (!id->switched) return;
    setfsuid(0);
    setfsgid(0);
    id->switched = 0;
}

static char *read_fd_all(int fd, size_t max_size, size_t *out_len) {
    struct stat st;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) return NULL;
    if (st.st_size < 0 || (size_t)st.st_size > max_size) return NULL;

    size_t cap = (size_t)st.st_size + 1;
    char *buf = malloc(cap);
    if (!buf) return NULL;

    size_t total = 0;
    while (total < cap - 1) {
        ssize_t r = read(fd, buf + total, cap - 1 - total);
        if (r < 0) {
            if (errno == EINTR) continue;
            free(buf);
            return NULL;
        }
        if (r == 0) break;
        total += (size_t)r;
    }
    buf[total] = '\0';
    if (out_len) *out_len = total;
    return buf;
}

char *dcc_user_file_read(const char *path, size_t max_size, size_t *out_len) {
    uid_t uid; gid_t gid;
    const char *name;
    int dir = path ? open_user_dir(path, &name, &uid, &gid) : -1;
    if (dir < 0) return NULL;

    FsIdentity id;
    if (fs_switch(uid, gid, &id) != 0) { close(dir); return NULL; }

    char *buf = NULL;
    int err = 0;
    /* O_NONBLOCK: never hang on a FIFO planted in place of the file */
    int fd = openat(dir, name, O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
    if (fd >= 0) {
        buf = read_fd_all(fd, max_size, out_len);
        if (!buf) {
            err = EINVAL;
            LOG_WARN("[SECURE] %s is not a regular file or exceeds %zu bytes", path, max_size);
        }
        close(fd);
    } else {
        err = errno;
        if (err != ENOENT) {
            LOG_WARN("[SECURE] Cannot open %s for reading: %s", path, strerror(err));
        }
    }

    fs_restore(&id);
    close(dir);
    errno = err;   /* lets callers tell "missing" (ENOENT) from real errors */
    return buf;
}

int dcc_user_file_write(const char *path, const char *data, size_t len) {
    uid_t uid; gid_t gid;
    const char *name;
    int dir = path && data ? open_user_dir(path, &name, &uid, &gid) : -1;
    if (dir < 0) return -1;

    char tmp[NAME_MAX + 1];
    FsIdentity id;
    if (snprintf(tmp, sizeof(tmp), "%s.tmp.%d", name, (int)getpid()) >= (int)sizeof(tmp) ||
        fs_switch(uid, gid, &id) != 0) {
        close(dir);
        return -1;
    }

    int ret = -1;
    mode_t mode = 0644;
    struct stat st;
    if (fstatat(dir, name, &st, AT_SYMLINK_NOFOLLOW) == 0 && S_ISREG(st.st_mode)) {
        mode = st.st_mode & 0666;   /* keep the existing permissions */
    }

    unlinkat(dir, tmp, 0);  /* leftover from a crash; unlink never follows symlinks */
    int fd = openat(dir, tmp, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, mode);
    if (fd < 0) {
        LOG_ERROR("[SECURE] Cannot create %s (for %s): %s", tmp, path, strerror(errno));
        goto out;
    }

    size_t written = 0;
    while (written < len) {
        ssize_t w = write(fd, data + written, len - written);
        if (w < 0) {
            if (errno == EINTR) continue;
            LOG_ERROR("[SECURE] Write to %s failed: %s", tmp, strerror(errno));
            close(fd);
            unlinkat(dir, tmp, 0);
            goto out;
        }
        written += (size_t)w;
    }
    fchmod(fd, mode);  /* creation mode is filtered by umask */

    if (fsync(fd) != 0 || close(fd) != 0) {
        LOG_ERROR("[SECURE] Flushing %s failed: %s", tmp, strerror(errno));
        unlinkat(dir, tmp, 0);
        goto out;
    }

    /* rename() replaces a symlink at path instead of following it */
    if (renameat(dir, tmp, dir, name) != 0) {
        LOG_ERROR("[SECURE] Cannot replace %s: %s", path, strerror(errno));
        unlinkat(dir, tmp, 0);
        goto out;
    }
    ret = 0;

out:
    fs_restore(&id);
    close(dir);
    return ret;
}

int dcc_user_file_lock(const char *path) {
    uid_t uid; gid_t gid;
    char lock[NAME_MAX + 1];
    const char *name;
    int dir = path ? open_user_dir(path, &name, &uid, &gid) : -1;
    if (dir < 0) return -1;

    FsIdentity id;
    if (snprintf(lock, sizeof lock, "%s.lock", name) >= (int)sizeof lock || fs_switch(uid, gid, &id) != 0) {
        close(dir);
        return -1;
    }
    int fd = openat(dir, lock, O_RDWR | O_CREAT | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK, 0600);
    int err = errno;
    fs_restore(&id);
    close(dir);
    if (fd < 0) {
        LOG_WARN("[SECURE] Cannot open lock file %s: %s - saving without lock", lock, strerror(err));
        return -1;
    }
    struct stat st;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
        close(fd);
        return -1;
    }
    for (int waited = 0; ; waited += 50) {
        if (flock(fd, LOCK_EX | LOCK_NB) == 0) return fd;
        if (errno != EWOULDBLOCK && errno != EINTR) break;
        if (waited >= DCC_LOCK_WAIT_MS) {
            LOG_WARN("[SECURE] %s is still locked after %d ms - saving without lock", lock, DCC_LOCK_WAIT_MS);
            break;
        }
        usleep(50 * 1000);
    }
    close(fd);
    return -1;
}

void dcc_user_file_unlock(int fd) {
    if (fd >= 0) close(fd);   /* closing releases the flock */
}

/* ------------------------------------------------------------------------ */
/* Which user's profiles.json the daemons use (see secure.h)                 */

static const struct passwd *dcc_config_user(const char **how) {
    struct passwd *pw = NULL;

    /* 2. user chosen at install time */
    FILE *f = fopen(DCC_USER_FILE, "r");
    if (f) {
        char name[256] = "";
        if (fscanf(f, "%255s", name) == 1 && name[0]) {
            pw = getpwnam(name);
            if (pw && pw->pw_uid != 0) { fclose(f); *how = DCC_USER_FILE; return pw; }
            LOG_WARN("[CONFIG] %s names '%s', which is not a usable user", DCC_USER_FILE, name);
        }
        fclose(f);
    }

    /* 3. first regular member of the control group */
    struct group *gr = getgrnam(DCC_AUTH_GROUP);
    if (gr && gr->gr_mem) {
        for (char **m = gr->gr_mem; *m; m++) {
            pw = getpwnam(*m);
            if (pw && pw->pw_uid != 0) { *how = "group " DCC_AUTH_GROUP; return pw; }
        }
    }

    /* 4. first desktop user */
    pw = getpwuid(1000);
    if (pw) { *how = "uid 1000"; return pw; }
    return NULL;
}

const char *dcc_profiles_path(void) {
    static char path[PATH_MAX];
    static char last[PATH_MAX];
    const char *how = NULL;

    const char *env = getenv("DCC_PROFILES_PATH");
    if (env && env[0] == '/') {
        snprintf(path, sizeof path, "%s", env);
        how = "DCC_PROFILES_PATH";
    } else {
        const struct passwd *pw = dcc_config_user(&how);
        if (!pw || !pw->pw_dir || pw->pw_dir[0] != '/') {
            if (last[0] != '-') {
                LOG_ERROR("[CONFIG] No desktop user found for profiles.json (set it in %s)", DCC_USER_FILE);
                snprintf(last, sizeof last, "-");
            }
            return NULL;
        }
        snprintf(path, sizeof path, "%s/.config/dudes-control-center/profiles.json", pw->pw_dir);
    }

    if (strcmp(path, last) != 0) {   /* log once per change, not on every read */
        LOG_INFO("[CONFIG] Using %s (from %s)", path, how);
        snprintf(last, sizeof last, "%s", path);
    }
    return path;
}
