---
paths:
  - "engine/src/transcribe/**"
  - "engine/transcribe/**"
  - "notation/**"
---
# Transcription and notation rules

- Spec: plan §8.10. Constants and defaults come from the pinned Basic Pitch commit (ADR from P8.1); never tune
  silently: instrument-profile changes need T3a results in an ADR.
- Deterministic: no randomness, no clock reads (callers pass dates in), no locale-dependent number formatting.
- Parity tests compare with committed reference vectors; regenerate them only via transcribe-reference.yml.
- A transcription failure must never alter or delete the audio take.
- MusicXML output must validate against MusicXML 4.0 (tools/ci/validate_musicxml.py); MIDI must pass tools/ci/check_smf.py.
- Notation code never runs on the audio thread.
