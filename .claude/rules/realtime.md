---
paths:
  - "plugins/**/*.cpp"
  - "plugins/**/*.h"
---
# Real-time and host rules

- processBlock and anything it calls: no locks, no allocation, no logging, no exceptions, no file or network I/O.
- Share data with the audio thread only via atomics, lock-free FIFOs, or atomically swapped shared_ptr to immutable data
  (release old buffers on the message thread).
- REAPER API calls only on the message thread; wrap edits in Undo_BeginBlock2/Undo_EndBlock2.
- Playback is driven by host position (timeInSeconds / PPQ); it must also work during offline rendering.
