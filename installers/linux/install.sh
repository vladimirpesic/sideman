#!/bin/sh
# Installs Sideman on Linux (plan §9.4, §11): the VST3 and the CLAP, each with the sound engine inside it.
#
#   ./install.sh                      install for this user (~/.vst3 and ~/.clap/Sideman)
#   ./install.sh --system             install for every user (/usr/lib/vst3 and /usr/lib/clap/Sideman; needs sudo)
#   ./install.sh --uninstall          remove this user's installation
#   ./install.sh --uninstall --system remove the installation for every user
#
# The sound engine's files and kept takes (~/.local/share/sideman) and the exports are never removed by this script.
set -eu

usage() {
    sed -n '2,9p' "$0" | sed 's/^# \{0,1\}//'
}

here=$(cd "$(dirname "$0")" && pwd)
scope=user
action=install
for argument in "$@"; do
    case "$argument" in
        --user) scope=user ;;
        --system) scope=system ;;
        --uninstall) action=uninstall ;;
        -h | --help)
            usage
            exit 0
            ;;
        *)
            usage >&2
            exit 2
            ;;
    esac
done

if [ "$scope" = system ]; then
    vst3_folder=/usr/lib/vst3
    clap_folder=/usr/lib/clap
    if [ "$(id -u)" -ne 0 ]; then
        echo "Installing for every user needs administrator rights: run it again with sudo." >&2
        exit 1
    fi
else
    vst3_folder="$HOME/.vst3"
    clap_folder="$HOME/.clap"
fi

if [ "$action" = uninstall ]; then
    rm -rf "$vst3_folder/Sideman.vst3" "$clap_folder/Sideman"
    echo "Sideman was removed from $vst3_folder and $clap_folder."
    echo "The sound engine's files and kept takes stay in ~/.local/share/sideman; delete that folder to remove them."
    exit 0
fi

# Sideman's sound engine needs glibc 2.39 or later (Ubuntu 24.04, Fedora 40, Debian 13 or newer).
glibc=$(getconf GNU_LIBC_VERSION 2>/dev/null | awk '{print $2}')
if [ -z "$glibc" ]; then
    echo "This system does not use glibc; Sideman needs glibc 2.39 or later." >&2
    exit 1
fi
major=${glibc%%.*}
minor=${glibc#*.}
minor=${minor%%.*}
if [ "$major" -lt 2 ] || { [ "$major" -eq 2 ] && [ "$minor" -lt 39 ]; }; then
    echo "This system has glibc $glibc; Sideman needs glibc 2.39 or later (Ubuntu 24.04 or newer)." >&2
    exit 1
fi

for part in "$here/Sideman.vst3" "$here/Sideman/Sideman.clap"; do
    if [ ! -e "$part" ]; then
        echo "The package is incomplete: $part is missing. Download it again." >&2
        exit 1
    fi
done

mkdir -p "$vst3_folder" "$clap_folder"
rm -rf "$vst3_folder/Sideman.vst3" "$clap_folder/Sideman"
cp -R "$here/Sideman.vst3" "$vst3_folder/"
cp -R "$here/Sideman" "$clap_folder/"
# Readable by everyone, writable by the owner; executables (the plugins and the engine) stay executable.
chmod -R u+rwX,go+rX,go-w "$vst3_folder/Sideman.vst3" "$clap_folder/Sideman"
echo "Sideman is installed: $vst3_folder/Sideman.vst3 and $clap_folder/Sideman."
echo "Rescan plugins in your DAW to find it."
