// The harness around the plugin window: the simulated DAW (transport, tempo, loop, time selection, arrangement lanes)
// and the review panel (environment, simulation switches, jumps to every state, logs). It is not part of Sideman's UI,
// so its own text is plain prototype wording, not specification copy.

import { h, icon, clear, nextFrame, formatTime, append } from "./dom.js";
import { COMPUTERS } from "./app.js";
import { peaks, monoOf, drawWaveform } from "./audio.js";

const WINDOW_SIZES = [
  ["Default 960 × 640", 960, 640],
  ["Narrow 820 × 640", 820, 640],
  ["Short 960 × 560", 960, 560],
  ["Minimum 760 × 520", 760, 520],
  ["Large 1320 × 860", 1320, 860],
];

function field(label, control) {
  return h("label", { class: "h-field" }, h("span", { class: "h-label" }, label), control);
}

function select(options, value, onChange) {
  const element = h("select", {}, options.map(([key, label]) => h("option", { value: key }, label)));
  element.value = value;
  element.addEventListener("change", () => onChange(element.value));
  return element;
}

function check(label, value, onChange) {
  const box = h("input", { type: "checkbox" });
  box.checked = value;
  box.addEventListener("change", () => onChange(box.checked));
  return h("label", { class: "h-check" }, box, h("span", {}, label));
}

export class Harness {
  constructor(app) {
    this.app = app;
    this.baseComputer = app.state.env.computer;
    this.items = [];
    this.extraLanes = [];
    this.trackPeaks = new Map();
    app.harnessFrame = () => this.frame();
    app.dragOverHarness = (event, kind) => this.dragOver(event, kind);
    app.dropOnHarness = (event, take, kind) => this.drop(event, take, kind);
    app.placeOnLane = (take, lane, name) => this.place(take, lane, name);
  }

  mount(root) {
    const app = this.app;
    this.panel = h("aside", { class: "h-panel" });
    this.dawBar = h("div", { class: "h-daw" });
    this.titleBar = h("div", { class: "h-window-title" });
    this.frameElement = h("div", { class: "h-window" }, this.titleBar);
    this.resizer = h("div", { class: "h-resize", title: "Drag to resize the window" });
    this.lanes = h("div", { class: "h-lanes" });
    this.stage = h("main", { class: "h-stage" }, this.dawBar, h("div", { class: "h-window-wrap" }, this.frameElement), this.lanes);
    append(root, this.panel, this.stage);
    app.mount(this.frameElement);
    append(this.frameElement, this.resizer);
    this.setSize(960, 640);
    this.setupResize();
    this.buildPanel();
    this.buildDaw();
    app.onChange(() => this.render());
    document.addEventListener("keydown", (event) => {
      if (event.key !== " " || app.window.contains(event.target)) return;
      if (event.target.matches("input, select, textarea, button")) return;
      event.preventDefault();
      app.daw.toggle();
    });
    document.addEventListener("pointerdown", () => app.daw.ensureContext(), { once: true });
  }

  setSize(width, height) {
    const window = this.app.window;
    const limits = this.app.tokens.layout.window;
    const w = Math.min(limits.maximumWidth, Math.max(limits.minimumWidth, Math.round(width)));
    const hgt = Math.min(limits.maximumHeight, Math.max(limits.minimumHeight, Math.round(height)));
    window.style.width = `${w}px`;
    window.style.height = `${hgt}px`;
    this.size = [w, hgt];
    this.app.update();
  }

  setScale(scale) {
    this.app.scale = scale;
    this.frameElement.style.zoom = String(scale);
    this.app.update();
  }

  setupResize() {
    this.resizer.addEventListener("pointerdown", (event) => {
      event.preventDefault();
      const start = { x: event.clientX, y: event.clientY, w: this.size[0], h: this.size[1] };
      const move = (moveEvent) => this.setSize(start.w + (moveEvent.clientX - start.x) / this.app.scale, start.h + (moveEvent.clientY - start.y) / this.app.scale);
      const up = () => {
        window.removeEventListener("pointermove", move);
        window.removeEventListener("pointerup", up);
      };
      window.addEventListener("pointermove", move);
      window.addEventListener("pointerup", up);
    });
  }

  // --- Review panel ---------------------------------------------------------------------------------------------

  buildPanel() {
    const app = this.app;
    const env = app.state.env;
    const rerender = () => {
      app.update();
      this.render();
    };
    const songs = app.fixtures.songs().map((song) => [song.id, `${song.title} · ${song.family.replaceAll("_", "/")} · ${song.bpm} BPM ${song.time_signature} ${song.keyscale}`]);
    this.songSelect = select(songs, "funk_01", () => {});
    this.trackInput = h("input", { type: "text", value: "Bass" });
    const open = h("button", { type: "button", class: "h-button primary" }, "Open project");
    open.addEventListener("click", () => this.openProject(this.songSelect.value, this.trackInput.value));
    const project = this.section("Project", [
      field("Song", this.songSelect),
      field("Sideman's track name", this.trackInput),
      h("p", { class: "h-note" }, "The track name picks the starting instrument (D18). The DAW's tracks are the song's stems; the stem of the instrument Sideman plays is left out of them and stands in for the takes."),
      open,
    ]);

    const host = this.section("Host and computer", [
      field("Host", select([["reaper", "REAPER (with REAPER's functions)"], ["other", "Other host, or REAPER without its functions"]], env.host, (value) => {
        env.host = value;
        rerender();
      })),
      field("Operating system", select([["mac", "macOS"], ["windows", "Windows"], ["linux", "Linux"]], env.os, (value) => {
        env.os = value;
        app.spec.os = value;
        this.rebuildPlugin();
      })),
      field("Computer", select(Object.entries(COMPUTERS).map(([key, computer]) => [key, `${computer.label} (${computer.deviceName})`]), env.computer, (value) => {
        env.computer = value;
        this.baseComputer = value;
        app.state.generate.quality = app.state.settings.defaultQuality ?? app.computer().quality;
        app.state.generate.takes = app.computer().takes;
        for (const set of app.tierSets()) if (!app.state.setup.components[set.id]) app.state.setup.components[set.id] = "missing";
        rerender();
      })),
    ]);

    const sizes = h("div", { class: "h-buttons" }, WINDOW_SIZES.map(([label, w, hgt]) => {
      const sizeButton = h("button", { type: "button", class: "h-button" }, label);
      sizeButton.addEventListener("click", () => this.setSize(w, hgt));
      return sizeButton;
    }));
    const appearance = this.section("Appearance and layout", [
      field("Theme (Settings)", select([["dark", "Dark"], ["light", "Light"], ["system", "Match system"]], app.state.settings.theme, (value) => {
        app.state.settings.theme = value;
        rerender();
      })),
      check("System uses dark mode (for Match system)", env.systemDark, (value) => {
        env.systemDark = value;
        rerender();
      }),
      field("Reduce motion & effects (Settings)", select([["system", "Match system"], ["on", "On"], ["off", "Off"]], app.state.settings.reduceMotion, (value) => {
        app.state.settings.reduceMotion = value;
        rerender();
      })),
      check("System asks for reduced motion", env.systemReduceMotion, (value) => {
        env.systemReduceMotion = value;
        rerender();
      }),
      check("Show tips and hints (Settings)", app.state.settings.tips, (value) => {
        app.state.settings.tips = value;
        rerender();
      }),
      check("Show the controls that depend on P5.6 and P7.2", env.conditional, (value) => {
        env.conditional = value;
        rerender();
      }),
      field("Check line (review choice)", select([["row", "Own line under the strip (short windows: in the strip)"], ["strip", "Always in the guidance strip (specification)"]], env.checkLineLayout, (value) => {
        env.checkLineLayout = value;
        rerender();
      })),
      field("More options (review choice)", select([["popover", "Popover from the toggle"], ["row", "Row under the controls (specification)"]], env.moreOptionsLayout, (value) => {
        env.moreOptionsLayout = value;
        app.popovers.close();
        rerender();
      })),
      field("Window size", sizes),
      field("Host scale", select([["0.75", "75 %"], ["1", "100 %"], ["1.25", "125 %"], ["1.5", "150 %"], ["2", "200 %"]], "1", (value) => this.setScale(Number(value)))),
    ]);

    const simulation = this.section("Simulation", [
      field("Speed of engine work", select([["1", "Real time (× 1)"], ["10", "× 10"], ["30", "× 30"]], String(env.speed), (value) => {
        env.speed = Number(value);
      })),
      field("Song input (sidechain)", select([["receiving", "Receives the song"], ["silent", "Connected, silent"], ["disconnected", "Not connected by the host"]], env.sidechain, (value) => {
        env.sidechain = value;
        rerender();
      })),
      field("Next generation", select([["", "Succeeds"], ["err.generateFailed", "Fails: engine reported a problem"], ["err.outOfMemory", "Fails: out of memory"],
        ["err.engineStoppedDuringJob", "Fails: engine stops"]], env.failNext ?? "", (value) => {
        env.failNext = value || null;
      })),
      check("Another Sideman is generating", env.otherInstance, (value) => { env.otherInstance = value; }),
      check("Writing out notes fails", env.notesFail, (value) => { env.notesFail = value; }),
      check("REAPER hands over no audio (Grab)", env.grabFails, (value) => { env.grabFails = value; }),
      check("Listening to the song fails", env.analysisFails, (value) => { env.analysisFails = value; }),
      check("Polish fails", env.polishFails, (value) => { env.polishFails = value; }),
      check("Little free disk space", env.lowSpace, (value) => {
        env.lowSpace = value;
        rerender();
      }),
      check("The tempo changes inside the song", env.tempoChangesInSong, (value) => {
        env.tempoChangesInSong = value;
        rerender();
      }),
      check("Take playback parameter on (automation)", app.state.playback, (value) => {
        app.state.playback = value;
        rerender();
      }),
    ]);

    const scenarios = this.section("Jump to a state", this.scenarioButtons());
    this.announcements = h("ol", { class: "h-log" });
    this.hostActions = h("ol", { class: "h-log" });
    const logs = this.section("Logs", [
      h("div", { class: "h-label" }, "Screen-reader announcements (§9.5)"), this.announcements,
      h("div", { class: "h-label" }, "Host and system actions"), this.hostActions,
    ]);
    clear(this.panel);
    append(this.panel,
      h("header", { class: "h-panel-head" }, h("h1", {}, "Sideman prototype"),
        h("p", { class: "h-note" }, "P1.3 clickable prototype. Copy comes from design/UX_SPEC.md, values from design/tokens.json, songs and captions from fixtures/. See design/prototype/README.md.")),
      project, host, appearance, simulation, scenarios, logs);
  }

  // Every jump starts from the default simulation, so a switch one scenario turned on never leaks into the next.
  resetSimulation() {
    const env = this.app.state.env;
    Object.assign(env, {
      speed: 10, sidechain: "receiving", otherInstance: false, failNext: null, notesFail: false, grabFails: false,
      analysisFails: false, polishFails: false, lowSpace: false, tempoChangesInSong: false, metreOverride: null,
      computer: this.baseComputer ?? env.computer,
    });
    this.app.state.playback = true;
  }

  section(title, children) {
    const body = h("div", { class: "h-section-body" }, children);
    const details = h("details", { class: "h-section", open: true }, h("summary", {}, title), body);
    return details;
  }

  logAnnouncement(text) {
    if (!this.announcements) return;
    this.announcements.prepend(h("li", {}, h("time", {}, new Date().toLocaleTimeString()), text));
    while (this.announcements.children.length > 40) this.announcements.lastChild.remove();
  }

  logHostAction(text) {
    if (!this.hostActions) return;
    this.hostActions.prepend(h("li", {}, h("time", {}, new Date().toLocaleTimeString()), text));
    while (this.hostActions.children.length > 40) this.hostActions.lastChild.remove();
  }

  rebuildPlugin() {
    const app = this.app;
    const state = app.state;
    app.window.remove();
    app.mount(this.frameElement);
    append(this.frameElement, this.resizer);
    app.state = state;
    this.setSize(...this.size);
    app.update();
  }

  async openProject(songId, trackName) {
    this.items = [];
    this.extraLanes = [];
    this.trackPeaks.clear();
    await this.app.openProject(songId, trackName);
    this.buildDaw();
    this.render();
  }

  // --- Scenarios ------------------------------------------------------------------------------------------------

  scenarioButtons() {
    const app = this.app;
    const group = (title, entries) => h("div", { class: "h-group" }, h("div", { class: "h-label" }, title),
      h("div", { class: "h-buttons" }, entries.map(([label, run]) => {
        const element = h("button", { type: "button", class: "h-button" }, label);
        element.addEventListener("click", async () => {
          app.popovers.close();
          app.slideOver.close(false);
          app.tour.finish();
          this.resetSimulation();
          await run();
          this.buildPanel();
          app.update();
        });
        return element;
      })));
    const fresh = async (filesPresent = true) => {
      await this.openProject(this.songSelect.value, this.trackInput.value);
      app.state.setup.welcome = false;
      app.state.setup.download = null;
      app.state.setup.tourDone = true;
      app.boot({ filesPresent });
      if (filesPresent) app.state.engine = { status: "ready", error: null };
    };
    const withSong = async () => {
      await fresh();
      const section = app.grabSection();
      app.captured({ source: "grab", start: section.start, end: section.end, tracks: app.daw.tracks.length, samples: app.daw.mixdown(true) });
      const caption = await app.fixtures.caption(app.daw.project.id);
      app.clearTimers();
      if (caption) app.analysisDone(app.state.song, caption);
    };
    const withTakes = async (count = 3, { instrument } = {}) => {
      await withSong();
      if (instrument) app.chooseInstrument(instrument);
      app.state.generate.takes = count;
      app.state.setup.measured = true;
      const job = { id: "scenario", request: {
        instrument: app.state.describe.instrument, description: app.state.describe.text, quality: app.state.generate.quality,
        seeds: [48213, 51907, 60344].slice(0, count), start: app.state.song.start, follow: "balanced", variation: "balanced",
        key: app.state.song.key, bpm: app.daw.tempo, metre: app.projectMetre(), duration: app.state.song.length,
      } };
      for (let index = 1; index <= count; index += 1) app.addTake(job, index);
      for (const take of app.state.takes) {
        if (take.notes === "writing") take.notes = "ready";
        take.isNew = false;
      }
      app.state.takes[0].isNew = true;
    };
    const setText = (text) => {
      app.loadText(text);
    };
    return [
      group("Setup (§5.2, §6.1)", [
        ["First run: welcome card", () => fresh(false)],
        ["Welcome, not enough space", async () => { app.state.env.lowSpace = true; await fresh(false); }],
        ["Welcome, low memory", async () => { app.state.env.computer = "lowMemory"; await fresh(false); }],
        ["Download postponed", async () => { await fresh(false); app.postponeDownload(); }],
        ["Downloading", async () => { await fresh(false); app.startDownload(); }],
        ["Download paused", async () => { await fresh(false); app.startDownload(); app.state.setup.download.done = app.state.setup.download.total * 0.37; app.pauseDownload(); }],
        ["Checking files", async () => { await fresh(false); app.startDownload(); clearInterval(app.downloadTicker); app.state.setup.download.done = app.state.setup.download.total; app.state.setup.download.state = "checking"; }],
        ["Download stopped: offline", async () => { await fresh(false); app.startDownload(); app.failDownload("err.downloadOffline"); }],
        ["Download stopped: server", async () => { await fresh(false); app.startDownload(); app.failDownload("err.downloadServer"); }],
        ["Download stopped: disk full", async () => { await fresh(false); app.startDownload(); app.failDownload("err.diskFull"); }],
        ["Download stopped: damaged file", async () => { await fresh(false); app.startDownload(); app.failDownload("err.fileDamaged"); }],
        ["Ready the first time (toast, tour)", async () => { await fresh(false); app.startDownload(); app.state.setup.tourDone = false; clearInterval(app.downloadTicker); app.finishDownload(); }],
      ]),
      group("Sound engine (§5.1)", [
        ["Starting", async () => { await fresh(); app.state.engine = { status: "starting", error: null }; }],
        ["Restarting", async () => { await fresh(); app.state.engine = { status: "restarting", error: null }; }],
        ["Ready", () => fresh()],
        ["Stopped: launch failed", async () => { await fresh(); app.stopEngine("err.engineLaunchFailed"); }],
        ["Stopped: start timeout", async () => { await fresh(); app.stopEngine("err.engineStartTimeout"); }],
        ["Stopped: not responding", async () => { await fresh(); app.stopEngine("err.engineUnreachable"); }],
        ["Stopped: engine missing", async () => { await fresh(); app.stopEngine("err.engineMissing"); }],
        ["Stopped: user folders", async () => { await fresh(); app.stopEngine("err.storageUnavailable"); }],
        ["Stopped: damaged files", async () => { await fresh(); app.stopEngine("err.engineFilesDamaged"); }],
      ]),
      group("Song (§5.3, §6.2–§6.5)", [
        ["No song yet", () => fresh()],
        ["Reading tracks", async () => { await fresh(); app.grab(); }],
        ["Waiting for Play", async () => { await fresh(); app.listenWhilePlaying(); }],
        ["Listening", async () => { await fresh(); app.listenWhilePlaying(); app.daw.play(); }],
        ["Analysing", async () => { await fresh(); app.state.env.speed = 1; app.grab(); }],
        ["Song ready", () => withSong()],
        ["Listening to the song failed", async () => { await fresh(); app.state.env.analysisFails = true; app.state.env.speed = 30; app.grab(); }],
        ["Too short (4-bar loop)", async () => { await fresh(); app.daw.loop.on = true; app.daw.loop.end = app.daw.barStart(4); app.grab(); }],
        ["Silent Song input", async () => { await fresh(); app.state.env.sidechain = "silent"; app.listenWhilePlaying(); app.daw.play(); }],
        ["Nothing to grab", async () => { await fresh(); app.daw.tracks.forEach((track) => { track.ticked = false; }); app.grab(); }],
        ["Where does the drop start?", async () => { await fresh(); await app.dropFile({ name: `${app.daw.project.title} mix.wav` }, app.daw.project.id); }],
        ["Tempo outside 30–300", async () => { await withSong(); app.daw.tempo = 320; }],
        ["Time signature 5/4", async () => { await withSong(); app.state.env.metreOverride = "5/4"; }],
      ]),
      group("Describe (§5.4, §7)", [
        ["No instrument chosen", async () => { await fresh(); app.state.describe = { ...app.state.describe, instrument: null, text: "", chips: [], loaded: null }; }],
        ["Warnings: tempo and vocals", async () => { await withSong(); setText("warm bass at 120 bpm in D minor, with vocals, locked to the kick"); }],
        ["Reads like another part", async () => { await withSong(); setText("warm electric piano, gentle comping, laid-back, neo-soul"); }],
        ["Opposite words", async () => { await withSong(); setText("dark and bright fingerstyle electric bass, walking, steady, jazz"); }],
        ["Tips: one dimension", async () => { await withSong(); setText("funky bass"); }],
        ["Long description", async () => { await withSong(); setText("warm fingerstyle electric bass, round, growly, locked to the kick, walking, root notes, slap, melodic fills, octave jumps, laid-back, driving, syncopated, steady eighths, 70s soul, Motown, modern R&B"); }],
        ["Character limit", async () => { await withSong(); setText("warm fingerstyle electric bass with a round, slightly growly tone, locked to the kick, root notes on the downbeats and melodic fills into every chorus, octave jumps in the turnarounds, laid-back pocket that sits just behind the beat, steady eighths in the verses, 70s soul with a touch of Motown, studio-polished, recorded live in one room with the band, never too busy and never too sparse"); }],
        ["Polishing", async () => { await withSong(); setText("nice funky bass, laid-back"); app.state.env.speed = 1; app.polish(); }],
        ["Polished changes", async () => { await withSong(); setText("nice funky bass, laid-back"); app.state.describe.polish = { state: "showing", result: app.guidance.polish(app.state.describe.instrument, app.state.describe.text, app.daw.tempo) }; }],
        ["Engine not ready", async () => { await withSong(); app.state.engine = { status: "starting", error: null }; }],
        ["Guide", async () => { await withSong(); app.openGuide(app.describe.guideButton); }],
        ["Variations", async () => { await withSong(); app.describe.openVariations(); }],
      ]),
      group("Generate (§5.5, §6.8)", [
        ["Ready to generate", () => withSong()],
        ["Cannot: engine files", async () => { await fresh(false); app.postponeDownload(); }],
        ["Cannot: empty description", async () => { await withSong(); setText(""); }],
        ["Generating 2 takes", async () => { await withSong(); app.state.generate.takes = 2; app.state.env.speed = 10; app.generate(); }],
        ["Waiting for another Sideman", async () => { await withSong(); app.state.env.otherInstance = true; app.state.env.speed = 1; app.generate(); }],
        ["Failed: engine problem", async () => { await withSong(); app.state.env.failNext = "err.generateFailed"; app.state.env.speed = 30; app.generate(); }],
        ["Failed: out of memory", async () => { await withSong(); app.state.env.failNext = "err.outOfMemory"; app.state.env.speed = 30; app.generate(); }],
        ["Failed: engine stopped", async () => { await withSong(); app.state.env.failNext = "err.engineStoppedDuringJob"; app.state.env.speed = 30; app.generate(); }],
        ["No song: Length", async () => { await fresh(); }],
        ["No song: loop", async () => { await fresh(); app.daw.loop = { on: true, start: 0, end: app.daw.length }; }],
        ["No song: Sketch performer", async () => { await fresh(); app.state.setup.sketch = false; app.generate(app.generateRegion.button); }],
        ["More options open", async () => {
          await withSong();
          if (app.state.env.moreOptionsLayout === "row") app.state.generate.moreOpen = true;
          else { app.render(); await nextFrame(); app.generateRegion.openOptionsPopover(); }
        }],
      ]),
      group("Takes and notes (§5.6, §5.7, §6.9–§6.12)", [
        ["Three takes", () => withTakes(3)],
        ["Compare A and B", async () => { await withTakes(3); app.selectTake(app.state.takes[0].id); app.toggleCompare(); app.selectTake(app.state.takes[1].id); }],
        ["Tempo changed", async () => { await withTakes(3); app.daw.tempo += 8; }],
        ["Fitting to the new tempo", async () => { await withTakes(2); app.daw.tempo += 8; app.state.env.speed = 1; app.fitTake(app.state.takes[0].id); }],
        ["Audio missing", async () => { await withTakes(2); app.state.takes[1].missing = true; }],
        ["Notes being written", async () => { await withTakes(2); app.state.env.speed = 1; app.writeNotes(app.state.takes[0].id); }],
        ["Notes failed", async () => { await withTakes(2); app.state.takes[0].notes = "failed"; }],
        ["Automatic notes off", async () => { await withTakes(2); app.state.settings.notesAuto = false; app.state.takes.forEach((take) => { take.notes = "off"; }); }],
        ["Notes preview", async () => { await withTakes(2); app.state.notesShown.add(app.state.takes[0].id); }],
        ["Drums (no notes)", () => withTakes(2, { instrument: "drums" })],
        ["Takes muted", async () => { await withTakes(2); app.state.playback = false; }],
        ["Card menu", async () => { await withTakes(2); app.render(); await nextFrame(); const card = app.takesRegion.list.firstElementChild; app.takesRegion.openMenu(card.dataset.key, card.querySelector(".more")); }],
        ["Take details", async () => { await withTakes(2); app.render(); await nextFrame(); const card = app.takesRegion.list.firstElementChild; app.takesRegion.openDetails(card.dataset.key, card.querySelector(".take-number")); }],
      ]),
      group("Overlays", [
        ["Settings", async () => { await withSong(); app.openSettings(app.header.settings); }],
        ["Engine popover", async () => { await withSong(); app.header.openPopover(); }],
        ["Tour", async () => { await withSong(); app.tour.start(); }],
      ]),
    ];
  }

  // --- The DAW ----------------------------------------------------------------------------------------------------

  buildDaw() {
    const app = this.app;
    const daw = app.daw;
    if (!daw.project) return;
    clear(this.dawBar);
    this.playButton = h("button", { type: "button", class: "h-transport", title: "Play or stop (Space)" });
    this.playButton.addEventListener("click", () => daw.toggle());
    const home = h("button", { type: "button", class: "h-transport", title: "Go to the start" }, icon("restart"));
    home.addEventListener("click", () => daw.seek(0));
    this.positionText = h("span", { class: "h-position" });
    const tempo = h("input", { type: "number", min: "20", max: "400", value: String(daw.tempo), class: "h-number" });
    tempo.addEventListener("change", () => {
      daw.tempo = Math.max(20, Math.min(400, Number(tempo.value) || daw.project.bpm));
      app.update();
    });
    this.tempoInput = tempo;
    const metre = select([["", `${daw.project.time_signature} (song)`], ["2/2", "2/2"], ["5/4", "5/4"], ["7/8", "7/8"], ["12/8", "12/8"]], app.state.env.metreOverride ?? "", (value) => {
      app.state.env.metreOverride = value || null;
      app.update();
    });
    const range = (name, target) => {
      const on = check(name, target.on, (value) => {
        target.on = value;
        app.update();
        this.render();
      });
      const first = h("input", { type: "number", min: "1", max: String(daw.project.bars), value: String(daw.barAt(target.start)), class: "h-number small" });
      const last = h("input", { type: "number", min: "2", max: String(daw.project.bars + 1), value: String(daw.barAt(target.end - 0.001) + 1), class: "h-number small" });
      const apply = () => {
        const a = Math.max(1, Number(first.value) || 1);
        const b = Math.max(a + 1, Number(last.value) || a + 1);
        target.start = daw.barStart(a);
        target.end = Math.min(daw.length, daw.barStart(b));
        app.update();
        this.render();
      };
      first.addEventListener("change", apply);
      last.addEventListener("change", apply);
      return h("span", { class: "h-range" }, on, h("span", { class: "h-label" }, "bars"), first, "–", last);
    };
    this.selectionControl = range("Time selection", daw.selection);
    const bounce = h("span", { class: "h-bounce", draggable: "true", title: "Drag onto Sideman's Listen area" }, icon("dropFile"), `${daw.project.title} mix.wav`);
    bounce.addEventListener("dragstart", (event) => {
      event.dataTransfer.setData("application/x-sideman-bounce", daw.project.id);
      event.dataTransfer.setData("application/x-sideman-valid", "1");
      event.dataTransfer.effectAllowed = "copy";
    });
    const invalid = h("span", { class: "h-bounce invalid", draggable: "true", title: "A file Sideman cannot use" }, icon("licences"), "lyrics.txt");
    invalid.addEventListener("dragstart", (event) => {
      event.dataTransfer.setData("application/x-sideman-bounce", "lyrics.txt");
      event.dataTransfer.effectAllowed = "copy";
    });
    append(this.dawBar,
      h("span", { class: "h-daw-name" }, app.state.env.host === "reaper" ? "REAPER" : "DAW"),
      home, this.playButton, this.positionText,
      field("Tempo", tempo), field("Time signature", metre),
      range("Loop", daw.loop), this.selectionControl,
      h("span", { class: "spacer" }),
      h("span", { class: "h-label" }, "Bounces to drop:"), bounce, invalid);
    this.buildLanes();
    this.render();
  }

  buildLanes() {
    const app = this.app;
    const daw = app.daw;
    clear(this.lanes);
    this.ruler = h("div", { class: "h-ruler" });
    this.ruler.addEventListener("click", (event) => {
      const rect = this.ruler.getBoundingClientRect();
      daw.seek(((event.clientX - rect.left) / rect.width) * daw.length);
    });
    for (let bar = 1; bar <= daw.project.bars; bar += 1) {
      append(this.ruler, h("span", { class: "h-bar", style: { left: `${(daw.barStart(bar) / daw.length) * 100}%` } }, String(bar)));
    }
    this.loopBand = h("div", { class: "h-band loop" });
    this.selectionBand = h("div", { class: "h-band selection" });
    this.playhead = h("div", { class: "h-playhead" });
    this.laneRows = h("div", { class: "h-lane-rows" });
    append(this.lanes, h("div", { class: "h-lane-head" }, h("span", { class: "h-label" }, "Tracks")), h("div", { class: "h-lane-area" }, this.ruler, this.laneRows, this.loopBand, this.selectionBand, this.playhead));
    this.renderLanes();
  }

  laneList() {
    const app = this.app;
    const daw = app.daw;
    const lanes = daw.tracks.map((track) => ({ id: track.track, name: track.name, audio: track }));
    lanes.push({ id: "sideman", name: `${app.state.trackName || "Sideman"} (Sideman)`, sideman: true });
    lanes.push(...this.extraLanes);
    return lanes;
  }

  renderLanes() {
    const app = this.app;
    const daw = app.daw;
    clear(this.laneRows);
    const head = this.lanes.querySelector(".h-lane-head");
    head.querySelectorAll(".h-lane-name").forEach((element) => element.remove());
    for (const lane of this.laneList()) {
      append(head, h("div", { class: `h-lane-name${lane.sideman ? " sideman" : ""}` }, lane.name));
      const row = h("div", { class: `h-lane${lane.sideman ? " sideman" : ""}`, "data-lane": lane.id });
      if (lane.audio) {
        const canvas = h("canvas", { class: "h-item-wave" });
        append(row, h("div", { class: "h-item audio", style: { left: "0%", width: `${(lane.audio.buffer.duration / daw.length) * 100}%` } }, canvas));
        requestAnimationFrame(() => {
          if (!this.trackPeaks.has(lane.id)) this.trackPeaks.set(lane.id, peaks(monoOf(lane.audio.buffer), lane.audio.buffer.sampleRate, 0, lane.audio.buffer.duration, 800));
          drawWaveform(canvas, this.trackPeaks.get(lane.id), { colour: "#8a93a6" });
        });
      }
      for (const item of this.items.filter((entry) => entry.lane === lane.id)) append(row, this.itemElement(item));
      append(this.laneRows, row);
    }
  }

  itemElement(item) {
    const daw = this.app.daw;
    const element = h("div", { class: `h-item ${item.kind}`, style: { left: `${(item.start / daw.length) * 100}%`, width: `${(item.duration / daw.length) * 100}%` }, title: item.name },
      h("span", { class: "h-item-name" }, item.name));
    if (item.kind === "midi") {
      const truth = this.app.fixtures.truth(item.audio.song);
      const part = truth.instruments.find((instrument) => instrument.track === item.audio.track);
      if (part) {
        const pitches = part.notes.map((note) => note.pitch);
        const low = Math.min(...pitches);
        const span = Math.max(1, Math.max(...pitches) - low + 1);
        for (const note of part.notes) {
          append(element, h("span", { class: "h-note-bar", style: {
            left: `${(note.onset / item.duration) * 100}%`, width: `${Math.max(0.4, ((note.offset - note.onset) / item.duration) * 100)}%`,
            bottom: `${((note.pitch - low) / span) * 100}%`, height: `${Math.max(6, 100 / span)}%`,
          } }));
        }
      }
    }
    return element;
  }

  place(take, lane, name) {
    const app = this.app;
    if (lane === "notes") {
      const id = `notes-${take.id}`;
      if (!this.extraLanes.some((entry) => entry.id === id)) this.extraLanes.push({ id, name });
      this.items.push({ lane: id, kind: "midi", start: take.start, duration: take.duration, audio: take.audio, name: app.fileName(take, "mid") });
    } else {
      this.items.push({ lane: "sideman", kind: "take", start: take.start, duration: take.duration, audio: take.audio, name: app.fileName(take, "wav") });
    }
    this.renderLanes();
  }

  laneAt(event) {
    const element = document.elementFromPoint(event.clientX, event.clientY);
    return element?.closest(".h-lane") ?? null;
  }

  dragOver(event, kind) {
    this.laneRows?.querySelectorAll(".h-lane.drop-target").forEach((lane) => lane.classList.remove("drop-target"));
    if (!event) return;
    const lane = this.laneAt(event);
    if (lane) lane.classList.add("drop-target");
    this.dragKind = kind;
  }

  // A take or its notes dropped on a DAW track: the item lands where it was dropped (§6.10, §6.12).
  drop(event, take, kind) {
    const app = this.app;
    const lane = this.laneAt(event);
    if (!lane || !take) return false;
    const rect = this.laneRows.getBoundingClientRect();
    const start = Math.max(0, ((event.clientX - rect.left) / rect.width) * app.daw.length);
    const extension = kind === "notes" ? "mid" : "wav";
    this.items.push({ lane: lane.dataset.lane, kind: kind === "notes" ? "midi" : "take", start, duration: take.duration, audio: take.audio, name: app.fileName(take, extension) });
    app.logHostAction(`System file drag: “${app.fileName(take, extension)}” from the exports folder, dropped at ${formatTime(start)}`);
    this.renderLanes();
    return true;
  }

  render() {
    const app = this.app;
    const daw = app.daw;
    if (!daw.project || !this.playButton) return;
    clear(this.playButton);
    append(this.playButton, icon(daw.playing ? "stop" : "play"));
    this.playButton.classList.toggle("playing", daw.playing);
    this.titleBar.textContent = `Sideman (bass1st) — ${app.state.trackName || "Track"}`;
    if (document.activeElement !== this.tempoInput) this.tempoInput.value = String(daw.tempo);
    this.selectionControl.hidden = !app.hasReaper();
    const band = (element, range, visible) => {
      element.hidden = !visible;
      element.style.left = `${(range.start / daw.length) * 100}%`;
      element.style.width = `${((range.end - range.start) / daw.length) * 100}%`;
    };
    band(this.loopBand, daw.loop, daw.loop.on);
    band(this.selectionBand, daw.selection, daw.selection.on && app.hasReaper());
  }

  frame() {
    const daw = this.app.daw;
    if (!daw.project || !this.playhead) return;
    const position = daw.now();
    this.playhead.style.left = `${(position / daw.length) * 100}%`;
    const text = `${daw.barBeat(position)} · ${formatTime(position)}`;
    if (this.positionText.textContent !== text) this.positionText.textContent = text;
  }
}
