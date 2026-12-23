#!/bin/sh
# T8 REAPER acceptance (plan §10.2): runs tools/reaper/acceptance.py with REAPER from $SIDEMAN_REAPER_BIN.
exec python3 "$(dirname "$0")/acceptance.py" "$@"
