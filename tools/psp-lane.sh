#!/bin/bash
# psp-lane.sh - pin one console lane (port, host root, toolchain) and run code on it.
#
# Two consoles can hang off one PC, and more than one PSPLink client can be alive at once.
# A lane is the tuple that must not be shared: the console's port, the host0 root that
# bridge serves, and the toolchain whose psp/lib the session installs into. Sharing the
# first two means two clients drive one console; sharing the third means one session links
# the other session's library without knowing it.
#
#   ./tools/psp-lane.sh --lane a check          # is this lane usable, and what is in psp/lib?
#   eval "$(./tools/psp-lane.sh --lane a env)"  # PSPDEV, PORT, HOSTFS in this shell
#   ./tools/psp-lane.sh --lane a run foo.prx 20 # reset, run, wait, print the console output
#   ./tools/psp-lane.sh --lane a debug foo.elf [args]  # reset, start PRX/ELF under PSPLink gdb stub
#   ./tools/psp-lane.sh --lane a gdb foo.elf [gdb args] # attach psp-gdb to this lane's GDB port
#   ./tools/psp-lane.sh --lane a exceptions [idx]      # print PSPLink exception list/context
#   ./tools/psp-lane.sh --lane a install        # copy src/libraylib.a and the pspgu driver in
#   ./tools/psp-lane.sh --lane a up|down        # start/stop this lane's usbhostfs_pc
#   ./tools/psp-lane.sh --lane a lock --purpose "ceiling sweep"
#   ./tools/psp-lane.sh --lane a status         # who holds it, since when, and why
#   ./tools/psp-lane.sh --lane a unlock
#
# Lanes as configured here:
#   a  PSP-1000, 32 MB RAM   port 11000  root /home/psp/psp-lanes/p1000  PSPDEV /home/psp/pspdev
#   b  PSP Street (E1000), 64 MB RAM  port 10000  root /home/psp/psp-lanes/street  PSPDEV /home/psp/pspdev-street
#
# The bridge is started with the root as an explicit argument, never from a working directory:
# a usbhostfs_pc started in the wrong cwd serves the wrong tree with no error, and every
# "not found" then looks like a console fault.
#
# The overlay lines PSP_LANE_A_* / PSP_LANE_B_* below are the only place to change that.
# The guard is deliberate: a second pspsh on the lane's port makes a timing run silently
# wrong, and a run that "works" against the other lane's toolchain is not reproducible.

set -u

LANE_A_NAME="p1000"
LANE_A_PID=0x1C9
LANE_A_PORT=11000
LANE_A_ROOT=/home/psp/psp-lanes/p1000
LANE_A_PSPDEV=/home/psp/pspdev

LANE_B_NAME="street"
LANE_B_PID=0x1CA
LANE_B_PORT=10000
LANE_B_ROOT=/home/psp/psp-lanes/street
LANE_B_PSPDEV=/home/psp/pspdev-street

ROOT=$(cd "$(dirname "$0")/.." && pwd)
LANE=""
CMD=""

usage() { sed -n '2,36p' "$0" | sed 's/^# \{0,1\}//'; exit 2; }

while [ $# -gt 0 ]; do
    case "$1" in
        --lane) LANE=${2:-}; shift 2 ;;
        env|check|run|install|up|down|lock|unlock|status|debug|gdb|exceptions) CMD=$1; shift ;;
        -h|--help) usage ;;
        *) break ;;
    esac
done

OWNER=${PSP_LANE_OWNER:-${USER:-$(id -un)}}
PURPOSE=""
case "$LANE" in
    a|A) NAME=$LANE_A_NAME; PID=$LANE_A_PID; PORT=$LANE_A_PORT; HOSTFS=$LANE_A_ROOT; PSPDEV_LANE=$LANE_A_PSPDEV ;;
    b|B) NAME=$LANE_B_NAME; PID=$LANE_B_PID; PORT=$LANE_B_PORT; HOSTFS=$LANE_B_ROOT; PSPDEV_LANE=$LANE_B_PSPDEV ;;
    *) echo "psp-lane: --lane a|b is required" >&2; exit 2 ;;
esac

while [ $# -gt 0 ]; do
    case "$1" in
        --purpose) PURPOSE=${2:-}; shift 2 ;;
        --owner)   OWNER=${2:-};   shift 2 ;;
        *) break ;;
    esac
done

export PSPDEV=$PSPDEV_LANE
# PSPLink v4 host clients (matched with the v4 modules installed on both consoles)
PSPLINK_BIN=${PSPLINK_BIN:-/home/cavedev/tools/psplinkusb/bin}
if [ -x "$PSPLINK_BIN/pspsh" ] && [ -x "$PSPLINK_BIN/usbhostfs_pc" ]; then
    export PATH="$PSPLINK_BIN:$PSPDEV_LANE/bin:$PATH"
else
    export PATH=$PSPDEV_LANE/bin:$PATH
fi
GDB_PORT=$((PORT + 1))

# A client on this port means someone else is driving this console right now.
client_on_port() { pgrep -ax pspsh 2>/dev/null | grep -q -- "-p $PORT\b"; }

bridge_on_port() { pgrep -af usbhostfs_pc 2>/dev/null | grep -q -- "-b $PORT\b"; }

need_quiet() {
    if client_on_port; then
        echo "psp-lane: another pspsh is attached to port $PORT ($NAME); refusing" >&2
        exit 3
    fi
}


# ---------------------------------------------------------------------------------------
# Lane lock. A persistent holder (a subshell holding an flock on the lock file) survives
# between tool calls and dies with the session that took it; PID + owner + purpose are
# written beside it so a later client can name the holder instead of guessing.
# ---------------------------------------------------------------------------------------
# The lock lives beside the lane roots, not in /tmp: /tmp is world-writable and sticky, and
# hosts that set fs.protected_regular=2 refuse O_CREAT there on a file another user owns,
# which made the lanes unusable by a second user. The lock dir is a non-sticky, setgid,
# group-writable directory shared by the lane group; umask 002 keeps its files 0664.
LOCK_DIR=$(dirname "$HOSTFS")/.locks
if [ ! -d "$LOCK_DIR" ]; then
    LANE_GROUP=$(stat -c %G "$HOSTFS" 2>/dev/null || echo psp)
    mkdir -p "$LOCK_DIR" 2>/dev/null
    chgrp "$LANE_GROUP" "$LOCK_DIR" 2>/dev/null
    chmod 2775 "$LOCK_DIR" 2>/dev/null
fi
umask 002
LOCK=$LOCK_DIR/$PORT
INSTALL_LOCK=$LOCK_DIR/$PORT.install
lock_holder_pid() { [ -f "$LOCK.pid" ] && cat "$LOCK.pid" 2>/dev/null; }
lock_holder_alive() {
    local p; p=$(lock_holder_pid)
    # /proc rather than kill -0: kill -0 returns EPERM for a holder owned by another user.
    [ -n "$p" ] && [ -d "/proc/$p" ] && tr '\0' ' ' < "/proc/$p/cmdline" 2>/dev/null | grep -q psp-lane.sh
}
lock_owner() { [ -f "$LOCK.info" ] && cat "$LOCK.info" 2>/dev/null; }
lock_free() { ! lock_holder_alive && ! flock -n "$LOCK" true 2>/dev/null; }

lock_status() {
    if lock_holder_alive; then
        echo "lane $LANE ($NAME): LOCKED by $(lock_owner) since $(stat -c %y "$LOCK.info" 2>/dev/null | cut -c1-19)"
        echo "purpose  : $(cat "$LOCK.purpose" 2>/dev/null || echo -)"
        echo "holder   : pid $(lock_holder_pid)"
        echo "unlock   : PSP_LANE_OWNER=$(lock_owner) ./tools/psp-lane.sh --lane $LANE unlock"
    elif flock -n "$LOCK" true 2>/dev/null; then
        rm -f "$LOCK.pid" "$LOCK.info" "$LOCK.purpose"
        echo "lane $LANE ($NAME): free"
    else
        echo "lane $LANE ($NAME): locked by an anonymous holder (no live pid recorded)"
    fi
}

lock_take() {
    if lock_holder_alive; then
        echo "psp-lane: lane $LANE is locked by $(lock_owner) (pid $(lock_holder_pid)); run: --lane $LANE status" >&2
        exit 4
    fi
    (
        flock -n 9 || { echo "psp-lane: lost the race for $LOCK" >&2; exit 4; }
        echo "$OWNER" > "$LOCK.info"
        printf '%s\n' "$PURPOSE" > "$LOCK.purpose"
        echo "$BASHPID" > "$LOCK.pid"
        while :; do sleep 30 9>&-; done
    ) 9>"$LOCK" &
    sleep 1
    if lock_holder_alive; then
        echo "lane $LANE ($NAME) locked by $OWNER${PURPOSE:+ - $PURPOSE}"
        echo "remember: ./tools/psp-lane.sh --lane $LANE unlock   (PSP_LANE_OWNER=$OWNER)"
    else
        echo "psp-lane: could not take the lock (another holder is alive)" >&2
        exit 4
    fi
}

lock_release() {
    local p; p=$(lock_holder_pid)
    if ! lock_holder_alive; then
        rm -f "$LOCK.pid" "$LOCK.info" "$LOCK.purpose"
        echo "lane $LANE: already free"
        return 0
    fi
    if [ "$(lock_owner)" != "$OWNER" ] && [ "${PSP_LANE_FORCE_UNLOCK:-0}" != "1" ]; then
        echo "psp-lane: lane $LANE is held by $(lock_owner), not $OWNER (set PSP_LANE_FORCE_UNLOCK=1 to override)" >&2
        exit 4
    fi
    kill "$p" 2>/dev/null
    sleep 1
    kill -9 "$p" 2>/dev/null
    # A holder's children must not inherit the lock fd, but if one did, take it back here.
    flock -n "$LOCK" true 2>/dev/null || { fuser -k "$LOCK" >/dev/null 2>&1; sleep 1; }
    rm -f "$LOCK.pid" "$LOCK.info" "$LOCK.purpose"
    echo "lane $LANE ($NAME) unlocked"
}

# A transient run is allowed when the lane is free, or when the caller holds the lock.
need_lane() {
    if lock_holder_alive; then
        if [ "$(lock_owner)" != "$OWNER" ]; then
            echo "psp-lane: lane $LANE is held by $(lock_owner) (pid $(lock_holder_pid)); status: --lane $LANE status" >&2
            exit 4
        fi
    fi
}


# The holder already provides exclusion; taking a second flock in that case deadlocks against
# the holder itself (found the hard way). Free lanes get a non-blocking transient flock.
run_locked() {
    if lock_holder_alive && [ "$(lock_owner)" = "$OWNER" ]; then
        bash -c "$1"
    else
        flock -n "$LOCK" -c "$1"
    fi
}

exec_run() {
    if lock_holder_alive && [ "$(lock_owner)" = "$OWNER" ]; then
        exec bash -c "$1"
    else
        exec flock -n "$LOCK" -c "$1"
    fi
}

case "$CMD" in
    env)
        echo "export PSPDEV=$PSPDEV_LANE"
        echo "export PSP_LANE=$LANE"
        echo "export PSP_LANE_NAME=$NAME"
        echo "export PSP_PORT=$PORT"
        echo "export HOSTFS=$HOSTFS"
        ;;
    check)
        echo "lane     : $LANE ($NAME)"
        echo "port     : $PORT"
        echo "root     : $HOSTFS"
        echo "toolchain: $PSPDEV_LANE"
        [ -d "$PSPDEV_LANE/psp/lib" ] || { echo "MISSING: $PSPDEV_LANE/psp/lib" >&2; exit 1; }
        [ -d "$HOSTFS" ] || { echo "MISSING: $HOSTFS" >&2; exit 1; }
        bridge_on_port || { echo "MISSING: no usbhostfs_pc serving -b $PORT (run: --lane $LANE up)" >&2; exit 1; }
        served=$(pgrep -af usbhostfs_pc 2>/dev/null | awk -v pat="-b $PORT" 'index($0, pat) {print}' | sed 's/.*usbhostfs_pc//')
        case "$served" in
            *"$HOSTFS"*) echo "serving  : $HOSTFS" ;;
            *) echo "serving  : WARNING - bridge not started with the explicit root (cmdline:$served)" ;;
        esac
        if client_on_port; then echo "client   : ATTACHED (a run would collide)"; else echo "client   : none"; fi
        echo -n "libraylib: "; sha256sum "$PSPDEV_LANE/psp/lib/libraylib.a" 2>/dev/null | cut -c1-16 || echo missing
        echo -n "libGL    : "; sha256sum "$PSPDEV_LANE/psp/lib/libGL.a" 2>/dev/null | cut -c1-16 || echo missing
        ;;
    lock)   lock_take ;;
    unlock) lock_release ;;
    status) lock_status ;;
    install)
        need_lane
        need_quiet
        [ -f "$ROOT/src/libraylib.a" ] || { echo "psp-lane: no src/libraylib.a to install" >&2; exit 1; }
        flock "$INSTALL_LOCK" -c \
            "cp '$ROOT/src/libraylib.a' '$PSPDEV_LANE/psp/lib/libraylib.a' && cp '$ROOT/src/libraylib.a' '$PSPDEV_LANE/psp/lib/libraylib_meaudio.a' && PSPDEV='$PSPDEV_LANE' '$ROOT/tools/pspgu-build.sh'" \
            || { echo "psp-lane: install failed" >&2; exit 1; }
        echo "installed into $PSPDEV_LANE/psp/lib"
        ;;
    run)
        PRX=${1:-}; SLIP=${2:-14}
        [ -n "$PRX" ] || { usage; }
        [ -f "$HOSTFS/$PRX" ] || [ -f "$PRX" ] || { echo "psp-lane: $PRX not found in $HOSTFS" >&2; exit 1; }
        need_lane
        need_quiet
        exec_run "timeout 20 pspsh -p $PORT -e reset >/dev/null 2>&1; sleep 9; \
             ( printf 'cd host0:/\n./$PRX\n'; sleep $SLIP ) | timeout $((SLIP + 30)) pspsh -p $PORT 2>&1"
        ;;
    debug)
        PROG=${1:-}; shift || true
        [ -n "$PROG" ] || { usage; }
        [ -f "$HOSTFS/$PROG" ] || { echo "psp-lane: $PROG not found in $HOSTFS" >&2; exit 1; }
        need_lane
        need_quiet
        ARGS=""
        for a in "$@"; do ARGS="$ARGS $a"; done
        exec_run "timeout 20 pspsh -p $PORT -e reset >/dev/null 2>&1; sleep 9; \
             timeout 15 pspsh -p $PORT -e 'cd host0:/' >/dev/null 2>&1; \
             timeout 15 pspsh -p $PORT -e 'debug ./$PROG$ARGS' 2>&1; \
             echo \"gdb stub started: psp-gdb <elf> -ex 'target remote :$GDB_PORT'\""
        ;;
    gdb)
        ELF=${1:-}; [ -n "$ELF" ] || { usage; }
        shift || true
        need_lane
        need_quiet
        command -v psp-gdb >/dev/null 2>&1 || { echo "psp-lane: psp-gdb not found" >&2; exit 1; }
        QELf=$(printf '%q' "$ELF")
        QARGS=$(printf '%q ' "$@")
        exec_run "psp-gdb -q $QELf -ex 'target remote :$GDB_PORT' $QARGS"
        ;;
    exceptions)
        IDX=${1:-}
        need_lane
        need_quiet
        if [ -n "$IDX" ]; then
            exec_run "timeout 20 pspsh -p $PORT -e 'exlist' 2>&1; timeout 20 pspsh -p $PORT -e 'exprint $IDX' 2>&1"
        else
            exec_run "timeout 20 pspsh -p $PORT -e 'exlist' 2>&1; timeout 20 pspsh -p $PORT -e 'exprint' 2>&1"
        fi
        ;;
    up)
        if bridge_on_port; then echo "bridge already serving -b $PORT"; exit 0; fi
        [ -d "$HOSTFS" ] || { echo "psp-lane: missing root $HOSTFS" >&2; exit 1; }
        setsid nohup usbhostfs_pc -p "$PID" -b "$PORT" "$HOSTFS" > "/tmp/usbhostfs-$PORT.log" 2>&1 &
        sleep 1
        bridge_on_port && echo "bridge up: -p $PID -b $PORT root $HOSTFS" || { echo "psp-lane: bridge failed to start" >&2; exit 1; }
        ;;
    down)
        pids=$(pgrep -af usbhostfs_pc 2>/dev/null | awk -v pat="-b $PORT" 'index($0, pat) {print $1}')
        if [ -n "$pids" ]; then echo "$pids" | xargs -r kill; echo "bridge stopped for lane $LANE"; else echo "no bridge on -b $PORT"; fi
        ;;
    *)
        usage
        ;;
esac
