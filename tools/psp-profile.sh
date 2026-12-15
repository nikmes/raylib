#!/usr/bin/env bash
# psp-profile.sh - run one raylib-psp workload under the PSP Performance Studio sampler.
#
# Locks the lane, clears stale sampler output, resets the console, starts the app, starts
# sampler.prx after the warm-up, waits for samples.bin/done.txt, imports the trace and
# prints the hotpaths table. Unlocks the lane on every exit path.
#
#   PSP_LANE_OWNER=studio-1 tools/psp-profile.sh \
#       --lane b --prx app.prx --elf app.elf --module psp_2d_showcase \
#       --seconds 5 --rate 1000 --warmup 2 --out /tmp/run1 [--label "baseline"]
#
# The PRX must be a PSP_PROFILE_SELF=1 build: it writes host0:/sampler/app.txt so the
# sampler can attribute user samples to the ELF.
set -euo pipefail

usage() {
    sed -n '2,14p' "$0" | sed 's/^# \{0,1\}//'
    exit 2
}

LANE=""; PRX=""; ELF=""; MODULE=""
SECONDS_N=5; RATE=1000; WARMUP=2; OUT=""; LABEL=""
while [ $# -gt 0 ]; do
    case "$1" in
        --lane) LANE=${2:-}; shift 2 ;;
        --prx) PRX=${2:-}; shift 2 ;;
        --elf) ELF=${2:-}; shift 2 ;;
        --module) MODULE=${2:-}; shift 2 ;;
        --seconds) SECONDS_N=${2:-}; shift 2 ;;
        --rate) RATE=${2:-}; shift 2 ;;
        --warmup) WARMUP=${2:-}; shift 2 ;;
        --out) OUT=${2:-}; shift 2 ;;
        --label) LABEL=${2:-}; shift 2 ;;
        -h|--help) usage ;;
        *) echo "psp-profile: unknown argument $1" >&2; usage ;;
    esac
done

[ -n "$LANE" ] && [ -n "$PRX" ] && [ -n "$ELF" ] && [ -n "$MODULE" ] || {
    echo "psp-profile: --lane, --prx, --elf and --module are required" >&2; usage
}
case "$LANE" in a|A) LANE=a ;; b|B) LANE=b ;; *) echo "psp-profile: --lane must be a or b" >&2; exit 2 ;; esac
case "$SECONDS_N" in ''|*[!0-9]*) echo "psp-profile: --seconds must be a positive integer" >&2; exit 2 ;; esac
case "$RATE" in ''|*[!0-9]*) echo "psp-profile: --rate must be a positive integer" >&2; exit 2 ;; esac
case "$WARMUP" in ''|*[!0-9]*) echo "psp-profile: --warmup must be a non-negative integer" >&2; exit 2 ;; esac
[ "$SECONDS_N" -gt 0 ] || { echo "psp-profile: --seconds must be > 0" >&2; exit 2; }
[ "$RATE" -gt 0 ] || { echo "psp-profile: --rate must be > 0" >&2; exit 2; }

REPO=$(cd "$(dirname "$0")/.." && pwd)
LANE_TOOL="$REPO/tools/psp-lane.sh"
STUDIO=${PSP_STUDIO_DIR:-/home/psp/psp-performance-studio}
CLI="$STUDIO/build/host-release/tools/cli/psp-studio-cli"
ANALYZER="$STUDIO/build/host-release/tools/trace-analyzer/trace-analyzer"
SAMPLER="$STUDIO/target/psp/sampler/sampler.prx"

# Pre-flight validation: every check here runs before any console reset.
for f in "$PRX" "$ELF"; do
    [ -f "$f" ] && [ -r "$f" ] || { echo "psp-profile: missing input file $f" >&2; exit 1; }
done
[ -x "$CLI" ] || { echo "psp-profile: missing Studio CLI $CLI" >&2; exit 1; }
[ -x "$ANALYZER" ] || { echo "psp-profile: missing trace-analyzer $ANALYZER" >&2; exit 1; }
[ -f "$SAMPLER" ] || { echo "psp-profile: missing sampler $SAMPLER" >&2; exit 1; }
[ -x "$LANE_TOOL" ] || { echo "psp-profile: missing lane tool $LANE_TOOL" >&2; exit 1; }

PRX=$(readlink -f "$PRX")
ELF=$(readlink -f "$ELF")
STAMP=$(date -u +%Y%m%dT%H%M%SZ)
if [ -z "$OUT" ]; then
    OUT="/tmp/psp-profile-${MODULE}-${STAMP}"
fi
mkdir -p "$OUT"
OUT=$(readlink -f "$OUT")

export PSP_LANE_OWNER=${PSP_LANE_OWNER:-studio-1}
OWNER=$PSP_LANE_OWNER

eval "$("$LANE_TOOL" --lane "$LANE" env)"
export PSPDEV
export PATH="$PSPDEV/bin:$PATH"
: "${PSP_PORT:?psp-lane env did not set PSP_PORT}"
: "${HOSTFS:?psp-lane env did not set HOSTFS}"
LANE_NAME=${PSP_LANE_NAME:-$LANE}
command -v pspsh >/dev/null || { echo "psp-profile: pspsh not found under $PSPDEV/bin" >&2; exit 1; }

# Refuse a foreign lane owner or an already-attached pspsh before touching the console.
status_out=$("$LANE_TOOL" --lane "$LANE" status 2>&1 || true)
TOOK_LOCK=0
if echo "$status_out" | grep -q "free"; then
    if pgrep -ax pspsh 2>/dev/null | grep -q -- "-p $PSP_PORT\b"; then
        echo "psp-profile: another pspsh is attached to port $PSP_PORT ($LANE_NAME); refusing" >&2
        exit 3
    fi
    if ! "$LANE_TOOL" --lane "$LANE" lock --purpose "psp-profile $MODULE" >"$OUT/lock.log" 2>&1; then
        echo "psp-profile: could not lock lane $LANE" >&2
        cat "$OUT/lock.log" >&2 || true
        exit 4
    fi
    TOOK_LOCK=1
elif echo "$status_out" | grep -q "LOCKED by $OWNER "; then
    echo "psp-profile: lane $LANE already held by $OWNER; using the held lock" >&2
    if pgrep -ax pspsh 2>/dev/null | grep -q -- "-p $PSP_PORT\b"; then
        echo "psp-profile: another pspsh is attached to port $PSP_PORT ($LANE_NAME); refusing" >&2
        exit 3
    fi
else
    echo "$status_out" >&2
    echo "psp-profile: lane $LANE is not free (foreign owner or stale lock); refusing" >&2
    exit 4
fi

PIPE_PID=""
cleanup() {
    local rc=$?
    trap - EXIT INT TERM
    if [ -n "$PIPE_PID" ] && kill -0 "$PIPE_PID" 2>/dev/null; then
        kill "$PIPE_PID" 2>/dev/null || true
        pkill -P "$PIPE_PID" 2>/dev/null || true
        sleep 0.2
    fi
    if [ "$TOOK_LOCK" = "1" ]; then
        "$LANE_TOOL" --lane "$LANE" unlock >/dev/null 2>&1 || true
    fi
    exit "$rc"
}
trap cleanup EXIT INT TERM

# Console liveness check before resetting.
if ! timeout 15 pspsh -p "$PSP_PORT" -e "echo psp-profile-ok" 2>/dev/null | grep -q "psp-profile-ok"; then
    echo "psp-profile: console on port $PSP_PORT ($LANE_NAME) does not answer; refusing to reset" >&2
    exit 5
fi

SAMPLER_DIR="$HOSTFS/sampler"
rm -rf "$SAMPLER_DIR"
mkdir -p "$SAMPLER_DIR"
printf 'rate_hz=%s\nduration_ms=%s\n' "$RATE" "$((SECONDS_N * 1000))" > "$SAMPLER_DIR/request.txt"
cp "$SAMPLER" "$HOSTFS/sampler.prx"
cp "$PRX" "$HOSTFS/app.prx"

# Stage provenance before the run.
{
    echo "timestamp_utc=$STAMP"
    echo "label=$LABEL"
    echo "lane=$LANE"
    echo "lane_name=$LANE_NAME"
    echo "port=$PSP_PORT"
    echo "hostfs=$HOSTFS"
    echo "module=$MODULE"
    echo "prx=$PRX"
    echo "prx_sha256=$(sha256sum "$PRX" | awk '{print $1}')"
    echo "elf=$ELF"
    echo "elf_sha256=$(sha256sum "$ELF" | awk '{print $1}')"
    echo "sampler_prx_sha256=$(sha256sum "$SAMPLER" | awk '{print $1}')"
    echo "rate_hz=$RATE"
    echo "seconds=$SECONDS_N"
    echo "warmup=$WARMUP"
    echo "owner=$OWNER"
} > "$OUT/meta.txt"
cp "$SAMPLER_DIR/request.txt" "$OUT/request.txt"

echo "psp-profile: lane $LANE ($LANE_NAME), module $MODULE, ${RATE} Hz for ${SECONDS_N}s, warmup ${WARMUP}s -> $OUT"

# Reset, wait for the console, then launch app; after warm-up launch sampler in the same
# pspsh session (one lane, one session).
timeout 20 pspsh -p "$PSP_PORT" -e reset >"$OUT/reset.log" 2>&1 || true
sleep 7

CONSOLE_LOG="$OUT/console.log"
: > "$CONSOLE_LOG"
(
    printf './app.prx\n'
    sleep "$WARMUP"
    printf './sampler.prx\n'
    sleep $((SECONDS_N + 4))
) | timeout $((WARMUP + SECONDS_N + 45)) pspsh -p "$PSP_PORT" > "$CONSOLE_LOG" 2>&1 &
PIPE_PID=$!

# Wait for the app self-report; a missing report means attribution cannot work.
app_reported=0
for _ in $(seq 1 100); do
    if [ -s "$SAMPLER_DIR/app.txt" ]; then app_reported=1; break; fi
    kill -0 "$PIPE_PID" 2>/dev/null || break
    if grep -q "DONE" "$CONSOLE_LOG" 2>/dev/null; then break; fi
    sleep 0.1
done
if [ "$app_reported" != "1" ]; then
    echo "psp-profile: app did not write host0:/sampler/app.txt (PSP_PROFILE_SELF=1 build required?)" >&2
    if grep -q "DONE" "$CONSOLE_LOG" 2>/dev/null; then
        echo "psp-profile: app ended before the sampling window" >&2
    fi
    echo "psp-profile: console log:" >&2
    tail -40 "$CONSOLE_LOG" >&2 || true
    exit 6
fi

# Poll for sampler completion; the sampler only creates done.txt after samples.bin is closed.
waited=0
early_done=0
deadline=$((WARMUP + SECONDS_N + 30))
while [ ! -f "$SAMPLER_DIR/done.txt" ]; do
    if grep -q "DONE" "$CONSOLE_LOG" 2>/dev/null; then
        # App frame loop finished while the sampler is still running: the samples would
        # describe the post-app path, not the workload.
        early_done=1
        break
    fi
    if ! kill -0 "$PIPE_PID" 2>/dev/null; then
        # pspsh closed its session, but the app and sampler PRX keep running on the
        # console independently, so keep polling the host-side output files.
        sleep 0.2
    else
        sleep 0.1
    fi
    waited=$((waited + 1))
    if [ "$waited" -gt $((deadline * 10)) ]; then
        echo "psp-profile: sampler did not finish within ${deadline}s" >&2
        break
    fi
done

if [ "$early_done" = "1" ]; then
    echo "psp-profile: app ended before the sampling window (DONE before sampler finished); extend FRAMES/ITER" >&2
    echo "psp-profile: console log:" >&2
    tail -40 "$CONSOLE_LOG" >&2 || true
    exit 6
fi
if ! [ -f "$SAMPLER_DIR/done.txt" ]; then
    echo "psp-profile: sampler did not write done.txt (app ended or sampler failed)" >&2
    tail -40 "$CONSOLE_LOG" >&2 || true
    exit 7
fi

# Let the pspsh pipeline shut down cleanly, but do not hang on it.
for _ in $(seq 1 50); do
    kill -0 "$PIPE_PID" 2>/dev/null || break
    sleep 0.1
done
if kill -0 "$PIPE_PID" 2>/dev/null; then
    kill "$PIPE_PID" 2>/dev/null || true
    pkill -P "$PIPE_PID" 2>/dev/null || true
fi
PIPE_PID=""

[ -s "$SAMPLER_DIR/samples.bin" ] || {
    echo "psp-profile: no samples.bin written" >&2
    echo "psp-profile: console log:" >&2
    tail -40 "$CONSOLE_LOG" >&2 || true
    exit 7
}
cp "$SAMPLER_DIR/app.txt" "$OUT/app.txt"
cp "$SAMPLER_DIR/samples.bin" "$OUT/samples.bin"

"$CLI" capture --samples "$OUT/samples.bin" --output "$OUT/cpu.psptrace" > "$OUT/capture.log" 2>&1 || {
    echo "psp-profile: psp-studio-cli capture failed" >&2
    cat "$OUT/capture.log" >&2 || true
    exit 8
}
"$ANALYZER" hotpaths "$OUT/cpu.psptrace" --symbols "$MODULE=$ELF" --top 20 > "$OUT/hotpaths.txt" 2>&1 || {
    echo "psp-profile: trace-analyzer hotpaths failed" >&2
    cat "$OUT/hotpaths.txt" >&2 || true
    exit 9
}

# Summarize: the analyzer prints an `unknown` line only when unknown > 0; record 0 otherwise.
read -r samples_total user_total kernel_total < <(
    awk '/^samples / { print $2, $4, $6; exit }' "$OUT/hotpaths.txt"
)
[ -n "${samples_total:-}" ] && [ -n "${user_total:-}" ] && [ -n "${kernel_total:-}" ] || {
    echo "psp-profile: could not parse hotpaths summary" >&2
    cat "$OUT/hotpaths.txt" >&2 || true
    exit 9
}
unknown_count=$(awk '$NF == "unknown" { print $(NF-1); exit }' "$OUT/hotpaths.txt")
[ -n "$unknown_count" ] || unknown_count=0
attributed=0
if [ "${user_total:-0}" -gt 0 ]; then
    attributed=$(( user_total - unknown_count ))
fi
attributed_pct="0.0"
if [ "${user_total:-0}" -gt 0 ]; then
    attributed_pct=$(awk -v a="$attributed" -v u="$user_total" 'BEGIN { printf "%.1f", 100.0*a/u }')
fi
{
    echo "label=$LABEL"
    echo "module=$MODULE"
    echo "samples=${samples_total:-0}"
    echo "user=${user_total:-0}"
    echo "kernel=${kernel_total:-0}"
    echo "unknown=$unknown_count"
    echo "user_attributed=$attributed"
    echo "user_attributed_pct=$attributed_pct"
} > "$OUT/summary.txt"
cat "$OUT/summary.txt" >> "$OUT/meta.txt"
echo "psp-profile: samples=${samples_total:-0} user=${user_total:-0} kernel=${kernel_total:-0} unknown=$unknown_count attributed=${attributed_pct}%"

cat "$OUT/hotpaths.txt"
if [ "${user_total:-0}" -gt 0 ] && [ "$attributed" -le 0 ]; then
    echo "psp-profile: no user samples attributed; check --module/--elf and the app self-report" >&2
    exit 10
fi
