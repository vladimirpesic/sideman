Sideman for Linux
=================

Sideman listens to your song and plays a new part for this track: drums, bass, guitar, keys and more, in time and
in key. It comes as a VST3 and a CLAP plugin.

Install
-------

    ./install.sh            for this user: ~/.vst3 and ~/.clap/Sideman
    sudo ./install.sh --system
                            for every user: /usr/lib/vst3 and /usr/lib/clap/Sideman

Then rescan plugins in your DAW and add Sideman to a track. The first time, Sideman downloads its sound engine
(several GB); you can keep working while it downloads.

Sideman needs a 64-bit x86 computer with glibc 2.39 or later (Ubuntu 24.04 or newer, Fedora 40 or newer).

Uninstall
---------

    ./install.sh --uninstall            (add --system for an installation for every user)

The sound engine's files and kept takes stay in ~/.local/share/sideman; delete that folder to remove them.

Licences: see THIRD_PARTY_NOTICES.md. Sideman itself: see LICENSE.
