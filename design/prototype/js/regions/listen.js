// Listen region (§3.2, §5.2, §5.3, §6.1.2, §6.2–§6.5): the ways in, the download strip, listening, the song card.

import { h, icon, clear, formatTime, formatSize, append } from "../dom.js";
import { drawWaveform, peaks } from "../audio.js";
import { button, iconButton, textButton, banner } from "../components.js";

const ACCEPTED = ["wav", "wave", "aif", "aiff", "flac", "mp3", "ogg"];

export class Listen {
  constructor(app) {
    this.app = app;
    const spec = app.spec;
    this.strip = h("div", { class: "download-strip" });
    this.content = h("div", { class: "listen-content" });
    this.bannerSlot = h("div", { class: "banner-slot" });
    this.dropOverlay = h("div", { class: "drop-overlay", "aria-hidden": "true" });
    this.body = h("div", { class: "region-body" }, this.strip, this.content, this.bannerSlot, this.dropOverlay);
    this.element = h("section", { class: "region listen", "aria-label": spec.text("ui.step.listen") },
      h("div", { class: "gutter" }, h("h2", { class: "step-heading" }, spec.text("ui.step.listen"))), this.body);
    this.viewKey = "";
    this.bannerKey = "";
    this.stripKey = "";
    this.setupDrop();
  }

  // --- Drop a bounce (§6.4) ----------------------------------------------------------------------------------------

  setupDrop() {
    const app = this.app;
    const spec = app.spec;
    const typeOf = (event) => {
      const custom = event.dataTransfer.types.includes("application/x-sideman-bounce");
      if (custom) return { valid: event.dataTransfer.types.includes("application/x-sideman-valid"), type: "TXT" };
      const item = [...event.dataTransfer.items].find((entry) => entry.kind === "file");
      if (!item) return null;
      const mime = item.type || "";
      const subtype = (mime.split("/")[1] || "file").replace("x-", "").replace("vnd.wave", "wav").replace("mpeg", "mp3");
      const valid = mime.startsWith("audio/") || ACCEPTED.includes(subtype);
      return { valid, type: subtype.toUpperCase() };
    };
    const enterOrOver = (event) => {
      if (app.state.setup.welcome) return;
      const info = typeOf(event);
      if (!info) return;
      event.preventDefault();
      event.dataTransfer.dropEffect = info.valid ? "copy" : "none";
      this.element.classList.toggle("drop-valid", info.valid);
      this.element.classList.toggle("drop-invalid", !info.valid);
      this.dropOverlay.textContent = info.valid ? spec.text("ui.drop.valid") : spec.text("ui.drop.invalidFormat", { type: info.type });
    };
    this.element.addEventListener("dragenter", enterOrOver);
    this.element.addEventListener("dragover", enterOrOver);
    this.element.addEventListener("dragleave", (event) => {
      if (this.element.contains(event.relatedTarget)) return;
      this.element.classList.remove("drop-valid", "drop-invalid");
    });
    this.element.addEventListener("drop", (event) => {
      event.preventDefault();
      const valid = this.element.classList.contains("drop-valid");
      this.element.classList.remove("drop-valid", "drop-invalid");
      if (!valid) return;
      const bounce = event.dataTransfer.getData("application/x-sideman-bounce");
      if (bounce) {
        app.dropFile({ name: `${app.fixtures.truth(bounce).title} mix.wav` }, bounce);
        return;
      }
      const file = event.dataTransfer.files[0];
      if (file) app.dropFile(file, null);
    });
  }

  // --- Rendering ---------------------------------------------------------------------------------------------------

  mode() {
    const { listen, song } = this.app.state;
    if (listen.mode !== "idle") return listen.mode;
    if (song && !listen.replacing) return "song";
    return "ways";
  }

  render() {
    const app = this.app;
    const { listen, song, setup } = app.state;
    this.renderStrip();
    const mode = this.mode();
    const key = JSON.stringify([mode, app.hasReaper(), listen.replacing, listen.silentHint, song?.id, song?.analysis, song?.keyKnown,
      song?.key, song?.keyPinned, song?.keyAuto, app.daw.tempo, app.projectMetre(), app.state.env.tempoChangesInSong,
      app.daw.selection.on, app.daw.loop.on, app.daw.length, Boolean(setup.download), app.state.env.conditional]);
    if (key !== this.viewKey) {
      this.viewKey = key;
      const focused = this.element.contains(document.activeElement) ? document.activeElement.dataset.focus : null;
      clear(this.content);
      append(this.content, this.build(mode));
      if (focused) this.content.querySelector(`[data-focus="${focused}"]`)?.focus({ preventScroll: true });
    }
    const bannerState = listen.banner;
    const bannerKey = bannerState ? `${bannerState.id}:${JSON.stringify(bannerState.params)}` : "";
    if (bannerKey !== this.bannerKey) {
      this.bannerKey = bannerKey;
      clear(this.bannerSlot);
      if (bannerState) {
        append(this.bannerSlot, banner(app, { ...bannerState, onDismiss: () => {
          listen.banner = null;
          app.update();
        } }));
      }
    }
    if (listen.drop && !app.popovers.isOpen()) this.openDropPosition();
    this.frame();
  }

  renderStrip() {
    const app = this.app;
    const spec = app.spec;
    const download = app.state.setup.download;
    const state = download?.state ?? "none";
    const percent = download ? Math.floor((download.done / download.total) * 100) : 0;
    const left = download ? (download.total - download.done) / 24.6e6 : 0;
    const key = `${state}:${percent}:${Math.round(left / 10)}`;
    this.element.classList.toggle("with-strip", state !== "none" && state !== "error");
    if (key === this.stripKey) return;
    this.stripKey = key;
    clear(this.strip);
    if (state === "none" || state === "error") return;
    const bar = h("span", { class: "strip-bar" }, h("span", { class: "strip-bar-fill", style: { width: `${percent}%` } }));
    if (state === "postponed") {
      const start = button(app, { label: spec.text("ui.download.start"), kind: "primary small", onClick: () => app.startDownload(), tip: "tip.welcome.download" });
      append(this.strip, icon("download"), h("span", { class: "strip-text" }, spec.text("ui.download.postponed", { size: formatSize(download.total) })), start);
      return;
    }
    if (state === "checking") {
      append(this.strip, icon("download"), h("span", { class: "strip-text" }, spec.text("ui.download.checking")),
        h("span", { class: "strip-bar indeterminate" }, h("span", { class: "strip-bar-fill" })));
      return;
    }
    if (state === "paused") {
      const resume = button(app, { label: spec.text("ui.download.resume"), kind: "secondary small", onClick: () => app.resumeDownload(), tip: "tip.download.resume" });
      append(this.strip, icon("pause"), h("span", { class: "strip-text" }, spec.text("ui.download.paused", { percent: `${percent} %` })), bar, resume);
      return;
    }
    const pause = button(app, { label: spec.text("ui.download.pause"), kind: "secondary small", onClick: () => app.pauseDownload(), tip: "tip.download.pause" });
    const speed = `${(24.6).toFixed(1)} MB/s`;
    append(this.strip, icon("download"),
      h("span", { class: "strip-text numeric" }, spec.text("ui.download.progress", { percent: `${percent} %`, speed, eta: this.eta(left) })),
      bar, pause);
  }

  eta(seconds) {
    const [underMinute, minutes, hours] = this.app.spec.find(/under a minute: "([^"]+)"; 1 to 59 minutes: "([^"]+)"; an hour or more: "([^"]+)"/).slice(1);
    if (seconds < 60) return underMinute;
    if (seconds < 3600) return minutes.replace("{n}", String(Math.round(seconds / 60)));
    return hours.replace("{h}", String(Math.floor(seconds / 3600))).replace("{m}", String(Math.round((seconds % 3600) / 60)));
  }

  build(mode) {
    switch (mode) {
      case "song": return this.buildSong();
      case "listening": return this.buildListening();
      case "readingFile": return this.buildReadingFile();
      default: return this.buildWays(mode);
    }
  }

  grabCaption() {
    const app = this.app;
    const spec = app.spec;
    const section = app.grabSection();
    const range = { start: formatTime(section.start), end: formatTime(section.end) };
    if (section.kind === "selection") return spec.text("ui.grab.usesSelection", range);
    if (section.kind === "loop") return spec.text("ui.grab.usesLoop", range);
    if (section.kind === "first") return spec.text("ui.grab.usesFirstMinutes");
    return spec.text("ui.grab.usesProject", { length: formatTime(app.daw.length) });
  }

  buildWays(mode) {
    const app = this.app;
    const spec = app.spec;
    const { listen } = app.state;
    const reaper = app.hasReaper();
    const playHint = listen.hintPlays < 3 && !listen.replacing ? " hint-once" : "";
    const row = h("div", { class: `ways${playHint}` });
    if (reaper) {
      if (mode === "reading") {
        const cancel = button(app, { label: spec.text("ui.common.cancel"), kind: "secondary", tip: "tip.listen.cancel", onClick: () => app.cancelCapture() });
        cancel.dataset.focus = "cancel";
        this.readingBar = h("span", { class: "reading-bar-fill" });
        append(row, h("div", { class: "way reading" },
          h("div", { class: "reading-label" }, spec.text("ui.listen.readingTracks")),
          h("span", { class: "reading-bar" }, this.readingBar)), cancel);
      } else {
        const grab = button(app, { label: spec.text("ui.listen.grab"), kind: "primary", iconName: "grab", tip: "tip.listen.grab", onClick: () => app.grab() });
        grab.dataset.focus = "grab";
        const picker = iconButton(app, { iconName: "chevronDown", tip: "tip.listen.trackPicker", className: "split-end primary-tone", onClick: () => this.openTrackPicker() });
        this.pickerButton = picker;
        append(row, h("div", { class: "way" }, h("div", { class: "split-button" }, grab, picker),
          h("div", { class: "way-caption" }, this.grabCaption())));
      }
    }
    if (mode === "waiting") {
      const cancel = button(app, { label: spec.text("ui.common.cancel"), kind: "secondary small", tip: "tip.listen.cancel", onClick: () => app.cancelCapture() });
      cancel.dataset.focus = "cancel";
      append(row, h("div", { class: "way" },
        h("div", { class: "waiting" }, h("span", { class: "pulse-dot" }), h("span", {}, spec.text("ui.listen.waiting")), cancel),
        this.hintLine(listen.silentHint ? "silent" : "waiting")));
    } else {
      const listenButton = button(app, {
        label: spec.text("ui.listen.listen"), kind: reaper ? "secondary" : "primary", iconName: "listen", tip: "tip.listen.listen",
        onClick: () => app.listenWhilePlaying(),
      });
      listenButton.dataset.focus = "listen";
      if (mode === "reading") listenButton.setAttribute("aria-disabled", "true");
      append(row, h("div", { class: "way" }, listenButton, listen.silentHint ? this.hintLine("silent") : null));
    }
    const drop = h("div", { class: "drop-hint", tabindex: "0" }, icon("dropFile"), h("span", {}, spec.text("ui.listen.drop")));
    app.tooltips.bind(drop, "tip.listen.drop");
    append(row, drop);
    if (listen.replacing && app.state.song) {
      const cancel = textButton(app, { label: spec.text("ui.song.cancelReplace"), onClick: () => app.cancelReplace() });
      append(row, h("div", { class: "way-end" }, cancel));
    }
    return row;
  }

  hintLine(kind) {
    const app = this.app;
    const spec = app.spec;
    if (kind === "waiting") return h("div", { class: "way-caption" }, spec.text("ui.listen.waitingHint"));
    const link = textButton(app, {
      label: spec.actions("ui.listen.silentHint")[0], tip: "tip.listen.setupGuide",
      onClick: () => app.logHostAction("Open the DAW setup guide (docs/DAW_SETUP.md)"),
    });
    return h("div", { class: "way-caption warning-text" }, icon("warning"), h("span", {}, spec.text("ui.listen.silentHint")), link);
  }

  buildListening() {
    const app = this.app;
    const spec = app.spec;
    this.liveCanvas = h("canvas", { class: "waveform live" });
    this.elapsed = h("span", { class: "elapsed numeric" }, "0:00");
    this.liveSamples = app.daw.mixdown(false);
    const stop = button(app, { label: spec.text("ui.listen.stop"), kind: "secondary", iconName: "stop", tip: "tip.listen.stop", onClick: () => app.daw.stop() });
    stop.dataset.focus = "stop";
    const loop = app.daw.loop.on ? h("span", { class: "loop-marker" }, formatTime(app.daw.loop.start), "–", formatTime(app.daw.loop.end)) : null;
    return h("div", { class: "listening" },
      h("div", { class: "listening-wave" }, this.liveCanvas, loop),
      h("div", { class: "listening-side" }, this.elapsed, stop),
      app.state.listen.silentHint ? h("div", { class: "listening-hint" }, this.hintLine("silent")) : null);
  }

  buildReadingFile() {
    return h("div", { class: "ways" }, h("div", { class: "way reading" },
      h("div", { class: "reading-label" }, this.app.spec.text("ui.listen.readingFile")),
      h("span", { class: "reading-bar indeterminate" }, h("span", { class: "reading-bar-fill" }))));
  }

  buildSong() {
    const app = this.app;
    const spec = app.spec;
    const song = app.state.song;
    const canvas = h("canvas", { class: "waveform song" });
    this.songCanvas = canvas;
    this.songKey = "";
    const position = h("div", { class: "song-position" },
      h("span", { class: "song-position-range", style: {
        left: `${(song.start / Math.max(app.daw.length, song.end)) * 100}%`,
        width: `${((song.end - song.start) / Math.max(app.daw.length, song.end)) * 100}%`,
      } }));
    const range = h("span", { class: "song-range numeric" }, spec.text("ui.song.range", { start: formatTime(song.start), end: formatTime(song.end) }));
    const wave = h("div", { class: "song-wave", tabindex: "0" }, canvas, range, position);
    const sources = spec.find(/how it was captured \("([^"]+)", "([^"]+)", "([^"]+)"\)/).slice(1);
    const sourceText = { grab: sources[0].replace(/\d+/, String(song.tracks)), listen: sources[1], drop: sources[2].replace("{name}", song.fileName ?? "") }[song.source];
    app.tooltips.bind(wave, "tip.song.waveform", { length: formatTime(song.length), source: sourceText.charAt(0).toLowerCase() + sourceText.slice(1) });

    const chips = h("div", { class: "song-chips" });
    const bpm = app.daw.tempo;
    const tempo = this.songChip(null, `♩ ${bpm}`);
    const tempoWarning = app.state.env.tempoChangesInSong
      ? spec.html("tip.song.tempoChanges", { bpm })
      : bpm < 30 || bpm > 300 ? spec.html("tip.song.tempoMapped", { bpm, generated: app.generatedTempo(bpm) }) : null;
    tempo.classList.toggle("warning", Boolean(tempoWarning));
    app.tooltips.bind(tempo, "tip.song.tempo", {}, { extra: tempoWarning, warning: () => Boolean(tempoWarning) });
    const metre = app.projectMetre();
    const metreChip = this.songChip(null, metre);
    const metreWarning = app.metreReliable(metre) ? null : spec.html("tip.song.metreMapped", { metre, played: app.playedMetre(metre) });
    metreChip.classList.toggle("warning", Boolean(metreWarning));
    app.tooltips.bind(metreChip, "tip.song.metre", {}, { extra: metreWarning, warning: () => Boolean(metreWarning) });
    append(chips, tempo, metreChip);

    // The key fills from the key phase within a second; the style waits for listening (UX_SPEC §5.3, §6.5).
    if (song.keyKnown) {
      const keyText = song.keyAuto ? spec.text("ui.song.keyAuto") : song.key ?? spec.text("ui.song.keyUnknown");
      const key = this.songChip(song.keyPinned ? "pinned" : null, keyText, true);
      key.dataset.focus = "key";
      app.tooltips.bind(key, "tip.song.key");
      key.addEventListener("click", () => this.openKeyChooser(key));
      append(chips, key);
    } else {
      append(chips, h("span", { class: "song-chip skeleton" }));
    }
    if (song.analysis === "running") {
      append(chips, h("span", { class: "song-chip skeleton wide" }));
    } else {
      const words = song.styleWords.slice(0, 2);
      const style = this.songChip(null, song.analysis === "failed" || words.length === 0 ? "–" : `${words.join(", ")}…`, song.analysis === "done");
      style.dataset.focus = "style";
      app.tooltips.bind(style, "tip.song.style");
      if (song.analysis === "done") style.addEventListener("click", () => this.openHeard(style));
      append(chips, style);
    }
    const replace = textButton(app, { label: spec.text("ui.song.replace"), tip: "tip.song.replace", onClick: () => app.replaceSong() });
    replace.dataset.focus = "replace";
    const status = song.analysis === "running" ? h("div", { class: "song-status" }, spec.text("phase.listening")) : null;
    return h("div", { class: "song-card" },
      h("div", { class: "song-main" }, wave, h("div", { class: "song-meta" }, chips, status)),
      h("div", { class: "song-end" }, replace));
  }

  songChip(iconName, text, interactive = false) {
    const element = h(interactive ? "button" : "span", {
      type: interactive ? "button" : null,
      class: `song-chip${interactive ? " interactive" : ""}`,
      tabindex: interactive ? null : "0",
    },
    iconName ? icon(iconName === "tempo" ? "tempo" : iconName) : null,
    h("span", { class: "numeric" }, text),
    h("span", { class: "chip-warning" }, icon("warning")));
    return element;
  }

  frame() {
    const app = this.app;
    const theme = getComputedStyle(app.window);
    if (this.readingBar && app.state.listen.mode === "reading") this.readingBar.style.width = `${app.state.listen.progress * 100}%`;
    if (this.songCanvas?.isConnected && app.state.song) {
      const key = `${app.state.song.id}:${this.songCanvas.clientWidth}:${app.window.dataset.theme}:${app.window.dataset.height}`;
      if (key !== this.songKey) {
        this.songKey = key;
        drawWaveform(this.songCanvas, app.state.song.waveform, { colour: theme.getPropertyValue("--colour-accent-text").trim() });
      }
    }
    if (this.liveCanvas?.isConnected && app.state.listen.mode === "listening") {
      const now = app.daw.now();
      const start = app.state.listen.startedAt;
      const elapsed = Math.max(0, now - start);
      this.elapsed.textContent = formatTime(elapsed);
      const span = Math.max(20, elapsed);
      const width = this.liveCanvas.clientWidth;
      const buckets = Math.max(1, Math.floor((width * elapsed) / span));
      const silent = app.state.env.sidechain !== "receiving";
      const data = silent ? null : peaks(this.liveSamples, app.daw.sampleRate, start, now, buckets);
      const padded = new Float32Array(Math.max(2, Math.floor(width)) * 2);
      if (data) padded.set(data.subarray(0, Math.min(data.length, padded.length)));
      drawWaveform(this.liveCanvas, silent ? null : padded, { colour: theme.getPropertyValue("--colour-accent-text").trim(), flat: silent });
    }
  }

  // --- Popovers ------------------------------------------------------------------------------------------------------

  openTrackPicker() {
    const app = this.app;
    const spec = app.spec;
    const anchor = this.pickerButton?.isConnected ? this.pickerButton : this.content;
    app.popovers.open({
      anchor,
      label: spec.text("ui.grab.pickerTitle"),
      width: 280,
      build: (body) => {
        const list = h("div", { class: "track-list" });
        const draw = () => {
          clear(list);
          for (const track of app.daw.tracks) {
            const box = h("input", { type: "checkbox" });
            box.checked = track.ticked;
            box.addEventListener("change", () => {
              track.ticked = box.checked;
              app.update();
            });
            append(list, h("label", { class: "track-row" }, box, h("span", {}, track.name),
              track.muted ? h("span", { class: "secondary" }, ` ${spec.text("ui.grab.muted")}`) : null));
          }
        };
        draw();
        const all = textButton(app, { label: spec.text("ui.grab.all"), onClick: () => {
          app.daw.tracks.forEach((track) => { track.ticked = true; });
          draw();
          app.update();
        } });
        const none = textButton(app, { label: spec.text("ui.grab.none"), onClick: () => {
          app.daw.tracks.forEach((track) => { track.ticked = false; });
          draw();
          app.update();
        } });
        append(body, h("div", { class: "popover-title" }, spec.text("ui.grab.pickerTitle")), list,
          h("div", { class: "popover-actions" }, all, none),
          app.state.env.conditional ? h("div", { class: "popover-text secondary" }, spec.text("ui.grab.noEffects")) : null);
      },
    });
  }

  openKeyChooser(anchor) {
    const app = this.app;
    const spec = app.spec;
    const notes = spec.find(/keynotes \(([^)]+)\)/)[1].split(", ");
    app.popovers.open({
      anchor,
      label: spec.tooltip("tip.song.key").title,
      width: 420,
      build: (body, close) => {
        const song = app.state.song;
        const grid = h("div", { class: "key-grid", role: "grid" });
        for (const [modeId, mode] of [["ui.song.keyMajor", "major"], ["ui.song.keyMinor", "minor"]]) {
          append(grid, h("span", { class: "key-row-label" }, spec.text(modeId)));
          for (const note of notes) {
            const key = `${note} ${mode}`;
            const cell = h("button", { type: "button", class: `key-cell${song.key === key && !song.keyAuto ? " selected" : ""}` }, note);
            app.tooltips.bind(cell, "tip.song.keyChoice", { key });
            cell.addEventListener("click", () => {
              close();
              app.setKey(key);
            });
            append(grid, cell);
          }
        }
        const auto = h("button", { type: "button", class: `button secondary small${song.keyAuto ? " selected" : ""}` }, spec.text("ui.song.keyAuto"));
        app.tooltips.bind(auto, "tip.song.keyAuto");
        auto.addEventListener("click", () => {
          close();
          app.setKey(null, { auto: true });
        });
        append(body, grid, h("div", { class: "popover-actions" }, auto),
          app.state.settings.tips ? h("div", { class: "popover-text tip-text" }, icon("tip"), spec.text("ui.song.keyModalTip")) : null);
      },
    });
  }

  openHeard(anchor) {
    const app = this.app;
    const spec = app.spec;
    app.popovers.open({
      anchor,
      label: spec.text("ui.song.heardTitle"),
      width: 340,
      build: (body) => {
        append(body, h("div", { class: "popover-title" }, spec.text("ui.song.heardTitle")),
          h("p", { class: "heard-text" }, app.state.song.caption),
          h("div", { class: "popover-text secondary" }, spec.text("ui.song.heardNote")));
      },
    });
  }

  openDropPosition() {
    const app = this.app;
    const spec = app.spec;
    const position = app.daw.now();
    const positionText = `bar ${app.daw.barAt(position)}`;
    app.popovers.open({
      anchor: this.content,
      label: spec.text("ui.drop.positionTitle"),
      width: 300,
      onClose: () => {
        if (app.state.listen.drop) {
          app.state.listen.drop = null;
          app.update();
        }
      },
      build: (body, close) => {
        const atPlayhead = button(app, { label: spec.text("ui.drop.atPlayhead", { position: positionText }), kind: "secondary small", tip: "tip.drop.atPlayhead",
          onClick: () => {
            const pending = app.state.listen.drop;
            app.state.listen.drop = null;
            close();
            app.state.listen.drop = pending;
            app.placeDrop(true);
          } });
        const atBarOne = button(app, { label: spec.text("ui.drop.atBarOne"), kind: "secondary small", tip: "tip.drop.atBarOne",
          onClick: () => {
            const pending = app.state.listen.drop;
            app.state.listen.drop = null;
            close();
            app.state.listen.drop = pending;
            app.placeDrop(false);
          } });
        append(body, h("div", { class: "popover-title" }, spec.text("ui.drop.positionTitle")), h("div", { class: "popover-actions" }, atPlayhead, atBarOne));
      },
    });
  }
}
