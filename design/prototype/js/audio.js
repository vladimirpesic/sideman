// Fixture songs and the simulated DAW. The project is one of the fixture songs: its stems are the DAW's tracks, and
// the stem of the instrument Sideman plays stands in for the takes (the prototype does not generate audio). Takes play
// only while the DAW plays, from their project position (D1); the 5 ms switch of §6.9 is a gain crossfade.

import { dbToGain } from "./dom.js";

export class Fixtures {
  constructor(base) {
    this.base = base;
    this.truths = new Map();
    this.captions = new Map();
    this.buffers = new Map();
    this.mono = new Map();
  }

  async load() {
    const info = await this.json("songs/render_info.json");
    const truths = await Promise.all(info.songs.map(({ song }) => this.json(`songs/${song}/truth.json`)));
    for (const truth of truths) this.truths.set(truth.id, truth);
  }

  async json(path) {
    const response = await fetch(new URL(path, this.base));
    if (!response.ok) throw new Error(`Cannot read fixtures/${path}: ${response.status}`);
    return response.json();
  }

  songs() {
    return [...this.truths.values()];
  }

  truth(id) {
    const truth = this.truths.get(id);
    if (!truth) throw new Error(`Unknown fixture song ${id}`);
    return truth;
  }

  // What ace-understand heard in the song with an Arranger set (fixtures/captions/<arranger>/, recorded by
  // tools/fixtures/record_captions.py).
  async caption(id, arranger) {
    const key = `${arranger}/${id}`;
    if (!this.captions.has(key)) {
      const response = await fetch(new URL(`captions/${key}.json`, this.base));
      this.captions.set(key, response.ok ? await response.json() : null);
    }
    return this.captions.get(key);
  }

  async buffer(context, id, track) {
    const key = `${id}/${track}`;
    if (!this.buffers.has(key)) {
      const path = track === "mix" ? `songs/${id}/mix.wav` : `songs/${id}/stems/${track}.wav`;
      const pending = fetch(new URL(path, this.base))
        .then((response) => {
          if (!response.ok) throw new Error(`Cannot read fixtures/${path}: ${response.status}`);
          return response.arrayBuffer();
        })
        .then((data) => context.decodeAudioData(data));
      this.buffers.set(key, pending);
    }
    return this.buffers.get(key);
  }

  // The stand-in for a take of an instrument: the project's own stem, else the stem of the song with the closest
  // tempo in the same time signature.
  standIn(projectId, track) {
    const project = this.truth(projectId);
    if (project.instruments.some((instrument) => instrument.track === track)) return { song: projectId, track };
    const candidates = this.songs().filter((song) => song.instruments.some((instrument) => instrument.track === track));
    candidates.sort((a, b) => {
      const metre = (song) => (song.time_signature === project.time_signature ? 0 : 1000);
      return metre(a) + Math.abs(a.bpm - project.bpm) - (metre(b) + Math.abs(b.bpm - project.bpm));
    });
    return candidates.length > 0 ? { song: candidates[0].id, track } : null;
  }
}

export function monoOf(buffer) {
  if (buffer.numberOfChannels === 1) return buffer.getChannelData(0);
  const left = buffer.getChannelData(0);
  const right = buffer.getChannelData(1);
  const mono = new Float32Array(buffer.length);
  for (let i = 0; i < buffer.length; i += 1) mono[i] = (left[i] + right[i]) * 0.5;
  return mono;
}

export function mixDown(buffers, length) {
  const mix = new Float32Array(length);
  for (const buffer of buffers) {
    const data = monoOf(buffer);
    const count = Math.min(length, data.length);
    for (let i = 0; i < count; i += 1) mix[i] += data[i];
  }
  return mix;
}

// Minimum and maximum per bucket between two times, for waveform views (§4).
export function peaks(samples, sampleRate, start, end, buckets) {
  const result = new Float32Array(buckets * 2);
  const first = Math.max(0, Math.floor(start * sampleRate));
  const last = Math.min(samples.length, Math.floor(end * sampleRate));
  const span = Math.max(1, last - first);
  for (let b = 0; b < buckets; b += 1) {
    const from = first + Math.floor((b * span) / buckets);
    const to = Math.min(last, first + Math.floor(((b + 1) * span) / buckets));
    let low = 0;
    let high = 0;
    for (let i = from; i < to; i += 1) {
      const value = samples[i];
      if (value < low) low = value;
      if (value > high) high = value;
    }
    result[b * 2] = low;
    result[b * 2 + 1] = high;
  }
  return result;
}

export function drawWaveform(canvas, data, { colour, playhead = null, playheadColour, live = false, flat = false } = {}) {
  const ratio = window.devicePixelRatio || 1;
  const width = canvas.clientWidth;
  const height = canvas.clientHeight;
  if (width === 0 || height === 0) return;
  if (canvas.width !== Math.round(width * ratio) || canvas.height !== Math.round(height * ratio)) {
    canvas.width = Math.round(width * ratio);
    canvas.height = Math.round(height * ratio);
  }
  const context = canvas.getContext("2d");
  context.setTransform(ratio, 0, 0, ratio, 0, 0);
  context.clearRect(0, 0, width, height);
  const middle = height / 2;
  context.fillStyle = colour;
  if (flat || !data) {
    context.globalAlpha = 0.5;
    context.fillRect(0, middle - 0.5, width, 1);
    context.globalAlpha = 1;
  } else {
    const buckets = data.length / 2;
    let scale = 0;
    for (let i = 0; i < data.length; i += 1) scale = Math.max(scale, Math.abs(data[i]));
    scale = scale > 0 ? (middle - 1) / scale : 0;
    const filled = live ? buckets : buckets;
    for (let x = 0; x < width; x += 1) {
      const bucket = Math.floor((x / width) * filled);
      const low = data[bucket * 2] * scale;
      const high = data[bucket * 2 + 1] * scale;
      const top = middle - Math.max(high, 0.5);
      context.fillRect(x, top, 1, Math.max(1, middle - Math.min(low, -0.5) - top));
    }
  }
  if (playhead !== null && playhead >= 0 && playhead <= 1) {
    context.fillStyle = playheadColour ?? colour;
    context.fillRect(Math.round(playhead * width) - 1, 0, 2, height);
  }
}

// --- The simulated DAW ------------------------------------------------------------------------------------------

export class Daw {
  constructor(app) {
    this.app = app;
    this.context = null;
    this.project = null;
    this.tracks = [];
    this.withheld = null;
    this.length = 0;
    this.playing = false;
    this.position = 0;
    this.startTime = 0;
    this.startPosition = 0;
    this.sources = [];
    this.take = null;
    this.loop = { on: false, start: 0, end: 0 };
    this.selection = { on: false, start: 0, end: 0 };
    this.tempo = 120;
    this.listeners = new Set();
    this.loopTimer = 0;
    this.endTimer = 0;
  }

  ensureContext() {
    if (!this.context) {
      this.context = new AudioContext({ latencyHint: "interactive" });
      this.dawBus = this.context.createGain();
      this.takeBus = this.context.createGain();
      this.dawBus.connect(this.context.destination);
      this.takeBus.connect(this.context.destination);
    }
    if (this.context.state === "suspended") this.context.resume();
    return this.context;
  }

  onChange(listener) {
    this.listeners.add(listener);
  }

  emit() {
    for (const listener of this.listeners) listener();
  }

  beatsPerBar() {
    const [numerator, denominator] = this.project.time_signature.split("/").map(Number);
    return (numerator * 4) / denominator;
  }

  barLength(tempo = this.project.bpm) {
    return (this.beatsPerBar() * 60) / tempo;
  }

  barAt(seconds) {
    return Math.floor(seconds / this.barLength() + 1e-6) + 1;
  }

  barStart(bar) {
    return (bar - 1) * this.barLength();
  }

  // "bar 17" or the beat position "3.2" of the DAW's display.
  barBeat(seconds) {
    const bar = this.barAt(seconds);
    const beat = Math.floor((seconds - this.barStart(bar)) / (60 / this.project.bpm) + 1e-6) + 1;
    return `${bar}.${beat}`;
  }

  async loadProject(truth, withheld) {
    this.stop();
    const context = this.ensureContext();
    this.project = truth;
    this.tempo = truth.bpm;
    this.withheld = withheld;
    const kept = truth.instruments.filter((instrument) => instrument.track !== withheld);
    const buffers = await Promise.all(kept.map((instrument) => this.app.fixtures.buffer(context, truth.id, instrument.track)));
    this.tracks = kept.map((instrument, index) => ({
      track: instrument.track,
      name: instrument.name,
      buffer: buffers[index],
      ticked: true,
      muted: false,
    }));
    this.length = truth.duration_s;
    this.sampleRate = buffers[0]?.sampleRate ?? 48000;
    this.position = 0;
    const bars = truth.bars;
    const half = Math.max(2, Math.floor(bars / 2));
    this.loop = { on: false, start: 0, end: this.barStart(1 + half) };
    this.selection = { on: false, start: this.barStart(2), end: Math.min(this.length, this.barStart(2 + half)) };
    this.mix = null;
    this.emit();
  }

  // The project's tracks summed to mono, optionally only the ticked ones (Grab's track picker, §6.2).
  mixdown(onlyTicked = false) {
    const tracks = this.tracks.filter((track) => !track.muted && (!onlyTicked || track.ticked));
    return mixDown(tracks.map((track) => track.buffer), Math.round(this.length * this.sampleRate));
  }

  now() {
    if (!this.playing) return this.position;
    let position = this.startPosition + (this.context.currentTime - this.startTime);
    if (this.loop.on && position >= this.loop.end) {
      const span = this.loop.end - this.loop.start;
      position = this.loop.start + ((position - this.loop.start) % span);
    }
    return Math.min(position, this.length);
  }

  play() {
    if (this.playing || !this.project) return;
    this.ensureContext();
    if (this.position >= this.length - 0.05) this.position = this.loop.on ? this.loop.start : 0;
    this.playing = true;
    this.schedule(this.position);
    this.app.onTransport("play");
    this.emit();
  }

  stop() {
    if (!this.playing) return;
    this.position = this.now();
    this.playing = false;
    this.clearSources();
    this.app.onTransport("stop");
    this.emit();
  }

  toggle() {
    if (this.playing) this.stop();
    else this.play();
  }

  seek(seconds) {
    const target = Math.min(Math.max(0, seconds), this.length);
    if (this.playing) {
      this.clearSources();
      this.schedule(target);
      this.app.onTransport("seek");
    } else {
      this.position = target;
    }
    this.emit();
  }

  clearSources() {
    clearTimeout(this.loopTimer);
    clearTimeout(this.endTimer);
    for (const source of this.sources) {
      try {
        source.stop();
      } catch {
        // A source that has not started yet cannot be stopped twice; nothing to release.
      }
      source.disconnect();
    }
    this.sources = [];
    this.stopTake();
  }

  schedule(position) {
    const context = this.context;
    this.startTime = context.currentTime + 0.03;
    this.startPosition = position;
    for (const track of this.tracks) {
      if (track.muted || position >= track.buffer.duration) continue;
      const source = context.createBufferSource();
      source.buffer = track.buffer;
      source.connect(this.dawBus);
      source.start(this.startTime, position);
      this.sources.push(source);
    }
    this.startTake(this.startTime, position, 0);
    const end = this.loop.on ? this.loop.end : this.length;
    const wait = Math.max(0, (end - position) * 1000);
    if (this.loop.on && position < this.loop.end) {
      this.loopTimer = setTimeout(() => {
        if (!this.playing) return;
        this.clearSources();
        this.schedule(this.loop.start);
        this.app.onTransport("loop");
        this.emit();
      }, wait);
    } else {
      this.endTimer = setTimeout(() => {
        if (!this.playing) return;
        this.position = this.length;
        this.playing = false;
        this.clearSources();
        this.app.onTransport("stop");
        this.emit();
      }, wait);
    }
  }

  // --- Sideman's output: the selected take --------------------------------------------------------------------

  async setTake(take, buffer) {
    const changed = this.take?.id !== take?.id;
    if (!changed) {
      this.take = take ? { ...take, buffer } : null;
      return;
    }
    const previous = this.takeSource;
    this.take = take ? { ...take, buffer } : null;
    if (!this.playing) return;
    const context = this.context;
    if (previous) {
      previous.gain.gain.setTargetAtTime(0, context.currentTime, 0.0015);
      previous.source.stop(context.currentTime + 0.01);
    }
    this.takeSource = null;
    this.startTake(context.currentTime, this.now(), 0.005);
  }

  startTake(when, position, fade) {
    if (!this.take?.buffer) return;
    const context = this.context;
    const offset = position - this.take.start;
    const duration = this.take.buffer.duration;
    if (offset >= duration) return;
    const source = context.createBufferSource();
    source.buffer = this.take.buffer;
    const gain = context.createGain();
    source.connect(gain).connect(this.takeBus);
    if (fade > 0) {
      gain.gain.setValueAtTime(0, when);
      gain.gain.linearRampToValueAtTime(1, when + fade);
    }
    if (offset >= 0) source.start(when, offset);
    else source.start(when - offset, 0);
    this.takeSource = { source, gain };
  }

  stopTake() {
    if (!this.takeSource) return;
    try {
      this.takeSource.source.stop();
    } catch {
      // Already stopped by a crossfade.
    }
    this.takeSource.source.disconnect();
    this.takeSource = null;
  }

  // With song / Alone, take level and take playback (§6.9).
  setOutput({ alone, levelDb, playback }) {
    if (!this.context) return;
    const time = this.context.currentTime;
    this.dawBus.gain.setTargetAtTime(alone ? 0 : 1, time, 0.01);
    this.takeBus.gain.setTargetAtTime(playback ? dbToGain(levelDb) : 0, time, 0.01);
  }
}
