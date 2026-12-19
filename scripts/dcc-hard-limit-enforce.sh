#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
# dcc-hard-limit-enforce.sh
# Fail-safe enforcement script for CPU hard frequency limit.
# Reads the hard limit from profiles.json and writes it to sysfs.
# Runs independently of the daemon via systemd timer (as root).
#
# Security: profiles.json lives in a user's home directory. This script runs
# as root, so it reads the file with the identity of the directory's owner
# (setpriv) and never writes anything into the home directory.

# Whose profiles.json: same order as the daemons (dcc_profiles_path):
# $DCC_PROFILES_PATH, the user in /etc/dudes-control-center/user, the first
# member of group dudes-control-center, the user with uid 1000.
DCC_USER_FILE="${DCC_USER_FILE:-/etc/dudes-control-center/user}"
if [ -n "${DCC_PROFILES_PATH:-}" ] && [ "${DCC_PROFILES_PATH#/}" != "$DCC_PROFILES_PATH" ]; then
    PROFILES_FILE="$DCC_PROFILES_PATH"
else
    # A name that is no user (any more), or root, is skipped like in the
    # daemons (1.52.7: the script did nothing then, without a message)
    usable_user() {
        local id
        [ -n "$1" ] || return 1
        id=$(getent passwd "$1" | cut -d: -f3)
        [ -n "$id" ] && [ "$id" != 0 ]
    }
    DCC_USER=""
    FROM_FILE=""
    [ -r "$DCC_USER_FILE" ] && FROM_FILE=$(head -n 1 "$DCC_USER_FILE" | tr -d '[:space:]')
    for u in "$FROM_FILE" $(getent group dudes-control-center | cut -d: -f4 | tr ',' ' ') \
             "$(getent passwd 1000 | cut -d: -f1)"; do
        if usable_user "$u"; then DCC_USER="$u"; break; fi
    done
    [ -n "$DCC_USER" ] || exit 0    # no desktop user yet
    USER_HOME=$(getent passwd "$DCC_USER" | cut -d: -f6)
    PROFILES_FILE="$USER_HOME/.config/dudes-control-center/profiles.json"
fi
PROFILES_DIR=$(dirname "$PROFILES_FILE")
LOG_DIR="/var/log/dudes-control-center"
LOG_FILE="$LOG_DIR/HARD_LIMIT_ENFORCER.log"
LOG_MAX_BYTES=$((1024 * 1024))

mkdir -p "$LOG_DIR" 2>/dev/null

log() {
    # Simple size cap so a 10 s timer cannot fill the disk
    if [ -f "$LOG_FILE" ] && [ "$(stat -c %s "$LOG_FILE" 2>/dev/null || echo 0)" -gt "$LOG_MAX_BYTES" ]; then
        mv -f "$LOG_FILE" "$LOG_FILE.1" 2>/dev/null
    fi
    echo "[$(date '+%Y-%m-%d %H:%M:%S')] $*" >> "$LOG_FILE" 2>/dev/null
}

# The config directory must be a real directory owned by a regular user
if [ -L "$PROFILES_DIR" ]; then
    log "ERROR: $PROFILES_DIR is a symlink - refusing to use it"
    exit 1
fi
# Not there yet (1.50.4): right after installing, before the GUI first ran,
# there is no folder and so no hard limit to enforce (the CPU daemon applies
# its built-in one). Not an error: the timer runs this every 10 s.
if [ ! -e "$PROFILES_DIR" ]; then
    exit 0
fi
if [ ! -d "$PROFILES_DIR" ]; then
    log "ERROR: $PROFILES_DIR is not a directory"
    exit 1
fi
OWNER_UID=$(stat -c %u "$PROFILES_DIR")
OWNER_GID=$(stat -c %g "$PROFILES_DIR")
if [ "$OWNER_UID" = "0" ]; then
    log "ERROR: $PROFILES_DIR is owned by root; expected the desktop user"
    exit 1
fi

# Read the file as its owner; refuse to follow a symlink at the file itself
if [ -L "$PROFILES_FILE" ]; then
    log "ERROR: $PROFILES_FILE is a symlink - refusing to read it"
    exit 1
fi
CONTENT=$(setpriv --reuid="$OWNER_UID" --regid="$OWNER_GID" --clear-groups \
          head -c 1048576 -- "$PROFILES_FILE" 2>/dev/null)
if [ -z "$CONTENT" ]; then
    # Folder there, but nothing saved yet (1.50.4): nothing to enforce either.
    # Checked as the owner, since root may not see into the home directory;
    # asked as "is it missing" so a failing setpriv still logs the error.
    if setpriv --reuid="$OWNER_UID" --regid="$OWNER_GID" --clear-groups \
         test ! -e "$PROFILES_FILE" 2>/dev/null; then
        exit 0
    fi
    log "ERROR: profiles.json not readable at $PROFILES_FILE"
    exit 1
fi

# Extract cpu_hard_limit_hz (first match, digits only)
HARD_LIMIT_HZ=$(printf '%s' "$CONTENT" \
    | grep -o '"cpu_hard_limit_hz"[[:space:]]*:[[:space:]]*[0-9]*' \
    | head -n 1 | grep -o '[0-9]*$')

if ! [[ "$HARD_LIMIT_HZ" =~ ^[0-9]{6,12}$ ]]; then
    log "ERROR: Could not read a valid cpu_hard_limit_hz from profiles.json"
    exit 1
fi

# Convert Hz to kHz (sysfs uses kHz)
HARD_LIMIT_KHZ=$((HARD_LIMIT_HZ / 1000))

# Never below what the cores can run at (1.50.2): a too low value in the
# user's file must not pin the CPU at its lowest speed (the daemon refuses
# such values; this script reads the file directly)
for f in /sys/devices/system/cpu/cpufreq/policy*/cpuinfo_min_freq; do
    [ -r "$f" ] || continue
    min_khz=$(cat "$f" 2>/dev/null)
    if [ -n "$min_khz" ] && [ "$HARD_LIMIT_KHZ" -lt "$min_khz" ]; then
        log "ERROR: hard limit ${HARD_LIMIT_KHZ} kHz is below the minimum ${min_khz} kHz of $(dirname "$f") - not applied"
        exit 1
    fi
done

# Write to all policy directories
ENFORCED=0
FAILED=0
for policy_dir in /sys/devices/system/cpu/cpufreq/policy*; do
    if [ -f "$policy_dir/scaling_max_freq" ]; then
        current_max=$(cat "$policy_dir/scaling_max_freq" 2>/dev/null)
        if [ -n "$current_max" ] && [ "$current_max" -gt "$HARD_LIMIT_KHZ" ]; then
            if echo "$HARD_LIMIT_KHZ" > "$policy_dir/scaling_max_freq" 2>/dev/null; then
                ENFORCED=$((ENFORCED + 1))
            else
                FAILED=$((FAILED + 1))
                log "WARN: Failed to write max freq to $policy_dir"
            fi
        fi
    fi
done

# Only log when something happened, to keep the log readable
if [ "$ENFORCED" -gt 0 ] || [ "$FAILED" -gt 0 ]; then
    log "Hard limit ${HARD_LIMIT_HZ} Hz (${HARD_LIMIT_KHZ} kHz): enforced=$ENFORCED, failed=$FAILED"
fi
exit 0
