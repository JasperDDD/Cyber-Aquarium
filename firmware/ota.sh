#!/usr/bin/env bash
set -eo pipefail
fw=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
source "$fw/idf-env.sh" >/dev/null
exec python3 -B "$fw/ota.py" "$@"
