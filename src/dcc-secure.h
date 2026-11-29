// SPDX-License-Identifier: GPL-2.0-only
/*
 * dcc-secure.h
 * Security helpers shared by the root daemons:
 *   - authorization of socket clients (SO_PEERCRED + group membership)
 *   - safe reading/writing of files inside a user's home directory
 */

#ifndef DUDES_CONTROL_CENTER_SECURE_H
#define DUDES_CONTROL_CENTER_SECURE_H

#include <stddef.h>

/* Members of this group (and root) may send commands to the daemons.
 * Membership is read from the group database on every connection,
 * so adding a user takes effect immediately (no re-login needed). */
#ifndef DCC_AUTH_GROUP
#define DCC_AUTH_GROUP "dudes-control-center"
#endif

/* Check whether the peer of a connected AF_UNIX socket may use the daemon.
 * Returns 1 if authorized, 0 if not. Logs the decision for denied peers. */
int dcc_peer_authorized(int client_fd);

/* Send a "permission denied" error to the client and close the socket. */
void dcc_reject_client(int client_fd);

/* Ignore SIGPIPE so a client that disconnects early cannot kill the daemon. */
void dcc_ignore_sigpipe(void);

/*
 * Files in a user's home directory are written by root daemons.
 * To stop symlink/hardlink tricks from redirecting root's writes (or reads)
 * to system files, all I/O is done with the file-system identity
 * (setfsuid/setfsgid) of the user that owns the file's directory,
 * never follows a symlink in the last path component, and writes are atomic
 * (temp file + fsync + rename).
 */

/* Read a whole regular file. Returns a malloc'd NUL-terminated buffer
 * (caller frees) or NULL on error / if larger than max_size.
 * *out_len (optional) receives the length. */
char *dcc_user_file_read(const char *path, size_t max_size, size_t *out_len);

/* Atomically replace path with data. Returns 0 on success, -1 on error. */
int dcc_user_file_write(const char *path, const char *data, size_t len);

/* Exclusive lock for a read-modify-write of path (1.50.2): flock() on
 * "<path>.lock", created with the owner's identity. The GUI, the CPU daemon
 * and the keyboard daemon all rewrite profiles.json; without the lock two
 * saves at the same moment lost one section's update. Waits up to
 * DCC_LOCK_WAIT_MS, then gives up (returns -1: the caller saves anyway,
 * so a process holding the lock forever cannot stop the daemons saving).
 * Returns a descriptor for dcc_user_file_unlock(). */
#define DCC_LOCK_WAIT_MS 2000
int dcc_user_file_lock(const char *path);
void dcc_user_file_unlock(int fd);

/*
 * Which user's ~/.config/dudes-control-center/profiles.json the root daemons
 * use (they run with HOME=/root). First match wins:
 *   1. $DCC_PROFILES_PATH (absolute path, e.g. from a systemd drop-in)
 *   2. the user named in DCC_USER_FILE (written by the package on install)
 *   3. the first member of the DCC_AUTH_GROUP group
 *   4. the user with uid 1000 (first desktop user on Debian/Ubuntu/Mint)
 * Returns a static buffer, or NULL if no user was found.
 */
#ifndef DCC_USER_FILE
#define DCC_USER_FILE "/etc/dudes-control-center/user"
#endif
const char *dcc_profiles_path(void);

#endif /* DUDES_CONTROL_CENTER_SECURE_H */
