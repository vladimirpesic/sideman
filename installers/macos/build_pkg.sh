#!/bin/sh
# Builds Sideman's macOS installer (plan §9.2, §11; task P9.1) with pkgbuild and productbuild:
#
#   build_pkg.sh VERSION PLUGINS_FOLDER OUTPUT.pkg
#
# PLUGINS_FOLDER holds the signed universal Sideman.vst3, Sideman.component and Sideman.clap (CI's macOS artifact).
# Each becomes a component package for /Library/Audio/Plug-Ins/{VST3,Components,CLAP}; the product package shows the
# readme with the quarantine instructions and lets the user leave out a format.
set -eu

if [ "$#" -ne 3 ]; then
    sed -n '2,8p' "$0" | sed 's/^# \{0,1\}//' >&2
    exit 2
fi
version=$1
plugins=$2
output=$3
here=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

component() {
    id=$1
    bundle=$2
    folder=$3
    if [ ! -d "$plugins/$bundle" ]; then
        echo "build_pkg: $plugins/$bundle is missing" >&2
        exit 1
    fi
    mkdir -p "$work/root-$id"
    ditto "$plugins/$bundle" "$work/root-$id/$bundle"
    # Plugins stay where they are installed: macOS must not "relocate" them to a copy it finds elsewhere.
    pkgbuild --analyze --root "$work/root-$id" "$work/$id.plist"
    plutil -replace 0.BundleIsRelocatable -bool NO "$work/$id.plist"
    set -- --root "$work/root-$id" --component-plist "$work/$id.plist" --identifier "com.bass1st.sideman.$id" \
        --version "$version" --install-location "/Library/Audio/Plug-Ins/$folder"
    if [ "$id" = au ]; then
        set -- "$@" --scripts "$here/scripts"
    fi
    pkgbuild "$@" "$work/packages/sideman-$id.pkg"
}

mkdir -p "$work/packages"
component vst3 Sideman.vst3 VST3
component au Sideman.component Components
component clap Sideman.clap CLAP

cat > "$work/distribution.xml" <<XML
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
    <title>Sideman $version</title>
    <readme file="README.txt"/>
    <options customize="allow" require-scripts="false" hostArchitectures="arm64,x86_64"/>
    <domains enable_localSystem="true"/>
    <os-version min="11.0"/>
    <choices-outline>
        <line choice="vst3"/>
        <line choice="au"/>
        <line choice="clap"/>
    </choices-outline>
    <choice id="vst3" title="VST3" description="Sideman as a VST3 plugin.">
        <pkg-ref id="com.bass1st.sideman.vst3"/>
    </choice>
    <choice id="au" title="Audio Unit" description="Sideman as an Audio Unit (Logic Pro, GarageBand and others).">
        <pkg-ref id="com.bass1st.sideman.au"/>
    </choice>
    <choice id="clap" title="CLAP" description="Sideman as a CLAP plugin.">
        <pkg-ref id="com.bass1st.sideman.clap"/>
    </choice>
    <pkg-ref id="com.bass1st.sideman.vst3">sideman-vst3.pkg</pkg-ref>
    <pkg-ref id="com.bass1st.sideman.au">sideman-au.pkg</pkg-ref>
    <pkg-ref id="com.bass1st.sideman.clap">sideman-clap.pkg</pkg-ref>
</installer-gui-script>
XML

productbuild --distribution "$work/distribution.xml" --package-path "$work/packages" \
    --resources "$here/resources" "$output"
echo "$output"
