#!/usr/bin/env bash
set -euo pipefail
if [ "$#" -ne 2 ]; then
    echo "usage: $0 <actual.log> <baseline.log>" >&2
    exit 2
fi
norm() {
    sed -E \
        -e 's/avg_ms=[0-9.]+/avg_ms=<t>/g' \
        -e 's/fps=[0-9.]+/fps=<f>/g' \
        -e 's/work=[0-9.]+/work=<t>/g' \
        -e 's/swap=[0-9.]+/swap=<t>/g' \
        -e 's/[0-9]+\.[0-9]+ ms/<ms>/g' \
        -e 's/seed=[0-9a-f]+/seed=<seed>/g' \
        -e 's/^INFO: CAVE level=.*$/INFO: CAVE level=<generated>/' \
        -e 's/^INFO: CAVE start run seed=.*$/INFO: CAVE start run seed=<seed>/' \
        -e '/^INFO: (STATS|STAT|SPLIT|COUNT|PRESENT|FRAME|BOOT|CLOCK|TEXTURE|SHADER|RLGL|FONT|SYSTEM|PLATFORM|GL|GLAD|DISPLAY|SYSTEM|AUDIO) /d' \
        "$1" | grep -v '^[[:space:]]*$'
}
diff -u <(norm "$2") <(norm "$1")
echo "parity OK: $1 == $2"
