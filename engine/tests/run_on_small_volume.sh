#!/bin/sh
# Runs a test program with SIDEMAN_TEST_SMALL_VOLUME naming a real, nearly empty RAM disk (tmpfs) of 16 MiB, for the
# free-space test of the model downloader (task P2.3; plan §10.1 allows fault injection through a full RAM disk).
#
# When SIDEMAN_TEST_SMALL_VOLUME is already set (CI mounts the RAM disk with sudo), the program runs directly.
# Otherwise the RAM disk is mounted in a private user and mount namespace, which needs no administrator rights;
# the mount disappears with the namespace when the program ends.
#
# Usage: run_on_small_volume.sh <program> [arguments...]
set -eu

if [ -n "${SIDEMAN_TEST_SMALL_VOLUME:-}" ]; then
    exec "$@"
fi

if ! command -v unshare >/dev/null 2>&1; then
    echo "run_on_small_volume.sh: unshare (util-linux) is needed to mount a test RAM disk" >&2
    exit 1
fi

volume_root="${TMPDIR:-/tmp}"
# shellcheck disable=SC2016 # the inner script expands its own positional parameters
exec unshare --user --map-root-user --mount sh -c '
    set -eu
    volume=$(mktemp -d "$1/sideman-small-volume-XXXXXX")
    mount -t tmpfs -o size=16m sideman-small-volume "$volume"
    shift
    status=0
    SIDEMAN_TEST_SMALL_VOLUME="$volume" "$@" || status=$?
    umount "$volume"
    rmdir "$volume"
    exit $status
' run_on_small_volume "$volume_root" "$@"
