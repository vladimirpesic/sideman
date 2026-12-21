// AU checks that go through the Audio Unit API itself (macOS only).
#pragma once

#include "Checks.h"

namespace sideman::testhost
{
// Opens the installed Sideman AU through the Audio Component API, configures its inputs the way AU hosts do and
// renders noise through it (plan §8.2, §10.2 T5). Audio Unit version 2 has no disabled buses: a host leaves the song
// input unconnected instead. Each input has its own stream format, so a mono song can go with a stereo part. JUCE's AU
// hosting cannot set up either case, because it applies the AU's in/out channel pairs to every bus.
void checkAudioUnitSongInput(Checks& checks);
} // namespace sideman::testhost
