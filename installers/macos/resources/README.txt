Sideman for macOS

Sideman listens to your song and plays a new part for this track: drums, bass, guitar, keys and more, in time and in
key. This installer puts it in /Library/Audio/Plug-Ins as a VST3, an Audio Unit and a CLAP plugin, each with the sound
engine inside it. It runs natively on Apple silicon and Intel Macs with macOS 11 or later.

This version of Sideman is not notarised by Apple yet. If macOS refuses to open the installer, open System Settings,
Privacy & Security, and choose "Open Anyway" next to the message about Sideman's installer.

If your DAW then reports that a Sideman plugin "is damaged" or cannot be opened, remove the download quarantine from
the installed plugins in Terminal:

    sudo xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/VST3/Sideman.vst3
    sudo xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/Components/Sideman.component
    sudo xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/CLAP/Sideman.clap

Then rescan plugins in your DAW and add Sideman to a track. The first time, Sideman downloads its sound engine; you
can keep working while it downloads.

To uninstall, delete the three plugins above. The sound engine's files and kept takes are in
~/Library/Application Support/Sideman; delete that folder to remove them too.
