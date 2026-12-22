// Takes region (§3.2, §5.6, §5.7, §6.9–§6.12): the tray header, take cards with the ♪ chip and notes preview, drag to
// reorder, delete or place, the card menu and the details popover, and the tray footer.

import { h, icon, clear, syncList, formatTime, noteName, append } from "../dom.js";
import { drawWaveform, peaks, monoOf } from "../audio.js";
import { button, iconButton, textButton, Segmented, setDisabled, banner, ring, setRing } from "../components.js";
import { rectIn } from "../overlays.js";

// CSS linear() easing that follows a critically damped spring (tokens: motion.spring).
function springEasing(response) {
  const omega = (2 * Math.PI) / response;
  const points = [];
  for (let i = 0; i <= 24; i += 1) {
    const t = (i / 24) * response;
    points.push((1 - (1 + omega * t) * Math.exp(-omega * t)).toFixed(4));
  }
  points[points.length - 1] = "1";
  return `linear(${points.join(", ")})`;
}

export class Takes {
  constructor(app) {
    this.app = app;
    const spec = app.spec;
    this.peaks = new Map();
    this.spring = springEasing(app.tokens.motion.spring.response);

    this.count = h("span", { class: "takes-count numeric" });
    this.fitAll = textButton(app, { label: "", onClick: () => app.fitAll() });
    this.muted = h("button", { type: "button", class: "badge muted-badge" }, icon("muted"), spec.text("ui.takes.mutedBadge"));
    this.muted.addEventListener("click", () => {
      app.state.playback = true;
      app.logHostAction("Take playback parameter set to on (automation may turn it off again)");
      app.update();
    });
    app.tooltips.bind(this.muted, "tip.takes.muted");
    this.monitor = new Segmented(app, {
      label: spec.tooltip("tip.takes.monitor").title,
      options: [{ value: "song", label: spec.text("ui.takes.withSong") }, { value: "alone", label: spec.text("ui.takes.alone") }],
      value: app.state.monitor,
      tip: "tip.takes.monitor",
      showLabel: false,
      className: "small",
      onChange: (value) => {
        app.state.monitor = value;
        app.update();
      },
    });
    this.levelIcon = h("span", { class: "level-icon" }, icon("level"));
    this.level = h("input", { type: "range", min: "-60", max: "12", step: "0.5", class: "level-slider", role: "slider" });
    this.level.addEventListener("input", () => {
      app.state.level = Number(this.level.value);
      app.update();
    });
    this.level.addEventListener("keydown", (event) => {
      if (!event.shiftKey || !["ArrowLeft", "ArrowRight", "ArrowUp", "ArrowDown"].includes(event.key)) return;
      event.preventDefault();
      const step = event.key === "ArrowLeft" || event.key === "ArrowDown" ? -0.1 : 0.1;
      app.state.level = Math.max(-60, Math.min(12, Math.round((app.state.level + step) * 10) / 10));
      app.update();
    });
    this.levelReadout = h("span", { class: "level-readout numeric" });
    const levelGroup = h("label", { class: "level-group" }, this.levelIcon, this.level, this.levelReadout);
    app.tooltips.bind(levelGroup, "tip.takes.level");
    this.compare = h("button", { type: "button", class: "toggle-button", "aria-pressed": "false" }, icon("compare"), spec.text("ui.takes.compare"));
    this.compare.addEventListener("click", () => app.toggleCompare());
    app.tooltips.bind(this.compare, "tip.takes.compare");
    this.head = h("div", { class: "tray-head" },
      h("h2", { class: "tray-title" }, spec.text("ui.takes.title"), this.count),
      h("span", { class: "spacer" }), this.fitAll, this.muted, this.monitor.element, levelGroup, this.compare);

    this.list = h("div", { class: "cards", role: "list", tabindex: "-1", "aria-label": spec.text("ui.takes.title") });
    this.list.addEventListener("keydown", (event) => this.onCardKey(event));
    this.empty = h("div", { class: "tray-empty" }, spec.text("ui.takes.empty"));
    this.trash = h("div", { class: "trash-zone", "aria-hidden": "true" }, icon("trash"), h("span", {}, spec.text("ui.takes.trashZone")));
    app.tooltips.bind(this.trash, "tip.takes.trash");
    this.row = h("div", { class: "cards-row" }, this.list, this.empty, this.trash);

    this.pressPlay = h("span", { class: "press-play" });
    this.place = button(app, { label: spec.text("ui.takes.place"), kind: "primary small", onClick: () => app.placeTake() });
    this.dragHint = h("span", { class: "drag-hint" }, spec.text("ui.takes.dragHint"));
    this.foot = h("div", { class: "tray-foot" }, this.pressPlay, h("span", { class: "spacer" }), this.dragHint, this.place);
    this.bannerSlot = h("div", { class: "banner-slot" });
    this.element = h("section", { class: "region takes", "aria-label": spec.text("ui.takes.title") }, this.head, this.row, this.foot, this.bannerSlot);
    this.bannerKey = "";
  }

  // --- Rendering ---------------------------------------------------------------------------------------------------

  render() {
    const app = this.app;
    const spec = app.spec;
    const state = app.state;
    const takes = state.takes;
    this.count.textContent = takes.length > 0 ? String(takes.length) : "";
    const changed = takes.filter((take) => app.tempoChanged(take) && !take.fitting);
    this.fitAll.hidden = changed.length < 2;
    if (changed.length >= 2) {
      this.fitAll.textContent = spec.text("ui.takes.fitAll", { bpm: app.daw.tempo });
      app.tooltips.bind(this.fitAll, "tip.takes.fitAll", { bpm: app.daw.tempo });
    }
    this.muted.hidden = state.playback;
    this.monitor.set(state.monitor);
    if (document.activeElement !== this.level) this.level.value = String(state.level);
    this.levelReadout.textContent = `${state.level > 0 ? "+" : ""}${state.level.toFixed(state.level % 1 === 0 ? 0 : 1)} dB`;
    this.compare.setAttribute("aria-pressed", String(state.compare.on));
    this.compare.classList.toggle("toggled", state.compare.on);

    this.empty.hidden = takes.length > 0;
    this.renderCards();

    const reaper = app.hasReaper();
    this.place.hidden = !reaper;
    this.dragHint.hidden = reaper;
    const selected = app.selectedTake();
    setDisabled(app, this.place, selected ? null : spec.text("ui.takes.reasonNoSelection"), "tip.takes.place");
    const showPress = state.pressPlay.visible && !app.daw.playing && takes.length > 0;
    this.pressPlay.textContent = showPress ? spec.text("msg.takes.pressPlay", { n: (selected ?? takes[0]).n }) : "";

    const bannerState = state.takesBanner;
    const key = bannerState ? `${bannerState.id}:${JSON.stringify(bannerState.params)}` : "";
    if (key !== this.bannerKey) {
      this.bannerKey = key;
      clear(this.bannerSlot);
      if (bannerState) {
        append(this.bannerSlot, banner(app, { ...bannerState, onDismiss: () => {
          state.takesBanner = null;
          app.update();
        } }));
      }
    }
  }

  renderCards() {
    const app = this.app;
    const takes = app.state.takes;
    const before = new Map();
    for (const element of this.list.children) {
      if (element.dataset.key) before.set(element.dataset.key, element.getBoundingClientRect());
    }
    const wanted = new Set(takes.map((take) => take.id));
    for (const element of [...this.list.children]) {
      if (element.dataset.key && !wanted.has(element.dataset.key)) this.leave(element);
    }
    let newIndex = 0;
    syncList(this.list, takes, (take) => take.id, (take) => {
      const element = this.createCard(take);
      if (take.isNew) {
        element.classList.add("entering");
        element.style.animationDelay = `${app.reducedMotion() ? 0 : newIndex * app.tokens.motion.durations.stagger}ms`;
        newIndex += 1;
        element.addEventListener("animationend", () => element.classList.remove("entering"), { once: true });
      }
      return element;
    }, (element, take) => this.updateCard(element, take));
    // The frame loop can run before this render in the same animation frame: draw the cards again next frame.
    this.lastFrameKey = null;
    if (!app.reducedMotion()) this.flip(before);
  }

  flip(before) {
    for (const element of this.list.children) {
      const previous = before.get(element.dataset.key);
      if (!previous || element.classList.contains("lifted")) continue;
      const now = element.getBoundingClientRect();
      const dx = previous.left - now.left;
      if (Math.abs(dx) < 1) continue;
      element.animate([{ transform: `translateX(${dx}px)` }, { transform: "translateX(0)" }],
        { duration: this.app.tokens.motion.spring.response, easing: this.spring });
    }
  }

  leave(element) {
    delete element.dataset.key;
    element.classList.add("leaving");
    element.setAttribute("aria-hidden", "true");
    setTimeout(() => {
      const before = new Map([...this.list.children].filter((child) => child.dataset.key).map((child) => [child.dataset.key, child.getBoundingClientRect()]));
      element.remove();
      if (!this.app.reducedMotion()) this.flip(before);
    }, this.app.motionMs("state"));
  }

  createCard(take) {
    const app = this.app;
    const spec = app.spec;
    const instrument = app.content.instrument(take.instrument);
    const card = h("div", { class: "take-card", role: "listitem", tabindex: "-1" });
    const play = iconButton(app, { iconName: "play", tip: "tip.takes.playFromStart", className: "small play", onClick: (event) => {
      event.stopPropagation();
      app.playFromStart(take.id);
    } });
    const number = h("button", { type: "button", class: "take-number numeric" }, String(take.n));
    app.tooltips.bind(number, "tip.takes.details");
    number.addEventListener("click", (event) => {
      event.stopPropagation();
      this.openDetails(take.id, number);
    });
    const more = iconButton(app, { iconName: "more", tip: "tip.takes.menu", className: "small more", onClick: (event) => {
      event.stopPropagation();
      this.openMenu(take.id, more);
    } });
    const tempo = h("button", { type: "button", class: "badge tempo-badge" }, icon("tempoChanged"), spec.text("ui.takes.badgeTempo"));
    app.tooltips.bind(tempo, "tip.takes.tempoBadge");
    tempo.addEventListener("click", (event) => {
      event.stopPropagation();
      app.fitTake(take.id);
    });
    const missing = h("span", { class: "badge danger-badge", tabindex: "0" }, spec.text("ui.takes.audioMissing"));
    app.tooltips.bindContent(missing, () => ({ title: spec.text("ui.takes.audioMissing"), body: spec.html("err.takeAudioMissing") }));
    const compareBadge = h("span", { class: "badge compare-badge" });
    const placed = h("span", { class: "badge placed-badge" }, spec.text("ui.takes.placedBadge"));
    const fitting = h("span", { class: "fitting" }, ring(16), h("span", { class: "fitting-text" }));
    const notesChip = h("button", { type: "button", class: "notes-chip" }, icon("notes"), ring(14));
    notesChip.addEventListener("click", (event) => {
      event.stopPropagation();
      if (this.suppressClick) return;
      app.toggleNotes(take.id);
    });
    const wave = h("canvas", { class: "waveform card-wave" });
    const notes = h("canvas", { class: "notes-roll" });
    const range = h("span", { class: "notes-range" }, h("span", { class: "notes-high" }), h("span", { class: "notes-low" }));
    append(card,
      play,
      h("div", { class: "card-main" },
        h("div", { class: "card-top" }, number, icon(instrument.icon, "card-icon"), h("span", { class: "card-quality" }),
          h("span", { class: "card-length numeric" }), h("span", { class: "card-badges" }, compareBadge), h("span", { class: "spacer" }), more),
        h("div", { class: "card-body" }, h("div", { class: "card-visual" }, wave, notes, range, fitting,
          h("span", { class: "card-overlay" }, tempo, placed, missing)), notesChip)),
      h("span", { class: "new-dot", "aria-hidden": "true" }));
    card.addEventListener("click", () => app.selectTake(take.id));
    card.addEventListener("pointerdown", (event) => this.pointerDown(event, take.id, "card"));
    notesChip.addEventListener("pointerdown", (event) => {
      event.stopPropagation();
      this.pointerDown(event, take.id, "notes");
    });
    card.addEventListener("contextmenu", (event) => {
      event.preventDefault();
      this.openMenu(take.id, more);
    });
    this.loadPeaks(take);
    return card;
  }

  async loadPeaks(take) {
    if (!take.audio) return;
    const key = `${take.audio.song}/${take.audio.track}`;
    if (this.peaks.has(key)) return;
    this.peaks.set(key, null);
    const buffer = await this.app.fixtures.buffer(this.app.daw.ensureContext(), take.audio.song, take.audio.track);
    this.peaks.set(key, peaks(monoOf(buffer), buffer.sampleRate, 0, buffer.duration, 400));
    this.drawKey = "";
  }

  updateCard(card, take) {
    const app = this.app;
    const spec = app.spec;
    const state = app.state;
    const instrument = app.content.instrument(take.instrument);
    const selected = state.selectedId === take.id;
    card.classList.toggle("selected", selected);
    card.setAttribute("aria-selected", String(selected));
    card.classList.toggle("new", take.isNew);
    card.classList.toggle("missing", take.missing);
    card.tabIndex = selected || (!state.selectedId && state.takes[0]?.id === take.id) ? 0 : -1;
    app.tooltips.bind(card, "tip.takes.card", { n: take.n });
    card.querySelector(".card-quality").textContent = app.qualityLabel(take.quality);
    card.querySelector(".card-length").textContent = formatTime(take.duration);
    card.querySelector(".play").hidden = !app.hasReaper();
    const compare = state.compare;
    const letter = compare.on ? (compare.a === take.id ? "A" : compare.b === take.id ? "B" : "") : "";
    const compareBadge = card.querySelector(".compare-badge");
    compareBadge.textContent = letter;
    compareBadge.hidden = !letter;
    card.querySelector(".tempo-badge").hidden = !app.tempoChanged(take) || take.fitting || take.missing;
    card.querySelector(".placed-badge").hidden = state.placing !== take.id;
    card.querySelector(".danger-badge").hidden = !take.missing;
    const fitting = card.querySelector(".fitting");
    fitting.hidden = !take.fitting;
    if (take.fitting) {
      setRing(fitting.querySelector(".ring"), null);
      fitting.querySelector(".fitting-text").textContent = spec.text("phase.fitting", { bpm: take.fittingTo });
    }
    const chip = card.querySelector(".notes-chip");
    chip.hidden = take.notes === "none" || take.missing;
    const showing = state.notesShown.has(take.id) && take.notes === "ready";
    chip.className = `notes-chip ${take.notes}${showing ? " showing" : ""}`;
    setRing(chip.querySelector(".ring"), null);
    const notesTip = { writing: "tip.takes.notesWriting", ready: "tip.takes.notes", failed: "tip.takes.notesFailed", off: "tip.takes.notesOff" }[take.notes];
    if (notesTip) app.tooltips.bind(chip, notesTip);
    card.classList.toggle("showing-notes", showing);
    const placing = state.placing === take.id;
    if (placing && !card.classList.contains("placing")) this.flyPlaced(card);
    card.classList.toggle("placing", placing);
    card.setAttribute("aria-description", `${instrument.name}, ${app.qualityLabel(take.quality)}, ${formatTime(take.duration)}`);
  }

  // "Placed ✓": a copy of the card flies toward the tray's left edge (§6.10).
  flyPlaced(card) {
    const app = this.app;
    if (app.reducedMotion()) return;
    const rect = rectIn(app.window, card, app.scale);
    const ghost = card.cloneNode(true);
    ghost.classList.add("fly-ghost");
    Object.assign(ghost.style, { left: `${rect.left}px`, top: `${rect.top}px`, width: `${rect.width}px`, height: `${rect.height}px` });
    append(app.layer, ghost);
    const animation = ghost.animate([
      { transform: "translate(0, 0) scale(1)", opacity: 0.9 },
      { transform: `translate(${-rect.left + 8}px, -12px) scale(0.6)`, opacity: 0 },
    ], { duration: app.tokens.motion.durations.panel, easing: "cubic-bezier(0.65, 0, 0.35, 1)" });
    animation.onfinish = () => ghost.remove();
  }

  frame() {
    const app = this.app;
    const theme = getComputedStyle(app.window);
    const colour = theme.getPropertyValue("--colour-text-secondary").trim();
    const selectedColour = theme.getPropertyValue("--colour-accent-text").trim();
    const playheadColour = theme.getPropertyValue("--colour-text-primary").trim();
    const position = app.daw.playing ? app.daw.now() : null;
    const key = `${this.drawKey}:${app.window.dataset.theme}:${position === null ? "stopped" : Math.round(position * 30)}:${app.state.selectedId}:${app.state.takes.length}:${[...app.state.notesShown].join()}`;
    if (key === this.lastFrameKey) return;
    this.lastFrameKey = key;
    for (const card of this.list.children) {
      const take = app.takeById(card.dataset.key);
      if (!take) continue;
      const selected = take.id === app.state.selectedId;
      const playhead = selected && position !== null ? (position - take.start) / take.duration : null;
      const canvas = card.querySelector(".card-wave");
      const data = take.audio ? this.peaks.get(`${take.audio.song}/${take.audio.track}`) : null;
      drawWaveform(canvas, data, { colour: selected ? selectedColour : colour, playhead, playheadColour, flat: take.missing || !data });
      if (card.classList.contains("showing-notes")) this.drawNotes(card, take, playhead, selected ? selectedColour : colour, playheadColour);
    }
  }

  drawNotes(card, take, playhead, colour, playheadColour) {
    const canvas = card.querySelector(".notes-roll");
    const truth = this.app.fixtures.truth(take.audio.song);
    const part = truth.instruments.find((instrument) => instrument.track === take.audio.track);
    if (!part) return;
    const ratio = window.devicePixelRatio || 1;
    const width = canvas.clientWidth;
    const height = canvas.clientHeight;
    if (width === 0) return;
    canvas.width = Math.round(width * ratio);
    canvas.height = Math.round(height * ratio);
    const context = canvas.getContext("2d");
    context.setTransform(ratio, 0, 0, ratio, 0, 0);
    const pitches = part.notes.map((note) => note.pitch);
    const low = Math.min(...pitches);
    const high = Math.max(...pitches);
    const lanes = Math.max(1, high - low + 1);
    const laneHeight = height / lanes;
    context.fillStyle = colour;
    for (const note of part.notes) {
      const x = (note.onset / take.duration) * width;
      const w = Math.max(1.5, ((note.offset - note.onset) / take.duration) * width);
      const y = height - (note.pitch - low + 1) * laneHeight;
      context.fillRect(x, y, w, Math.max(1.5, laneHeight - 0.5));
    }
    if (playhead !== null && playhead >= 0 && playhead <= 1) {
      context.fillStyle = playheadColour;
      context.fillRect(Math.round(playhead * width) - 1, 0, 2, height);
    }
    card.querySelector(".notes-high").textContent = noteName(high);
    card.querySelector(".notes-low").textContent = noteName(low);
    canvas.setAttribute("aria-label", `${part.notes.length} notes from ${noteName(low)} to ${noteName(high)}`);
  }

  focusCard(id) {
    const card = [...this.list.children].find((element) => element.dataset.key === id);
    card?.focus({ preventScroll: false });
    card?.scrollIntoView({ block: "nearest", inline: "nearest" });
  }

  onCardKey(event) {
    const app = this.app;
    const card = event.target.closest(".take-card");
    if (!card || event.target !== card) return;
    const id = card.dataset.key;
    const mod = app.state.env.os === "mac" ? event.metaKey : event.ctrlKey;
    const index = app.state.takes.findIndex((take) => take.id === id);
    if (event.key === "Delete" || event.key === "Backspace") {
      event.preventDefault();
      app.deleteTake(id);
    } else if (event.altKey && (event.key === "ArrowLeft" || event.key === "ArrowRight")) {
      event.preventDefault();
      app.moveTake(id, index + (event.key === "ArrowLeft" ? -1 : 1));
      requestAnimationFrame(() => this.focusCard(id));
    } else if (event.key === "ArrowLeft" || event.key === "ArrowRight") {
      event.preventDefault();
      app.stepTake(event.key === "ArrowLeft" ? -1 : 1);
    } else if (event.key === "Home" || event.key === "End") {
      event.preventDefault();
      const target = app.state.takes[event.key === "Home" ? 0 : app.state.takes.length - 1];
      if (target) {
        app.selectTake(target.id);
        this.focusCard(target.id);
      }
    } else if (event.key === "Enter") {
      event.preventDefault();
      app.selectTake(id);
    } else if (mod && (event.key === "c" || event.key === "C")) {
      event.preventDefault();
      app.copyDescription(id);
    } else if (event.key === "ContextMenu" || (event.shiftKey && event.key === "F10")) {
      event.preventDefault();
      this.openMenu(id, card.querySelector(".more"));
    } else if (event.key === "n" || event.key === "N") {
      event.preventDefault();
      app.toggleNotes(id);
    }
  }

  // --- Dragging (§5.6, §6.9, §6.10, §6.12) ---------------------------------------------------------------------------

  pointerDown(event, id, kind) {
    if (event.button !== 0) return;
    if (kind === "card" && event.target.closest("button")) return;
    const take = this.app.takeById(id);
    if (!take || take.missing || (kind === "notes" && take.notes !== "ready")) return;
    const start = { x: event.clientX, y: event.clientY };
    const source = event.currentTarget;
    let drag = null;
    const move = (moveEvent) => {
      const distance = Math.hypot(moveEvent.clientX - start.x, moveEvent.clientY - start.y);
      if (!drag && distance >= this.app.tokens.layout.dragThreshold) drag = this.startDrag(id, kind, source, start);
      if (drag) this.moveDrag(drag, moveEvent);
    };
    const up = (upEvent) => {
      window.removeEventListener("pointermove", move);
      window.removeEventListener("pointerup", up);
      window.removeEventListener("keydown", key, true);
      if (drag) {
        this.suppressClick = true;
        setTimeout(() => { this.suppressClick = false; }, 0);
        this.endDrag(drag, upEvent, false);
      }
    };
    const key = (keyEvent) => {
      if (keyEvent.key !== "Escape" || !drag) return;
      keyEvent.stopPropagation();
      window.removeEventListener("pointermove", move);
      window.removeEventListener("pointerup", up);
      window.removeEventListener("keydown", key, true);
      this.endDrag(drag, null, true);
      drag = null;
    };
    window.addEventListener("pointermove", move);
    window.addEventListener("pointerup", up);
    window.addEventListener("keydown", key, true);
  }

  startDrag(id, kind, source, start) {
    const app = this.app;
    app.tooltips.hide();
    app.tooltips.suppressed = true;
    const card = source.closest(".take-card") ?? source;
    const lifted = kind === "notes" ? source : card;
    lifted.classList.add("lifted");
    const rect = lifted.getBoundingClientRect();
    const image = lifted.cloneNode(true);
    image.classList.add("drag-image");
    image.classList.remove("lifted");
    Object.assign(image.style, { width: `${rect.width}px`, height: `${rect.height}px`, left: `${rect.left}px`, top: `${rect.top}px` });
    image.dataset.theme = app.window.dataset.theme;
    append(document.body, image);
    if (kind === "card") this.element.classList.add("dragging");
    return { id, kind, lifted, image, offset: { x: start.x - rect.left, y: start.y - rect.top }, order: app.state.takes.map((take) => take.id) };
  }

  moveDrag(drag, event) {
    const app = this.app;
    drag.image.style.left = `${event.clientX - drag.offset.x}px`;
    drag.image.style.top = `${event.clientY - drag.offset.y}px`;
    const windowRect = app.window.getBoundingClientRect();
    const outside = event.clientX < windowRect.left || event.clientX > windowRect.right || event.clientY < windowRect.top || event.clientY > windowRect.bottom;
    drag.image.classList.toggle("outside", outside);
    app.dragOverHarness?.(outside ? event : null, drag.kind);
    if (drag.kind !== "card") return;
    const trashRect = this.trash.getBoundingClientRect();
    const overTrash = event.clientX >= trashRect.left && event.clientX <= trashRect.right && event.clientY >= trashRect.top && event.clientY <= trashRect.bottom;
    this.trash.classList.toggle("over", overTrash);
    const listRect = this.list.getBoundingClientRect();
    if (outside || overTrash || event.clientY < listRect.top - 20 || event.clientY > listRect.bottom + 20) return;
    const cards = [...this.list.children].filter((element) => element.dataset.key && element.dataset.key !== drag.id);
    let index = cards.findIndex((element) => {
      const rect = element.getBoundingClientRect();
      return event.clientX < rect.left + rect.width / 2;
    });
    if (index < 0) index = cards.length;
    const current = app.state.takes.findIndex((take) => take.id === drag.id);
    if (current !== index) app.moveTake(drag.id, index);
  }

  endDrag(drag, event, cancelled) {
    const app = this.app;
    app.tooltips.suppressed = false;
    this.element.classList.remove("dragging");
    drag.lifted.classList.remove("lifted");
    const overTrash = this.trash.classList.contains("over");
    this.trash.classList.remove("over");
    app.dragOverHarness?.(null, drag.kind);
    let placedOutside = false;
    if (!cancelled && event) {
      const windowRect = app.window.getBoundingClientRect();
      const outside = event.clientX < windowRect.left || event.clientX > windowRect.right || event.clientY < windowRect.top || event.clientY > windowRect.bottom;
      if (outside) placedOutside = app.dropOnHarness?.(event, app.takeById(drag.id), drag.kind) ?? false;
    }
    if (cancelled) {
      const order = drag.order;
      app.state.takes.sort((a, b) => order.indexOf(a.id) - order.indexOf(b.id));
      app.update();
    } else if (overTrash && drag.kind === "card") {
      app.deleteTake(drag.id);
    }
    const image = drag.image;
    image.animate([{ opacity: placedOutside ? 0.9 : 0.6 }, { opacity: 0 }], { duration: app.motionMs("quick") || 1 }).onfinish = () => image.remove();
  }

  // --- Menus and popovers ----------------------------------------------------------------------------------------

  openMenu(id, anchor) {
    const app = this.app;
    const spec = app.spec;
    const take = app.takeById(id);
    if (!take) return;
    if (take.missing) {
      app.popovers.menu({ anchor, label: spec.tooltip("tip.takes.menu").title, width: 220, items: [
        { label: spec.text("ui.takes.menuRemove"), tip: "tip.takes.remove", run: () => app.removeMissing(id) },
      ] });
      return;
    }
    const instrument = app.content.instrument(take.instrument);
    const notesReason = !instrument.notes ? spec.tooltip("tip.takes.notesUnavailable").body
      : take.notes === "writing" ? spec.text("ui.takes.reasonNotesWriting")
        : take.notes === "failed" || take.notes === "off" ? spec.text("ui.takes.reasonNotesFailed") : null;
    const items = [
      { label: spec.text("ui.takes.menuRefine"), tip: "tip.takes.refine", run: () => app.refine(id) },
      { label: spec.text("ui.takes.menuCopy"), tip: "tip.takes.copyDescription", run: () => app.copyDescription(id) },
      { label: spec.text("ui.takes.menuDetails"), tip: "tip.takes.details", run: () => this.openDetails(id, anchor) },
    ];
    if (app.tempoChanged(take)) items.push({ label: spec.text("ui.takes.menuFit"), tip: "tip.takes.tempoBadge", run: () => app.fitTake(id) });
    items.push({ separator: true },
      { label: spec.text("ui.takes.menuExportAudio"), tip: "tip.takes.exportAudio", run: () => app.exportTake(id, "audio") },
      { label: spec.text("ui.takes.menuExportMidi"), tip: "tip.takes.exportMidi", disabled: Boolean(notesReason), reason: notesReason, run: () => app.exportTake(id, "midi") },
      { label: spec.text("ui.takes.menuExportScore"), tip: "tip.takes.exportScore", disabled: Boolean(notesReason), reason: notesReason, run: () => app.exportTake(id, "score") },
      { label: spec.text("ui.takes.menuShow"), tip: "tip.takes.showInFolder", run: () => app.logHostAction(`Show “${app.fileName(take, "wav")}” in the takes folder`) },
      { separator: true },
      { label: spec.text("ui.takes.menuNotesAgain"), tip: "tip.takes.writeNotesAgain", disabled: !instrument.notes || take.notes === "writing",
        reason: !instrument.notes ? spec.tooltip("tip.takes.notesUnavailable").body : take.notes === "writing" ? spec.text("ui.takes.reasonNotesWriting") : null,
        run: () => app.writeNotes(id) });
    if (app.hasReaper()) {
      items.push({ label: spec.text("ui.takes.menuPlaceNotes"), tip: "tip.takes.placeNotes", disabled: Boolean(notesReason), reason: notesReason, run: () => app.placeNotes(id) });
    }
    items.push({ separator: true }, { label: spec.text("ui.takes.menuDelete"), tip: "tip.takes.delete", danger: true, run: () => app.deleteTake(id) });
    app.popovers.menu({ anchor, label: spec.tooltip("tip.takes.menu").title, width: 250, items, placement: "above" });
  }

  openDetails(id, anchor) {
    const app = this.app;
    const spec = app.spec;
    const take = app.takeById(id);
    if (!take) return;
    const instrument = app.content.instrument(take.instrument);
    app.popovers.open({
      anchor,
      label: spec.text("ui.takes.detailsTitle", { n: take.n, Instrument: instrument.name }),
      width: 340,
      placement: "above",
      build: (body, close) => {
        const options = [];
        if (app.state.env.conditional) {
          const [follow, variation] = spec.textWithoutNote("ui.takes.detailsOptions", {}).split(" · ");
          options.push(follow.replace("{value}", spec.text(`ui.options.${take.follow}`)), variation.replace("{value}", spec.text(`ui.options.${take.variation}`)));
        }
        const when = new Intl.DateTimeFormat(undefined, { dateStyle: "medium", timeStyle: "short" }).format(take.made);
        const refine = button(app, { label: spec.text("ui.takes.refine"), kind: "secondary small", tip: "tip.takes.refine", onClick: () => {
          close();
          app.refine(id);
        } });
        const copy = button(app, { label: spec.text("ui.takes.copyDescription"), kind: "secondary small", tip: "tip.takes.copyDescription", onClick: () => {
          close();
          app.copyDescription(id);
        } });
        append(body,
          h("div", { class: "popover-title" }, spec.text("ui.takes.detailsTitle", { n: take.n, Instrument: instrument.name })),
          h("div", { class: "details-row" }, spec.text("ui.takes.detailsDescription", { description: take.description })),
          h("div", { class: "details-row" }, spec.text("ui.takes.detailsQuality", { quality: app.qualityLabel(take.quality) })),
          options.length ? h("div", { class: "details-row" }, options.join(" · ")) : null,
          h("div", { class: "details-row numeric" }, spec.text("ui.takes.detailsSeed", { seed: take.seed })),
          h("div", { class: "details-row" }, spec.text("ui.takes.detailsMadeAt", { bpm: take.bpm, metre: take.metre, key: take.key ?? spec.text("ui.song.keyUnknown") })),
          h("div", { class: "details-row secondary" }, spec.text("ui.takes.detailsWhen", { "date and time": when })),
          h("div", { class: "popover-actions" }, refine, copy));
      },
    });
  }
}
