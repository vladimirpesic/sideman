// The prototype's Sideman: state, the flows of §6 and the simulated engine. Regions (js/regions/*.js) draw the state;
// the harness (js/harness.js) plays the DAW and the computer around it.

import { h, formatSize, formatTime, formatKey, prefersReducedMotion, append } from "./dom.js";
import { Daw, peaks } from "./audio.js";
import { Guidance, tidy, segments } from "./guidance.js";
import { Tooltips, Popovers, Toasts, SlideOver, Announcer } from "./overlays.js";
import { Header } from "./regions/header.js";
import { Listen } from "./regions/listen.js";
import { Describe } from "./regions/describe.js";
import { Generate } from "./regions/generate.js";
import { Takes } from "./regions/takes.js";
import { openSettings } from "./panels/settings.js";
import { openGuide } from "./panels/guide.js";
import { Welcome } from "./panels/welcome.js";
import { Tour } from "./panels/tour.js";

// The computers the harness can simulate, by hardware tier (plan §8.7). Times per take are the simulation's.
export const COMPUTERS = {
  gpu: {
    label: "Graphics card, 16 GB", device: "gpu", deviceName: "NVIDIA GeForce RTX 4080", memoryGb: 32,
    sets: ["ace-core", "ace-lm-1.7B", "ace-dit-base-Q8_0"], sketch: "ace-dit-turbo-Q8_0", quality: "best", takes: 2,
    perTake: { draft: 9, good: 14, best: 22 },
  },
  cpu: {
    label: "Processor, 32 GB", device: "cpu", deviceName: "AMD Ryzen 9 7950X", memoryGb: 32,
    sets: ["ace-core", "ace-lm-0.6B", "ace-dit-base-Q8_0"], sketch: "ace-dit-turbo-Q8_0", quality: "good", takes: 1,
    perTake: { draft: 52, good: 84, best: 128 },
  },
  cpuSmall: {
    label: "Processor, 16 GB", device: "cpu", deviceName: "Intel Core i5-1240P", memoryGb: 16,
    sets: ["ace-core", "ace-lm-0.6B", "ace-dit-base-Q4_K_M"], sketch: "ace-dit-turbo-Q4_K_M", quality: "draft", takes: 1,
    perTake: { draft: 78, good: 122, best: 186 },
  },
  lowMemory: {
    label: "Processor, 8 GB", device: "cpu", deviceName: "Intel Core i5-8250U", memoryGb: 8,
    sets: ["ace-core", "ace-lm-0.6B", "ace-dit-base-Q4_K_M"], sketch: "ace-dit-turbo-Q4_K_M", quality: "draft", takes: 1,
    perTake: { draft: 110, good: 170, best: 260 }, lowMemory: true,
  },
};

const MODELS_FOLDER = {
  mac: "/Users/you/Library/Application Support/Sideman/Models",
  windows: "C:\\Users\\you\\AppData\\Local\\Sideman\\Models",
  linux: "/home/you/.local/share/sideman/models",
};

const QUALITIES = ["draft", "good", "best"];
const RELIABLE_METRES = ["2/4", "3/4", "4/4", "6/8"];
const DOWNLOAD_SPEED = 24.6e6;

let nextId = 1;
const uid = (prefix) => `${prefix}${nextId++}`;

export class App {
  constructor({ spec, tokens, content, fixtures, manifest, harnessLog, logHostAction }) {
    this.spec = spec;
    this.tokens = tokens;
    this.content = content;
    this.fixtures = fixtures;
    this.manifest = manifest;
    this.logHostAction = logHostAction;
    this.guidance = new Guidance(spec, content);
    this.daw = new Daw(this);
    this.scale = 1;
    this.timers = new Set();
    this.renderQueued = false;
    this.listeners = new Set();
    this.state = this.initialState();
    this.tooltips = new Tooltips(this);
    this.popovers = new Popovers(this);
    this.toasts = new Toasts(this);
    this.slideOver = new SlideOver(this);
    this.announcer = new Announcer(this, harnessLog);
  }

  initialState() {
    return {
      env: {
        host: "reaper", os: "mac", computer: "cpu", systemReduceMotion: prefersReducedMotion(), systemDark: true,
        conditional: true, speed: 10, sidechain: "receiving", otherInstance: false, failNext: null,
        notesFail: false, grabFails: false, analysisFails: false, polishFails: false, lowSpace: false,
        tempoChangesInSong: false, metreOverride: null,
      },
      settings: {
        theme: "dark", reduceMotion: "system", tips: true, notesAuto: true, midiTiming: "asPlayed", pitchBends: false,
        autoSelect: true, embed: false, device: "auto", defaultQuality: null, memory: "auto", verbose: false,
      },
      engine: { status: "notStarted", error: null },
      setup: { welcome: false, notEnoughSpace: false, download: null, components: {}, sketch: false, tourDone: false,
        measured: false, preparedThisSession: false },
      listen: { mode: "idle", progress: 0, startedAt: 0, replacing: false, drop: null, banner: null, silentHint: false,
        hintPlays: 0 },
      song: null,
      describe: { instrument: null, text: "", chips: [], loaded: null, page: 0, set: 0, polish: null, dismissed: new Set(),
        history: [], future: [], banner: null, checkFailed: null },
      generate: { quality: "good", takes: 1, follow: "balanced", variation: "balanced",
        performance: "new", keepSeed: null, avoid: "", length: null, job: null, banner: null },
      takes: [], selectedId: null, compare: { on: false, a: null, b: null }, monitor: "song", level: 0, playback: true,
      notesShown: new Set(), placing: null, pressPlay: { shown: false, visible: false }, nextTake: 1,
      tour: null, takesBanner: null, deleted: null, trackName: "", trackNameApplied: false,
    };
  }

  // --- Lifecycle --------------------------------------------------------------------------------------------------

  mount(container) {
    this.window = h("div", { class: "plugin", role: "application", "aria-label": this.spec.text("ui.app.name") });
    this.layer = h("div", { class: "overlay-layer" });
    this.header = new Header(this);
    this.listen = new Listen(this);
    this.describe = new Describe(this);
    this.generateRegion = new Generate(this);
    this.takesRegion = new Takes(this);
    this.welcome = new Welcome(this);
    this.tour = new Tour(this);
    append(this.window, this.header.element, this.listen.element, this.describe.element, this.generateRegion.element,
      this.takesRegion.element, this.welcome.element, this.layer);
    this.tooltips.mount(this.layer, this.window);
    this.popovers.mount(this.layer);
    this.toasts.mount(this.layer);
    this.slideOver.mount(this.layer);
    this.announcer.mount(this.window);
    this.tour.mount(this.layer);
    append(container, this.window);
    this.window.addEventListener("keydown", (event) => this.onKey(event));
    this.window.addEventListener("keyup", (event) => {
      if (event.key === " " && !this.isTextField(event.target)) event.preventDefault();
    });
    this.daw.onChange(() => this.update());
    window.matchMedia("(prefers-color-scheme: dark)").addEventListener("change", (event) => {
      this.state.env.systemDark = event.matches;
      this.update();
    });
    const resize = new ResizeObserver(() => this.update());
    resize.observe(this.window);
    const frame = () => {
      this.onFrame();
      requestAnimationFrame(frame);
    };
    requestAnimationFrame(frame);
  }

  onChange(listener) {
    this.listeners.add(listener);
  }

  update() {
    if (this.renderQueued) return;
    this.renderQueued = true;
    requestAnimationFrame(() => {
      this.renderQueued = false;
      this.render();
    });
  }

  render() {
    const { settings, env } = this.state;
    const theme = settings.theme === "system" ? (env.systemDark ? "dark" : "light") : settings.theme;
    this.window.dataset.theme = theme;
    this.window.dataset.motion = this.reducedMotion() ? "reduced" : "full";
    this.window.dataset.host = this.hasReaper() ? "reaper" : "other";
    const width = this.window.offsetWidth;
    const height = this.window.offsetHeight;
    const breakpoints = this.tokens.layout.breakpoints;
    this.window.dataset.width = width < breakpoints.narrowWidth ? "narrow" : width >= breakpoints.wideWidth ? "wide" : "regular";
    this.window.dataset.height = height < breakpoints.shortHeight ? "short" : "regular";
    // D22: the check line has its own line, except in short windows, where it sits in the guidance strip.
    this.window.dataset.checkLine = this.window.dataset.height === "short" ? "strip" : "row";
    this.header.render();
    this.listen.render();
    this.describe.render();
    this.generateRegion.render();
    this.takesRegion.render();
    this.welcome.render();
    this.tour.render();
    this.popovers.follow();
    this.daw.setOutput({ alone: this.state.monitor === "alone", levelDb: this.state.level, playback: this.state.playback });
    for (const listener of this.listeners) listener();
  }

  onFrame() {
    this.listen.frame?.();
    this.takesRegion.frame?.();
    this.harnessFrame?.();
  }

  // Simulated engine time: durations are divided by the harness's speed.
  after(seconds, run) {
    const timer = setTimeout(() => {
      this.timers.delete(timer);
      run();
      this.update();
    }, (seconds * 1000) / this.state.env.speed);
    this.timers.add(timer);
    return timer;
  }

  cancelTimer(timer) {
    clearTimeout(timer);
    this.timers.delete(timer);
  }

  clearTimers() {
    for (const timer of this.timers) clearTimeout(timer);
    this.timers.clear();
    clearInterval(this.jobTicker);
    clearInterval(this.downloadTicker);
  }

  // --- Environment ------------------------------------------------------------------------------------------------

  computer() {
    return COMPUTERS[this.state.env.computer];
  }

  hasReaper() {
    return this.state.env.host === "reaper";
  }

  reducedMotion() {
    const setting = this.state.settings.reduceMotion;
    return setting === "on" || (setting === "system" && this.state.env.systemReduceMotion);
  }

  motionMs(name) {
    const durations = this.tokens.motion.durations;
    if (!this.reducedMotion()) return durations[name];
    return name === "quick" ? 0 : durations.reducedFade;
  }

  set(id) {
    const set = this.manifest.sets.find((entry) => entry.id === id);
    if (!set) throw new Error(`engine/models/manifest.json has no set ${id}`);
    return { id, name: set.display_name, size: set.files.reduce((sum, file) => sum + file.size, 0) };
  }

  // The Arranger set of the computer's tier: it listens to the song (plan §8.7).
  arranger() {
    return this.computer().sets.find((id) => id.startsWith("ace-lm-"));
  }

  tierSets() {
    return this.computer().sets.map((id) => this.set(id));
  }

  downloadSize() {
    return this.tierSets()
      .filter((set) => this.state.setup.components[set.id] !== "ready")
      .reduce((sum, set) => sum + set.size, 0);
  }

  modelsFolder() {
    return MODELS_FOLDER[this.state.env.os];
  }

  freeSpace() {
    return this.state.env.lowSpace ? 2.1e9 : 214e9;
  }

  deviceLabel() {
    return this.spec.text(this.computer().device === "gpu" ? "ui.engine.gpu" : "ui.engine.cpu");
  }

  qualityLabel(quality) {
    return this.spec.text(`ui.generate.${quality}`);
  }

  // --- Engine and setup (§5.1, §5.2, §6.1) ------------------------------------------------------------------------

  // Sets the computer up as it would be when the window opens: engine files present or not.
  boot({ filesPresent }) {
    const components = {};
    for (const set of this.tierSets()) components[set.id] = filesPresent ? "ready" : "missing";
    components[this.computer().sketch] = filesPresent && this.state.setup.sketch ? "ready" : "missing";
    this.state.setup.components = components;
    this.state.generate.quality = this.state.settings.defaultQuality ?? this.computer().quality;
    this.state.generate.takes = this.computer().takes;
    if (filesPresent) {
      this.startEngine("starting");
    } else {
      this.state.engine = { status: "filesNeeded", error: null };
      this.state.setup.welcome = true;
      this.state.setup.download = null;
    }
    this.update();
  }

  startEngine(status = "starting") {
    this.state.engine = { status, error: null };
    this.after(status === "restarting" ? 1.5 : 2.5, () => {
      if (this.state.engine.status === status) this.state.engine = { status: "ready", error: null };
    });
  }

  restartEngine() {
    const job = this.state.generate.job;
    if (job) this.failJob(null);
    this.state.generate.banner = null;
    this.popovers.close();
    this.startEngine("restarting");
    this.update();
  }

  stopEngine(errorId) {
    this.state.engine = { status: "stopped", error: errorId };
    this.update();
  }

  engineReady() {
    return this.state.engine.status === "ready";
  }

  filesMissing() {
    return ["filesNeeded", "downloading"].includes(this.state.engine.status);
  }

  startDownload() {
    const setup = this.state.setup;
    if (this.freeSpace() < this.downloadSize()) return;
    setup.welcome = false;
    setup.download = { state: "downloading", done: 0, total: this.downloadSize(), error: null };
    this.state.engine = { status: "downloading", error: null };
    this.listen.banner = null;
    this.runDownload();
    this.update();
  }

  postponeDownload() {
    this.state.setup.welcome = false;
    this.state.setup.download = { state: "postponed", done: 0, total: this.downloadSize(), error: null };
    this.update();
  }

  runDownload() {
    clearInterval(this.downloadTicker);
    let last = performance.now();
    this.downloadTicker = setInterval(() => {
      const download = this.state.setup.download;
      const now = performance.now();
      const elapsed = ((now - last) / 1000) * this.state.env.speed;
      last = now;
      if (!download || download.state !== "downloading") {
        clearInterval(this.downloadTicker);
        return;
      }
      download.done = Math.min(download.total, download.done + elapsed * DOWNLOAD_SPEED);
      if (download.done >= download.total) {
        clearInterval(this.downloadTicker);
        download.state = "checking";
        this.after(6, () => this.finishDownload());
      }
      this.update();
    }, 100);
  }

  pauseDownload() {
    const download = this.state.setup.download;
    if (download?.state === "downloading") download.state = "paused";
    this.update();
  }

  resumeDownload() {
    const download = this.state.setup.download;
    if (!download) return;
    download.state = "downloading";
    download.error = null;
    this.state.listen.banner = null;
    this.state.engine = { status: "downloading", error: null };
    this.runDownload();
    this.update();
  }

  failDownload(errorId) {
    const download = this.state.setup.download ?? { state: "downloading", done: 0, total: this.downloadSize() };
    download.state = "error";
    download.error = errorId;
    this.state.setup.download = download;
    clearInterval(this.downloadTicker);
    const fixes = {
      "err.downloadOffline": [{ label: this.spec.text("ui.download.resume"), run: () => this.resumeDownload() }],
      "err.downloadServer": [{ label: this.spec.text("ui.download.resume"), run: () => this.resumeDownload() }],
      "err.diskFull": [{ label: this.spec.text("ui.common.openFolder"), run: () => this.logHostAction(`Open folder ${this.modelsFolder()}`) }],
      "err.fileDamaged": [{ label: this.fixLabel("err.fileDamaged"), run: () => this.resumeDownload() }],
      "err.folderReadOnly": [{ label: this.spec.osText("Show in folder"), run: () => this.logHostAction(`Show ${this.modelsFolder()}`) }],
    };
    this.state.listen.banner = {
      id: errorId,
      params: { free: formatSize(this.freeSpace()), needed: formatSize(download.total - download.done), path: this.modelsFolder() },
      fixes: fixes[errorId] ?? [],
    };
    this.announcer.say(this.spec.text(errorId, this.state.listen.banner.params));
    this.update();
  }

  finishDownload() {
    const setup = this.state.setup;
    for (const set of this.tierSets()) setup.components[set.id] = "ready";
    setup.download = null;
    this.startEngine("starting");
    const size = formatSize(this.tierSets().reduce((sum, set) => sum + set.size, 0));
    this.toasts.show({
      text: this.spec.text("msg.engine.downloadDone", { size, path: this.modelsFolder() }),
      action: { label: this.spec.actions("msg.engine.downloadDone")[0], run: () => this.logHostAction(`Show ${this.modelsFolder()}`) },
      iconName: "success",
    });
    this.announcer.say(this.spec.text("a11y.downloadDone"));
    if (!setup.tourDone) this.after(3, () => this.tour.start());
  }

  // The fix buttons of an error, from the Fix column of §9.4 ("Try again; Copy diagnostics").
  fixLabels(errorId) {
    const fix = this.spec.entry(errorId).fix ?? "none";
    return fix === "none" ? [] : fix.split(/;\s*/).map((label) => this.spec.osText(label));
  }

  fixLabel(errorId) {
    return this.fixLabels(errorId)[0] ?? null;
  }

  // --- Project (harness) -------------------------------------------------------------------------------------------

  async openProject(songId, trackName) {
    this.clearTimers();
    this.popovers.close();
    this.slideOver.close(false);
    this.toasts.dismiss();
    const truth = this.fixtures.truth(songId);
    const fresh = this.initialState();
    fresh.env = this.state.env;
    fresh.settings = this.state.settings;
    fresh.setup = { ...this.state.setup, download: null, welcome: false };
    fresh.engine = this.state.engine;
    fresh.trackName = trackName;
    this.hintPlays = this.hintPlays ?? new Map();
    fresh.listen.hintPlays = this.hintPlays.get(songId) ?? 0;
    this.hintPlays.set(songId, fresh.listen.hintPlays + 1);
    this.state = fresh;
    const instrument = this.content.instrumentForTrackName(trackName);
    await this.daw.loadProject(truth, instrument);
    this.state.describe.instrument = null;
    if (instrument) this.chooseInstrument(instrument, { fromTrackName: true });
    this.state.trackNameApplied = Boolean(instrument);
    this.update();
  }

  projectMetre() {
    return this.state.env.metreOverride ?? this.daw.project.time_signature;
  }

  playedMetre(metre) {
    const [numerator] = metre.split("/").map(Number);
    if (["2/4", "2/2"].includes(metre)) return "2/4";
    if (["3/4", "3/8", "9/8"].includes(metre)) return "3/4";
    if (["4/4", "4/2", "12/8"].includes(metre)) return "4/4";
    if (["6/8", "6/4"].includes(metre)) return "6/8";
    return numerator ? "4/4" : metre;
  }

  metreReliable(metre) {
    return RELIABLE_METRES.includes(metre);
  }

  // The tempo Sideman generates at for a project tempo (plan §6.7: below 30 doubled, above 300 halved).
  generatedTempo(bpm) {
    if (bpm < 30) return bpm * 2;
    if (bpm > 300) return Math.round(bpm / 2);
    return bpm;
  }

  onTransport(event) {
    const listen = this.state.listen;
    if (event === "play") {
      this.state.pressPlay.visible = false;
      if (listen.mode === "waiting") this.beginListening(this.daw.now());
    }
    if ((event === "stop") && listen.mode === "listening") this.finishListening(this.daw.position);
    if (event === "loop" && listen.mode === "listening") this.finishListening(this.daw.loop.end);
    else if (event === "loop" && listen.mode === "waiting" && listen.waitForLoop) this.beginListening(this.daw.loop.start);
    if (event === "stop" && this.state.takes.length > 0 && !this.state.pressPlay.shown) {
      this.state.pressPlay = { shown: true, visible: true };
    }
    this.update();
  }

  // --- Listen (§6.2–§6.5) ----------------------------------------------------------------------------------------

  grabSection() {
    const daw = this.daw;
    if (daw.selection.on) return { start: daw.selection.start, end: daw.selection.end, kind: "selection" };
    if (daw.loop.on) return { start: daw.loop.start, end: daw.loop.end, kind: "loop" };
    return { start: 0, end: Math.min(daw.length, 240), kind: daw.length > 240 ? "first" : "project" };
  }

  grab() {
    const listen = this.state.listen;
    listen.banner = null;
    const ticked = this.daw.tracks.filter((track) => track.ticked && !track.muted);
    if (ticked.length === 0) {
      listen.banner = { id: "err.grabNothing", params: {}, fixes: [{ label: this.fixLabel("err.grabNothing"), run: () => this.listen.openTrackPicker() }] };
      this.announcer.say(this.spec.text("err.grabNothing"));
      this.update();
      return;
    }
    listen.mode = "reading";
    listen.progress = 0;
    const started = performance.now();
    const step = () => {
      if (this.state.listen.mode !== "reading") return;
      listen.progress = Math.min(1, (performance.now() - started) / 1200);
      if (listen.progress >= 1) {
        listen.mode = "idle";
        if (this.state.env.grabFails) {
          listen.banner = { id: "err.grabFailed", params: {}, fixes: [{ label: this.fixLabel("err.grabFailed"), run: () => this.grab() }] };
          this.announcer.say(this.spec.text("err.grabFailed"));
        } else {
          const section = this.grabSection();
          this.captured({ source: "grab", start: section.start, end: section.end, tracks: ticked.length,
            samples: this.daw.mixdown(true) });
        }
        this.update();
        return;
      }
      this.update();
      requestAnimationFrame(step);
    };
    requestAnimationFrame(step);
    this.update();
  }

  cancelCapture() {
    const listen = this.state.listen;
    listen.mode = "idle";
    listen.silentHint = false;
    this.cancelTimer(this.silentTimer);
    this.update();
  }

  listenWhilePlaying() {
    const listen = this.state.listen;
    listen.banner = null;
    // A Song input the host has not connected shows the hint before listening starts (§6.3 step 6).
    listen.silentHint = this.state.env.sidechain === "disconnected";
    if (this.daw.playing) {
      if (this.daw.loop.on) {
        listen.mode = "waiting";
        listen.waitForLoop = true;
      } else {
        this.beginListening(this.daw.now());
      }
    } else {
      listen.mode = "waiting";
      listen.waitForLoop = false;
    }
    this.update();
  }

  beginListening(position) {
    const listen = this.state.listen;
    listen.mode = "listening";
    listen.startedAt = position;
    listen.silentHint = this.state.env.sidechain === "disconnected";
    if (this.state.env.sidechain !== "receiving") {
      this.silentTimer = setTimeout(() => {
        if (this.state.listen.mode === "listening") {
          listen.silentHint = true;
          this.update();
        }
      }, 3000);
    }
    this.update();
  }

  finishListening(position) {
    const listen = this.state.listen;
    clearTimeout(this.silentTimer);
    listen.mode = "idle";
    const start = listen.startedAt;
    const end = Math.max(start, position);
    if (this.state.env.sidechain !== "receiving") {
      listen.silentHint = false;
      const [setupGuide, again] = this.fixLabels("err.listenSilent");
      listen.banner = {
        id: "err.listenSilent",
        params: {},
        fixes: [
          { label: setupGuide, run: () => this.logHostAction("Open the DAW setup guide (docs/DAW_SETUP.md)") },
          { label: again, run: () => this.listenWhilePlaying() },
        ],
      };
      this.announcer.say(this.spec.text("err.listenSilent"));
      this.update();
      return;
    }
    this.captured({ source: "listen", start, end, samples: this.daw.mixdown(false) });
  }

  // A file dropped on the Listen region (§6.4): a fixture bounce from the harness or a real audio file.
  async dropFile(file, fixtureSong) {
    const listen = this.state.listen;
    listen.banner = null;
    listen.mode = "readingFile";
    this.update();
    let buffer;
    try {
      const context = this.daw.ensureContext();
      buffer = fixtureSong
        ? await this.fixtures.buffer(context, fixtureSong, "mix")
        : await context.decodeAudioData(await file.arrayBuffer());
    } catch {
      listen.mode = "idle";
      listen.banner = { id: "err.dropUnreadable", params: { "file name": file.name }, fixes: [] };
      this.announcer.say(this.spec.text("err.dropUnreadable", { "file name": file.name }));
      this.update();
      return;
    }
    listen.mode = "idle";
    const length = Math.min(buffer.duration, 240);
    const pending = { source: "drop", fileName: file.name, fixtureSong, length, samples: monoSamples(buffer), sampleRate: buffer.sampleRate,
      cut: buffer.duration > 240 };
    if (length < 10) {
      this.tooShort(length, "drop");
      return;
    }
    listen.drop = pending;
    this.update();
  }

  placeDrop(atPlayhead) {
    const pending = this.state.listen.drop;
    if (!pending) return;
    this.state.listen.drop = null;
    const start = atPlayhead ? this.daw.now() : 0;
    if (pending.cut) this.toasts.show({ text: this.spec.text("msg.drop.limit") });
    this.captured({ ...pending, start, end: start + pending.length, offset: start });
  }

  tooShort(seconds, source) {
    const labels = /^(.+?), (.+?) or (.+?) \(/.exec(this.spec.entry("err.songTooShort").fix);
    const label = { listen: labels[1], grab: labels[2], drop: labels[3] }[source];
    const run = { listen: () => this.listenWhilePlaying(), grab: () => this.grab(), drop: () => this.logHostAction("Open a file chooser for another bounce") }[source];
    this.state.listen.banner = { id: "err.songTooShort", params: { seconds: Math.round(seconds) }, fixes: [{ label, run }] };
    this.announcer.say(this.spec.text("err.songTooShort", { seconds: Math.round(seconds) }));
    this.update();
  }

  captured({ source, start, end, samples, tracks, fileName, fixtureSong, sampleRate, offset = 0 }) {
    const listen = this.state.listen;
    const length = end - start;
    if (length < 10) {
      this.tooShort(length, source);
      return;
    }
    const rate = sampleRate ?? this.daw.sampleRate;
    const fromStart = source === "drop" ? 0 : start;
    const waveform = peaks(samples, rate, fromStart, fromStart + length, 600);
    const replaced = this.state.song !== null;
    this.state.song = {
      id: uid("song"), source, start, end, length, tracks, fileName, waveform,
      captionSong: source === "drop" ? fixtureSong : this.daw.project.id,
      analysis: "running", keyKnown: false, key: null, keyPinned: false, keyAuto: false, caption: null, styleWords: [],
      offset,
    };
    listen.replacing = false;
    listen.mode = "idle";
    if (replaced) this.toasts.show({ text: this.spec.text("msg.song.replaced") });
    this.estimateKey();
    this.analyse();
    this.update();
  }

  // The key phase of the analysis (plan §8.11): Sideman's key estimator answers within a second. The prototype has no
  // estimator, so it shows the fixture song's known key; a file of the user's own gets "Key ?".
  estimateKey() {
    const song = this.state.song;
    const id = song.id;
    setTimeout(() => {
      if (this.state.song?.id !== id) return;
      song.keyKnown = true;
      if (!song.keyPinned && !song.keyAuto) song.key = song.captionSong ? formatKey(this.fixtures.truth(song.captionSong).keyscale) : null;
      this.update();
    }, 600);
  }

  analyse() {
    const song = this.state.song;
    if (!song) return;
    song.analysis = "running";
    this.state.listen.banner = null;
    const id = song.id;
    this.after(5, async () => {
      if (this.state.song?.id !== id) return;
      const caption = song.captionSong ? await this.fixtures.caption(song.captionSong, this.arranger()) : null;
      if (this.state.env.analysisFails || !caption) {
        song.analysis = "failed";
        this.state.listen.banner = { id: "err.analysisFailed", params: {}, fixes: [{ label: this.fixLabel("err.analysisFailed"), run: () => this.analyse() }] };
        this.announcer.say(this.spec.text("err.analysisFailed"));
        if (!caption && song.source === "drop" && !song.captionSong) {
          this.logHostAction("The prototype has recorded captions only for the fixture songs, so a dropped file of your own shows the failed analysis.");
        }
        this.update();
        return;
      }
      this.analysisDone(song, caption);
    });
  }

  analysisDone(song, caption) {
    const unchanged = this.isUnchangedSuggestion();
    song.analysis = "done";
    song.caption = caption.heard.caption;
    song.styleWords = this.content.styleWords(song.caption);
    const describe = this.state.describe;
    if (describe.instrument) {
      describe.page = 0;
      if (unchanged || describe.text === "") this.loadSuggestion(this.suggestions()[0], { history: false });
    }
    this.announcer.say(this.spec.text("a11y.analysisDone", { bpm: this.daw.tempo, metre: this.projectMetre(), key: song.key ?? this.spec.text("ui.song.keyUnknown") }));
    this.update();
  }

  replaceSong() {
    this.state.listen.replacing = true;
    this.update();
  }

  cancelReplace() {
    this.state.listen.replacing = false;
    this.update();
  }

  setKey(key, { auto = false } = {}) {
    const song = this.state.song;
    if (!song) return;
    song.key = auto ? null : key;
    song.keyPinned = !auto;
    song.keyAuto = auto;
    this.update();
  }

  // --- Describe (§6.6, §6.7) -------------------------------------------------------------------------------------

  suggestions() {
    const { instrument, set } = this.state.describe;
    if (!instrument) return [];
    const song = this.state.song;
    const caption = song?.analysis === "done" ? song.caption : null;
    const ranked = this.content.rankedSuggestions(instrument, caption);
    if (set === 0) return ranked;
    const offset = (set * 3) % ranked.length;
    return [...ranked.slice(offset), ...ranked.slice(0, offset)];
  }

  suggestionById(id) {
    for (const set of this.content.suggestions.values()) {
      const found = set.find((suggestion) => suggestion.id === id);
      if (found) return found;
    }
    return null;
  }

  isUnchangedSuggestion() {
    const { loaded, text } = this.state.describe;
    const suggestion = loaded ? this.suggestionById(loaded) : null;
    return Boolean(suggestion) && suggestion.text === text;
  }

  snapshot() {
    const { text, chips, loaded } = this.state.describe;
    return { text, chips: chips.map((chip) => ({ ...chip })), loaded };
  }

  pushHistory() {
    const describe = this.state.describe;
    describe.history.push(this.snapshot());
    if (describe.history.length > 100) describe.history.shift();
    describe.future = [];
  }

  restore(snapshot) {
    const describe = this.state.describe;
    describe.text = snapshot.text;
    describe.chips = snapshot.chips.map((chip) => ({ ...chip }));
    describe.loaded = snapshot.loaded;
    this.textChanged();
  }

  undoDescription() {
    const describe = this.state.describe;
    if (describe.history.length === 0) return;
    describe.future.push(this.snapshot());
    this.restore(describe.history.pop());
  }

  redoDescription() {
    const describe = this.state.describe;
    if (describe.future.length === 0) return;
    describe.history.push(this.snapshot());
    this.restore(describe.future.pop());
  }

  // Everything that follows a change of the description: dismissals end, a running polish is cancelled.
  textChanged() {
    const describe = this.state.describe;
    describe.dismissed = new Set();
    describe.checkFailed = null;
    if (describe.polish?.state === "running") {
      this.cancelTimer(describe.polish.timer);
      describe.polish = null;
    }
    this.update();
  }

  chooseInstrument(track, { fromTrackName = false } = {}) {
    const describe = this.state.describe;
    if (describe.instrument === track) return;
    const replace = describe.text.trim() === "" || this.isUnchangedSuggestion();
    describe.instrument = track;
    describe.page = 0;
    describe.set = 0;
    if (replace) this.loadSuggestion(this.suggestions()[0], { history: !fromTrackName && describe.text !== "" });
    else this.textChanged();
    this.update();
  }

  loadSuggestion(suggestion, { history = true } = {}) {
    if (!suggestion) return;
    const describe = this.state.describe;
    if (history) this.pushHistory();
    describe.text = suggestion.text;
    describe.chips = this.content.chipsFor(describe.instrument, suggestion.text).map((chip) => ({ ...chip, id: uid("chip"), on: true }));
    describe.loaded = suggestion.id;
    describe.polish = null;
    this.textChanged();
  }

  loadText(text) {
    const describe = this.state.describe;
    this.pushHistory();
    describe.text = text;
    describe.chips = this.content.chipsFor(describe.instrument, text).map((chip) => ({ ...chip, id: uid("chip"), on: true }));
    describe.loaded = null;
    describe.polish = null;
    this.textChanged();
  }

  // Typing in the editor: chips whose phrase was changed become plain text (§6.7).
  typed(text) {
    const describe = this.state.describe;
    if (describe.text === text) return;
    if (!this.typingSnapshot) {
      this.pushHistory();
      this.typingSnapshot = true;
    }
    clearTimeout(this.typingTimer);
    this.typingTimer = setTimeout(() => {
      this.typingSnapshot = false;
    }, 800);
    describe.text = text;
    describe.chips = describe.chips.filter((chip) => !chip.on || containsPhrase(text, chip.phrase));
    this.textChanged();
  }

  toggleChip(id) {
    const describe = this.state.describe;
    const chip = describe.chips.find((entry) => entry.id === id);
    if (!chip) return;
    this.pushHistory();
    if (chip.on) {
      const parts = segments(describe.text);
      const slot = parts.findIndex((part) => part.text.toLowerCase() === chip.phrase.toLowerCase());
      chip.slot = slot < 0 ? parts.length : slot;
      describe.text = removePhrase(describe.text, chip.phrase);
      chip.on = false;
    } else {
      const parts = segments(describe.text).map((part) => part.text);
      parts.splice(Math.min(chip.slot ?? parts.length, parts.length), 0, chip.phrase);
      describe.text = tidy(parts.join(", "));
      chip.on = true;
    }
    this.textChanged();
  }

  removeChip(id) {
    const describe = this.state.describe;
    const chip = describe.chips.find((entry) => entry.id === id);
    if (!chip) return;
    this.pushHistory();
    if (chip.on) describe.text = removePhrase(describe.text, chip.phrase);
    describe.chips = describe.chips.filter((entry) => entry.id !== id);
    this.textChanged();
  }

  replaceChip(id, phrase) {
    const describe = this.state.describe;
    const chip = describe.chips.find((entry) => entry.id === id);
    if (!chip) return;
    this.pushHistory();
    if (chip.on) describe.text = replacePhrase(describe.text, chip.phrase, phrase);
    chip.phrase = phrase;
    this.textChanged();
  }

  // A phrase from a dimension menu: appended as a chip, or removed when it is already in the description (§7.2).
  togglePhrase(phrase, dimension) {
    const describe = this.state.describe;
    this.pushHistory();
    if (containsPhrase(describe.text, phrase)) {
      describe.text = removePhrase(describe.text, phrase);
      describe.chips = describe.chips.filter((chip) => chip.phrase.toLowerCase() !== phrase.toLowerCase());
    } else {
      describe.text = tidy(describe.text ? `${describe.text}, ${phrase}` : phrase);
      describe.chips.push({ id: uid("chip"), phrase, dimension, on: true });
    }
    this.textChanged();
  }

  applyFix(hint, fix) {
    const describe = this.state.describe;
    if (fix.switchTo) {
      this.state.describe.instrument = fix.switchTo;
      describe.page = 0;
      describe.set = 0;
      this.textChanged();
      return;
    }
    if (fix.openMenu) {
      this.describe.openDimensionMenu(fix.openMenu);
      return;
    }
    this.pushHistory();
    describe.text = fix.apply(describe.text);
    describe.chips = describe.chips.filter((chip) => !chip.on || containsPhrase(describe.text, chip.phrase));
    this.textChanged();
  }

  dismissHint(id) {
    this.state.describe.dismissed.add(id);
    this.update();
  }

  check() {
    const describe = this.state.describe;
    if (!describe.instrument) return { coverage: { sound: false, playing: false, feel: false, style: false }, hints: [] };
    const text = describe.polish?.state === "showing" ? describe.polish.result : describe.text;
    const result = this.guidance.check(describe.instrument, text, { bpm: this.daw.tempo, conditional: this.state.env.conditional });
    const tips = this.state.settings.tips;
    result.hints = result.hints.filter((hint) => !describe.dismissed.has(hint.id) && (tips || hint.level === "warning")).slice(0, 2);
    return result;
  }

  polish() {
    const describe = this.state.describe;
    if (!this.engineReady() || describe.text.trim() === "") return;
    const timer = this.after(3, () => {
      if (describe.polish?.timer !== timer) return;
      if (this.state.env.polishFails) {
        describe.polish = null;
        describe.checkFailed = "err.polishFailed";
        return;
      }
      const result = this.guidance.polish(describe.instrument, describe.text, this.daw.tempo);
      describe.polish = { state: "showing", result };
    });
    describe.polish = { state: "running", timer };
    describe.checkFailed = null;
    this.update();
  }

  usePolish() {
    const describe = this.state.describe;
    if (describe.polish?.state !== "showing") return;
    this.pushHistory();
    const result = describe.polish.result;
    describe.text = result;
    describe.chips = this.content.chipsFor(describe.instrument, result).map((chip) => ({ ...chip, id: uid("chip"), on: true }));
    describe.loaded = null;
    describe.polish = null;
    this.textChanged();
  }

  keepMine() {
    this.state.describe.polish = null;
    this.update();
  }

  useVariation(variation) {
    const describe = this.state.describe;
    this.pushHistory();
    describe.text = variation.text;
    describe.chips = variation.phrases.map((entry) => ({ id: uid("chip"), phrase: entry.phrase, dimension: entry.dimension, on: true }));
    describe.loaded = null;
    this.textChanged();
  }

  // --- Generate (§6.8) ---------------------------------------------------------------------------------------------

  generateReason() {
    const { setup, engine, describe, song } = this.state;
    if (setup.welcome || setup.download || this.filesMissing()) return "ui.generate.reasonNoEngineFiles";
    if (engine.status !== "ready") return "ui.generate.reasonEngineNotReady";
    if (!describe.instrument) return "ui.generate.reasonNoInstrument";
    if (describe.text.trim() === "") return "ui.generate.reasonEmpty";
    if (song && song.length < 10) return "ui.generate.reasonTooShort";
    if (song && this.computer().lowMemory && song.length > 60) return "ui.generate.reasonLowMemory";
    return null;
  }

  // Length of a part without a song (§6.8, D7): the time selection or loop, else the Length choice.
  noSongLength() {
    const daw = this.daw;
    const fits = (range) => range.end - range.start >= 10 && range.end - range.start <= 240;
    if (this.hasReaper() && daw.selection.on && fits(daw.selection)) return { kind: "selection", ...daw.selection };
    if (daw.loop.on && fits(daw.loop)) return { kind: "loop", ...daw.loop };
    return null;
  }

  lengthChoices() {
    const [choices, fallback] = this.spec.find(/\*Length\* control appears in the Generate row \(([^;]+); default ([^;]+);/).slice(1);
    return { choices: choices.split(", "), fallback };
  }

  lengthSeconds(label) {
    const match = /^(\d+)\s*(s|min)$/.exec(label);
    return match[2] === "min" ? Number(match[1]) * 60 : Number(match[1]);
  }

  generate(anchor) {
    const generate = this.state.generate;
    if (generate.job || this.generateReason()) return;
    if (!this.state.song && !this.state.setup.sketch) {
      this.generateRegion.askSketch(anchor);
      return;
    }
    this.startJob();
  }

  downloadSketchAndGenerate() {
    const sketch = this.set(this.computer().sketch);
    this.state.setup.components[sketch.id] = "ready";
    this.state.setup.sketch = true;
    this.startJob({ preparing: true });
  }

  startJob({ preparing = false } = {}) {
    const { generate, describe, song, setup } = this.state;
    const computer = this.computer();
    const perTake = computer.perTake[generate.quality];
    const timeline = [];
    if (this.state.env.otherInstance) timeline.push({ phase: "queued", seconds: 20 });
    if (!setup.preparedThisSession || preparing) timeline.push({ phase: "preparing", seconds: preparing ? 30 : 8 });
    if (song) timeline.push({ phase: "reading", seconds: 4 });
    for (let take = 1; take <= generate.takes; take += 1) {
      timeline.push({ phase: "writing", seconds: perTake * 0.55, take });
      timeline.push({ phase: "rendering", seconds: perTake * 0.3, take });
      if (!song) timeline.push({ phase: "pickingOut", seconds: perTake * 0.1, take });
      timeline.push({ phase: "locking", seconds: perTake * 0.05, take, last: true });
    }
    const instrument = describe.instrument;
    const length = song ? null : this.noSongLength();
    const lengthLabel = generate.length ?? this.lengthChoices().fallback;
    const start = song ? song.start : length ? length.start : this.daw.barStart(this.daw.barAt(this.daw.now()));
    const seeds = Array.from({ length: generate.takes }, (_, index) => (generate.performance === "keep" && generate.keepSeed
      ? generate.keepSeed : Math.floor(10000 + Math.random() * 89999) + index));
    generate.job = {
      id: uid("job"), timeline, total: timeline.reduce((sum, segment) => sum + segment.seconds, 0), elapsed: 0,
      count: generate.takes, cancelling: false, finished: 0, failAt: this.state.env.failNext ? timeline.findIndex((s) => s.phase === "rendering") : -1,
      failWith: this.state.env.failNext,
      request: {
        instrument, description: tidy(describe.text), quality: generate.quality, seeds, start,
        follow: generate.follow, variation: generate.variation, key: song ? song.key : null,
        bpm: this.daw.tempo, metre: this.projectMetre(),
        duration: song ? song.length : length ? length.end - length.start : this.lengthSeconds(lengthLabel),
      },
    };
    this.state.env.failNext = null;
    generate.banner = null;
    setup.preparedThisSession = true;
    this.runJob();
    this.update();
  }

  runJob() {
    clearInterval(this.jobTicker);
    let last = performance.now();
    this.jobTicker = setInterval(() => {
      const job = this.state.generate.job;
      if (!job || job.cancelling) {
        clearInterval(this.jobTicker);
        return;
      }
      const now = performance.now();
      job.elapsed += ((now - last) / 1000) * this.state.env.speed;
      last = now;
      let passed = 0;
      for (let index = 0; index < job.timeline.length; index += 1) {
        const segment = job.timeline[index];
        passed += segment.seconds;
        if (job.failAt === index && job.elapsed >= passed - segment.seconds * 0.6) {
          this.failJob(job.failWith);
          return;
        }
        if (segment.last && job.elapsed >= passed && job.finished < segment.take) {
          job.finished = segment.take;
          this.addTake(job, segment.take);
        }
      }
      if (job.elapsed >= job.total) {
        clearInterval(this.jobTicker);
        this.finishJob(job);
      }
      this.update();
    }, 100);
  }

  jobStatus() {
    const job = this.state.generate.job;
    if (!job) return null;
    let passed = 0;
    let current = job.timeline[job.timeline.length - 1];
    for (const segment of job.timeline) {
      if (job.elapsed < passed + segment.seconds) {
        current = segment;
        break;
      }
      passed += segment.seconds;
    }
    return {
      phase: current.phase,
      take: current.take ?? 1,
      percent: Math.min(100, Math.round((job.elapsed / job.total) * 100)),
      left: Math.max(0, job.total - job.elapsed),
      phases: [...new Set(job.timeline.map((segment) => segment.phase))],
    };
  }

  cancelJob() {
    const job = this.state.generate.job;
    if (!job || job.cancelling) return;
    job.cancelling = true;
    clearInterval(this.jobTicker);
    setTimeout(() => {
      this.state.generate.job = null;
      this.toasts.show({ text: this.spec.text("msg.generate.cancelled") });
      this.update();
    }, 700);
    this.update();
  }

  failJob(errorId) {
    clearInterval(this.jobTicker);
    const job = this.state.generate.job;
    this.state.generate.job = null;
    if (!errorId) return;
    const part = this.content.instrument(job.request.instrument).part;
    const fixes = [];
    if (errorId === "err.engineStoppedDuringJob") {
      this.state.engine = { status: "stopped", error: "err.engineUnreachable" };
      fixes.push({ label: this.fixLabel(errorId), run: () => this.restartEngine() });
    } else {
      const [retry, diagnostics] = this.fixLabels(errorId);
      fixes.push({ label: retry, run: () => this.generate() });
      if (diagnostics) fixes.push({ label: diagnostics, run: () => this.copyDiagnostics() });
    }
    this.state.generate.banner = { id: errorId, params: { part }, fixes };
    this.announcer.say(this.spec.text(errorId, { part }));
    this.update();
  }

  finishJob(job) {
    this.state.generate.job = null;
    this.state.setup.measured = true;
    const count = job.count;
    this.announcer.say(count === 1 ? this.spec.text("a11y.takesReady").split(" / ")[1] : this.spec.text("a11y.takesReady", { count }).split(" / ")[0]);
    if (!this.daw.playing && !this.state.pressPlay.shown) {
      this.state.pressPlay = { shown: true, visible: true };
    }
  }

  addTake(job, index) {
    const request = job.request;
    const instrument = this.content.instrument(request.instrument);
    const audio = this.fixtures.standIn(this.daw.project.id, request.instrument);
    const source = audio ? this.fixtures.truth(audio.song) : null;
    const take = {
      id: uid("take"), n: this.state.nextTake++, instrument: request.instrument, quality: request.quality,
      seed: request.seeds[index - 1], description: request.description, follow: request.follow,
      variation: request.variation, bpm: request.bpm, metre: request.metre,
      key: request.key ?? formatKey(source?.keyscale) ?? null, made: new Date(), start: request.start,
      duration: source ? source.duration_s : request.duration, audio, isNew: true, fitting: false, missing: false,
      notes: instrument.notes ? (this.state.settings.notesAuto ? "writing" : "off") : "none",
      jobId: job.id,
    };
    // Newest takes enter at the left (D21), in the order they were made within one generation.
    const position = this.state.takes.filter((existing) => existing.jobId === job.id).length;
    this.state.takes.splice(position, 0, take);
    const firstOfJob = index === 1;
    if (firstOfJob && this.state.settings.autoSelect) this.selectTake(take.id, { keepNew: true });
    if (take.notes === "writing") this.writeNotes(take.id);
    if (audio && audio.song !== this.daw.project.id) {
      this.logHostAction(`Take ${take.n} plays the ${instrument.name.toLowerCase()} stem of “${source.title}” (${source.bpm} BPM, ${source.keyscale}): this project has no ${instrument.name.toLowerCase()} part to stand in for a take.`);
    }
    this.update();
  }

  writeNotes(id) {
    const take = this.takeById(id);
    if (!take || take.notes === "none") return;
    take.notes = "writing";
    this.after(8, () => {
      const current = this.takeById(id);
      if (!current) return;
      if (this.state.env.notesFail) {
        current.notes = "failed";
        this.state.takesBanner = { id: "err.notesFailed", params: { n: current.n }, fixes: [{ label: this.fixLabel("err.notesFailed"), run: () => this.writeNotes(id) }] };
        this.announcer.say(this.spec.text("err.notesFailed", { n: current.n }));
      } else {
        current.notes = "ready";
        this.announcer.say(this.spec.text("a11y.notesReady", { n: current.n }));
      }
    });
    this.update();
  }

  // --- Takes (§6.9–§6.12) ----------------------------------------------------------------------------------------

  takeById(id) {
    return this.state.takes.find((take) => take.id === id) ?? null;
  }

  selectedTake() {
    return this.takeById(this.state.selectedId);
  }

  async selectTake(id, { keepNew = false } = {}) {
    const take = this.takeById(id);
    if (!take) return;
    const compare = this.state.compare;
    if (compare.on && compare.a && compare.a !== id && !compare.b) compare.b = id;
    this.state.selectedId = id;
    if (!keepNew) take.isNew = false;
    this.update();
    await this.playSelected();
  }

  async playSelected() {
    const take = this.selectedTake();
    if (!take || !take.audio || take.missing) {
      await this.daw.setTake(null, null);
      return;
    }
    const buffer = await this.fixtures.buffer(this.daw.ensureContext(), take.audio.song, take.audio.track);
    if (this.state.selectedId !== take.id) return;
    await this.daw.setTake({ id: take.id, start: take.start }, buffer);
  }

  stepTake(direction) {
    const { takes, compare, selectedId } = this.state;
    if (takes.length === 0) return;
    if (compare.on && compare.a && compare.b) {
      this.selectTake(selectedId === compare.a ? compare.b : compare.a);
      return;
    }
    const index = takes.findIndex((take) => take.id === selectedId);
    const next = index < 0 ? 0 : Math.min(takes.length - 1, Math.max(0, index + direction));
    this.selectTake(takes[next].id);
    this.takesRegion.focusCard(takes[next].id);
  }

  toggleCompare() {
    const compare = this.state.compare;
    if (compare.on) {
      this.state.compare = { on: false, a: null, b: null };
    } else {
      this.state.compare = { on: true, a: this.state.selectedId, b: null };
    }
    this.update();
  }

  playFromStart(id) {
    const take = this.takeById(id);
    if (!take) return;
    this.selectTake(id);
    this.daw.seek(take.start);
    this.logHostAction(`REAPER: SetEditCurPos2 to ${formatTime(take.start)} and OnPlayButtonEx`);
    if (!this.daw.playing) this.daw.play();
  }

  deleteTake(id) {
    const takes = this.state.takes;
    const index = takes.findIndex((take) => take.id === id);
    if (index < 0) return;
    const [take] = takes.splice(index, 1);
    if (this.state.selectedId === id) {
      this.state.selectedId = null;
      this.playSelected();
    }
    const compare = this.state.compare;
    if (compare.a === id || compare.b === id) this.state.compare = { on: compare.on, a: compare.a === id ? null : compare.a, b: compare.b === id ? null : compare.b };
    this.state.deleted = { take, index };
    // Keyboard focus stays in Sideman: on the take that took the deleted one's place, else on the tray.
    const neighbour = takes[Math.min(index, takes.length - 1)];
    requestAnimationFrame(() => {
      if (neighbour) this.takesRegion.focusCard(neighbour.id);
      else this.takesRegion.list.focus({ preventScroll: true });
    });
    this.toasts.show({
      text: this.spec.text("msg.takes.deleted", { n: take.n }),
      undo: true,
      action: { label: this.spec.actions("msg.takes.deleted")[0], tip: "tip.toast.undo", run: () => this.restoreDeleted() },
      iconName: "trash",
    });
    this.announcer.say(this.spec.text("a11y.deleted", { n: take.n }));
    this.update();
  }

  restoreDeleted() {
    const deleted = this.state.deleted;
    if (!deleted) return;
    this.state.takes.splice(Math.min(deleted.index, this.state.takes.length), 0, deleted.take);
    this.state.deleted = null;
    this.update();
  }

  moveTake(id, toIndex) {
    const takes = this.state.takes;
    const from = takes.findIndex((take) => take.id === id);
    if (from < 0) return;
    const [take] = takes.splice(from, 1);
    takes.splice(Math.max(0, Math.min(toIndex, takes.length)), 0, take);
    this.update();
  }

  toggleNotes(id) {
    const take = this.takeById(id ?? this.state.selectedId);
    if (!take || take.notes !== "ready") {
      if (take?.notes === "off") this.writeNotes(take.id);
      return;
    }
    const shown = this.state.notesShown;
    if (shown.has(take.id)) shown.delete(take.id);
    else shown.add(take.id);
    this.update();
  }

  refine(id) {
    const take = this.takeById(id);
    if (!take) return;
    if (this.state.describe.instrument !== take.instrument) this.state.describe.instrument = take.instrument;
    this.loadText(take.description);
    const generate = this.state.generate;
    generate.quality = take.quality;
    generate.performance = "keep";
    generate.keepSeed = take.seed;
    this.update();
  }

  async copyDescription(id) {
    const take = this.takeById(id);
    if (!take) return;
    try {
      await navigator.clipboard.writeText(take.description);
    } catch {
      this.logHostAction("The browser refused clipboard access; the description was not copied.");
    }
    this.toasts.show({ text: this.spec.text("msg.takes.copied") });
  }

  copyDiagnostics() {
    this.logHostAction("Copy diagnostics: technical details to the clipboard");
    this.toasts.show({ text: this.spec.text("msg.settings.diagnosticsCopied") });
  }

  fileName(take, extension) {
    const pattern = this.spec.find(/named\s+"(Sideman \{Instrument\} [^"]+\.wav)"/)[1].replace(/\.wav$/, `.${extension}`);
    const key = (take.key ?? "").replace("♯", "#").replace("♭", "b").replace(" major", "maj").replace(" minor", "min").replace(" ", "");
    return pattern
      .replace("{Instrument}", this.content.instrument(take.instrument).name)
      .replace("{bpm}", String(take.bpm))
      .replace("{key}", key)
      .replace("{n}", String(take.n))
      .replace(/\s+/g, " ");
  }

  exportTake(id, kind) {
    const take = this.takeById(id);
    if (!take) return;
    const name = this.fileName(take, { audio: "wav", midi: "mid", score: "musicxml" }[kind]);
    this.logHostAction(`System save dialog in the exports folder, file name “${name}”`);
    this.toasts.show({
      text: this.spec.text("msg.export.saved", { "file name": name }),
      action: { label: this.spec.actions("msg.export.saved")[0], run: () => this.logHostAction(`Show ${name} in the exports folder`) },
    });
  }

  placeTake() {
    const take = this.selectedTake();
    if (!take || !this.hasReaper()) return;
    this.state.placing = take.id;
    this.logHostAction(`REAPER: insert “${this.fileName(take, "wav")}” on Sideman's track at ${formatTime(take.start)} (one undo step)`);
    this.placeOnLane?.(take, "sideman");
    setTimeout(() => {
      this.state.placing = null;
      this.update();
    }, this.motionMs("panel") + 900);
    this.toasts.show({ text: this.spec.text("msg.takes.placed", { n: take.n }) });
    this.announcer.say(this.spec.text("a11y.placed", { n: take.n }));
    this.update();
  }

  placeNotes(id) {
    const take = this.takeById(id);
    if (!take || take.notes !== "ready") return;
    const name = this.spec.find(/named "(\{Instrument\} notes \(Sideman\))"/)[1].replace("{Instrument}", this.content.instrument(take.instrument).name);
    this.logHostAction(`REAPER: new track “${name}” below Sideman's track with a MIDI item at ${formatTime(take.start)} (one undo step)`);
    this.placeOnLane?.(take, "notes", name);
    this.toasts.show({ text: this.spec.text("msg.notes.placed") });
  }

  tempoChanged(take) {
    return Math.abs(take.bpm - this.daw.tempo) / this.daw.tempo > 0.005;
  }

  fitTake(id) {
    const take = this.takeById(id);
    if (!take || take.fitting || !this.tempoChanged(take)) return;
    take.fitting = true;
    const target = this.daw.tempo;
    take.fittingTo = target;
    this.after(10, () => {
      const current = this.takeById(id);
      if (!current) return;
      current.fitting = false;
      current.bpm = target;
      if (current.notes !== "none") this.writeNotes(id);
    });
    this.update();
  }

  fitAll() {
    for (const take of this.state.takes) if (this.tempoChanged(take)) this.fitTake(take.id);
  }

  removeMissing(id) {
    this.state.takes = this.state.takes.filter((take) => take.id !== id);
    if (this.state.selectedId === id) this.state.selectedId = null;
    this.update();
  }

  // --- Overlays and keyboard -------------------------------------------------------------------------------------

  openSettings(opener, focusSection) {
    openSettings(this, opener, focusSection);
  }

  openGuide(opener) {
    openGuide(this, opener);
  }

  onSlideOverClosed() {
    if (this.pendingTour) {
      this.pendingTour = false;
      this.tour.start();
    }
    this.update();
  }

  isTextField(target) {
    return target instanceof Element && target.matches("textarea, input[type=text], input[type=search], input:not([type])");
  }

  onKey(event) {
    const mod = this.state.env.os === "mac" ? event.metaKey : event.ctrlKey;
    const target = event.target;
    const inText = this.isTextField(target);
    if (event.key === " " && !inText) {
      // Space belongs to the DAW's transport (§2.1 principle 6).
      event.preventDefault();
      this.daw.toggle();
      return;
    }
    if (mod && event.key === "Enter") {
      event.preventDefault();
      this.generate(this.generateRegion.button);
      return;
    }
    if (mod && (event.key === "d" || event.key === "D")) {
      event.preventDefault();
      this.describe.openVariations();
      return;
    }
    if (mod && (event.key === "z" || event.key === "Z")) {
      if (target.closest(".editor")) {
        event.preventDefault();
        if (event.shiftKey) this.redoDescription();
        else this.undoDescription();
        return;
      }
      if (!event.shiftKey && this.toasts.undoIfOffered()) {
        event.preventDefault();
        return;
      }
    }
    if (event.key === "Escape") {
      if (target.closest(".progress-area")) {
        event.preventDefault();
        this.cancelJob();
        return;
      }
      if (this.tooltips.element.classList.contains("shown")) {
        this.tooltips.hide();
        return;
      }
      if (this.popovers.isOpen()) {
        this.popovers.close();
        return;
      }
      if (this.slideOver.isOpen()) {
        this.slideOver.close();
        return;
      }
      if (this.state.tour) {
        this.tour.skip();
        return;
      }
      if (this.state.listen.mode === "waiting" || this.state.listen.mode === "reading") this.cancelCapture();
      return;
    }
    if (inText || event.altKey || mod) return;
    const usesArrows = target.closest("[role=radiogroup], [role=slider], input[type=range], .carousel, [role=menu], .take-card, .chip");
    if ((event.key === "ArrowLeft" || event.key === "ArrowRight") && !usesArrows) {
      event.preventDefault();
      this.stepTake(event.key === "ArrowLeft" ? -1 : 1);
      return;
    }
    if ((event.key === "n" || event.key === "N") && !target.closest(".take-card")) {
      this.toggleNotes();
    }
  }
}

function monoSamples(buffer) {
  if (buffer.numberOfChannels === 1) return buffer.getChannelData(0);
  const left = buffer.getChannelData(0);
  const right = buffer.getChannelData(1);
  const mono = new Float32Array(buffer.length);
  for (let i = 0; i < buffer.length; i += 1) mono[i] = (left[i] + right[i]) * 0.5;
  return mono;
}

function phrasePattern(phrase) {
  const escaped = phrase.replace(/[.*+?^${}()|[\]\\]/g, "\\$&");
  return new RegExp(`(?<![\\w-])${escaped}(?![\\w-])`, "i");
}

export function containsPhrase(text, phrase) {
  return phrasePattern(phrase).test(text);
}

function removePhrase(text, phrase) {
  return tidy(text.replace(phrasePattern(phrase), ""));
}

function replacePhrase(text, phrase, replacement) {
  return tidy(text.replace(phrasePattern(phrase), replacement));
}

export { QUALITIES };
