// Describe region (§3.2, §5.4, §6.6, §6.7, §7): instrument tiles, the suggestion carousel, the description editor with
// chips and Polish, and the guidance strip (balance dots, check line, dimension menus).

import { h, icon, clear, syncList, append } from "../dom.js";
import { DIMENSIONS } from "../content.js";
import { containsPhrase } from "../app.js";
import { diffWords } from "../guidance.js";
import { button, iconButton, textButton, setDisabled, setLabel } from "../components.js";

const MAX_LENGTH = 400;
const COUNTER_FROM = 300;

function escapeHtml(text) {
  return text.replace(/[&<>"]/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" })[c]);
}

export class Describe {
  constructor(app) {
    this.app = app;
    const spec = app.spec;
    this.guideButton = iconButton(app, { iconName: "info", tip: "tip.describe.guide", tipParams: () => ({ instrument: this.instrumentName() }),
      className: "small", onClick: (event) => app.openGuide(event.currentTarget) });

    this.tiles = h("div", { class: "tiles", role: "radiogroup", "aria-label": "Instrument" });
    this.tileButtons = new Map();
    for (const instrument of app.content.instruments) {
      const tile = h("button", { type: "button", class: "tile", role: "radio", "aria-checked": "false", tabindex: "-1" },
        icon(instrument.icon, "tile-icon"), h("span", { class: "tile-label" }, instrument.tile));
      tile.addEventListener("click", () => app.chooseInstrument(instrument.track));
      app.tooltips.bind(tile, "tip.describe.instrument", { Instrument: instrument.name });
      this.tileButtons.set(instrument.track, tile);
      append(this.tiles, tile);
    }
    this.tiles.addEventListener("keydown", (event) => this.onTileKey(event));
    this.tilesScroller = h("div", { class: "tiles-scroller" }, this.tiles);

    this.previous = iconButton(app, { iconName: "chevronLeft", tip: "tip.describe.previous", className: "small", onClick: () => this.page(-1) });
    this.next = iconButton(app, { iconName: "chevronRight", tip: "tip.describe.next", className: "small", onClick: () => this.page(1) });
    this.more = iconButton(app, { iconName: "moreSuggestions", tip: "tip.describe.more", className: "small", onClick: () => {
      app.state.describe.set += 1;
      app.state.describe.page = 0;
      app.update();
    } });
    this.cards = h("div", { class: "carousel", role: "list" });
    this.cards.addEventListener("keydown", (event) => this.onCardKey(event));
    this.carouselEmpty = h("div", { class: "carousel-empty" }, spec.text("ui.describe.chooseInstrument"));
    this.carousel = h("div", { class: "carousel-row" }, this.previous, this.cards, this.next, this.more, this.carouselEmpty);

    this.textarea = h("textarea", { class: "editor-text", maxlength: String(MAX_LENGTH), rows: "3", spellcheck: "false" });
    this.textarea.addEventListener("input", () => app.typed(this.textarea.value));
    this.textarea.addEventListener("scroll", () => {
      this.backdrop.scrollTop = this.textarea.scrollTop;
    });
    app.tooltips.bind(this.textarea, "tip.describe.editor");
    this.backdrop = h("div", { class: "editor-backdrop", "aria-hidden": "true" });
    this.diff = h("div", { class: "editor-diff", tabindex: "0" });
    this.area = h("div", { class: "editor-area" }, this.backdrop, this.textarea, this.diff);
    this.chipRow = h("div", { class: "chip-row", role: "group" });
    this.counter = h("span", { class: "counter numeric", tabindex: "0" });
    app.tooltips.bind(this.counter, "tip.describe.counter");
    this.variations = iconButton(app, { iconName: "variations", tip: "tip.describe.variations", className: "small", onClick: () => this.openVariations() });
    this.polishButton = button(app, { label: spec.text("ui.describe.polish"), kind: "secondary small", iconName: "polish", onClick: () => app.polish() });
    this.useButton = button(app, { label: spec.text("ui.describe.polishUse"), kind: "primary small", tip: "tip.describe.polishUse", onClick: () => app.usePolish() });
    this.keepButton = button(app, { label: spec.text("ui.describe.polishKeep"), kind: "secondary small", tip: "tip.describe.polishKeep", onClick: () => app.keepMine() });
    this.bar = h("div", { class: "editor-bar" }, this.chipRow,
      h("div", { class: "editor-actions" }, this.counter, this.variations, this.polishButton, this.keepButton, this.useButton));
    this.editor = h("div", { class: "editor" }, this.area, this.bar);

    this.dots = new Map();
    this.balance = h("div", { class: "balance", role: "group" });
    for (const dimension of DIMENSIONS) {
      const dot = h("button", { type: "button", class: "balance-dot" }, h("span", { class: "dot" }), h("span", { class: "dot-label" }, spec.text(`ui.guide.${dimension}`)));
      dot.addEventListener("click", () => {
        if (!dot.classList.contains("lit")) this.openDimensionMenu(dimension, dot);
      });
      this.dots.set(dimension, dot);
      append(this.balance, dot);
    }
    app.tooltips.bind(this.balance, "tip.describe.balance", {}, { extra: () => this.balanceState() });
    this.checkLine = h("div", { class: "check-line", role: "status" });
    this.menuButtons = new Map();
    this.menus = h("div", { class: "dimension-menus" });
    for (const dimension of [...DIMENSIONS, "shape"]) {
      const name = dimension.charAt(0).toUpperCase() + dimension.slice(1);
      const menuButton = textButton(app, { label: spec.text(`ui.describe.add${name}`), tip: `tip.describe.add${name}`, accent: false,
        className: "dimension-button", onClick: (event) => this.openDimensionMenu(dimension, event.currentTarget) });
      this.menuButtons.set(dimension, menuButton);
      append(this.menus, menuButton);
    }
    this.strip = h("div", { class: "guidance-strip" }, this.balance, this.checkLine, this.menus);

    this.body = h("div", { class: "region-body" }, this.tilesScroller, this.carousel, this.editor, this.strip);
    this.element = h("section", { class: "region describe", "aria-label": spec.text("ui.step.describe") },
      h("div", { class: "gutter" }, h("h2", { class: "step-heading" }, spec.text("ui.step.describe")), this.guideButton), this.body);
    this.checkKey = "";
    this.slotContent = [];
  }

  instrumentName() {
    const track = this.app.state.describe.instrument;
    return track ? this.app.content.instrument(track).name.toLowerCase() : "";
  }

  cardsPerPage() {
    const width = this.app.window.dataset.width;
    const counts = this.app.tokens.layout.suggestionCards;
    return width === "narrow" ? counts.narrow : width === "wide" ? counts.wide : counts.regular;
  }

  page(step) {
    const describe = this.app.state.describe;
    const count = this.app.suggestions().length;
    const pages = Math.max(1, Math.ceil(count / this.cardsPerPage()));
    describe.page = (describe.page + step + pages) % pages;
    this.app.update();
  }

  onTileKey(event) {
    const tiles = [...this.tileButtons.values()];
    const index = tiles.indexOf(document.activeElement);
    if (index < 0) return;
    let next = null;
    if (event.key === "ArrowRight" || event.key === "ArrowDown") next = Math.min(tiles.length - 1, index + 1);
    if (event.key === "ArrowLeft" || event.key === "ArrowUp") next = Math.max(0, index - 1);
    if (event.key === "Home") next = 0;
    if (event.key === "End") next = tiles.length - 1;
    if (next === null) return;
    event.preventDefault();
    tiles.forEach((tile, position) => { tile.tabIndex = position === next ? 0 : -1; });
    tiles[next].focus();
    tiles[next].scrollIntoView({ block: "nearest", inline: "nearest" });
  }

  onCardKey(event) {
    const cards = [...this.cards.querySelectorAll(".suggestion")];
    const index = cards.indexOf(document.activeElement);
    if (index < 0) return;
    let next = null;
    if (event.key === "ArrowRight") next = index + 1;
    if (event.key === "ArrowLeft") next = index - 1;
    if (event.key === "Home") next = 0;
    if (event.key === "End") next = cards.length - 1;
    if (next === null) return;
    event.preventDefault();
    if (next >= cards.length) {
      this.page(1);
      requestAnimationFrame(() => this.cards.querySelector(".suggestion")?.focus());
    } else if (next < 0) {
      this.page(-1);
      requestAnimationFrame(() => [...this.cards.querySelectorAll(".suggestion")].pop()?.focus());
    } else {
      cards[next].focus();
    }
  }

  // --- Rendering ---------------------------------------------------------------------------------------------------

  render() {
    const app = this.app;
    const spec = app.spec;
    const describe = app.state.describe;
    const track = describe.instrument;
    for (const [key, tile] of this.tileButtons) {
      const selected = key === track;
      tile.setAttribute("aria-checked", String(selected));
      tile.classList.toggle("selected", selected);
      if (document.activeElement?.parentElement !== this.tiles) tile.tabIndex = selected || (!track && key === "drums") ? 0 : -1;
    }
    if (track && this.lastTrack !== track) {
      this.lastTrack = track;
      this.tileButtons.get(track).scrollIntoView({ block: "nearest", inline: "nearest" });
    }
    this.renderCarousel();
    this.renderEditor();
    this.renderStrip();
    this.menuButtons.get("shape").hidden = !app.state.env.conditional;
    this.guideButton.hidden = false;
    setDisabled(app, this.guideButton, null, "tip.describe.guide", { instrument: this.instrumentName() || spec.text("ui.describe.ghostNoInstrument") });
  }

  renderCarousel() {
    const app = this.app;
    const describe = app.state.describe;
    const hasInstrument = Boolean(describe.instrument);
    this.carousel.classList.toggle("empty", !hasInstrument);
    if (!hasInstrument) {
      clear(this.cards);
      return;
    }
    const all = app.suggestions();
    const perPage = this.cardsPerPage();
    const pages = Math.max(1, Math.ceil(all.length / perPage));
    if (describe.page >= pages) describe.page = 0;
    const start = describe.page * perPage;
    const shown = Array.from({ length: perPage }, (_, index) => all[(start + index) % all.length]);
    const loadedVisible = app.isUnchangedSuggestion() ? describe.loaded : null;
    syncList(this.cards, shown.map((suggestion, slot) => ({ suggestion, slot })), (entry) => entry.slot, () => {
      const title = h("span", { class: "suggestion-title" });
      const text = h("span", { class: "suggestion-text" });
      const card = h("button", { type: "button", class: "suggestion", role: "listitem" }, title, text);
      card.addEventListener("click", () => {
        const suggestion = app.suggestionById(card.dataset.suggestion);
        if (suggestion) app.loadSuggestion(suggestion);
      });
      return card;
    }, (card, { suggestion, slot }) => {
      if (card.dataset.suggestion !== suggestion.id) {
        const changed = card.dataset.suggestion !== undefined;
        card.dataset.suggestion = suggestion.id;
        card.querySelector(".suggestion-title").textContent = suggestion.title;
        card.querySelector(".suggestion-text").textContent = suggestion.text;
        app.tooltips.bind(card, "tip.describe.suggestion", { Title: suggestion.title });
        if (changed) {
          card.classList.remove("swap");
          void card.offsetWidth;
          card.classList.add("swap");
        }
      }
      card.classList.toggle("loaded", suggestion.id === loadedVisible);
      card.tabIndex = slot === 0 ? 0 : -1;
    });
  }

  renderEditor() {
    const app = this.app;
    const spec = app.spec;
    const describe = app.state.describe;
    const track = describe.instrument;
    const textarea = this.textarea;
    const disabled = !track;
    textarea.disabled = disabled;
    const ghost = track
      ? app.content.ghost.get(track)
      : spec.text("ui.describe.ghostNoInstrument");
    if (textarea.placeholder !== ghost) textarea.placeholder = ghost;
    if (textarea.value !== describe.text) {
      const focused = document.activeElement === textarea;
      textarea.value = describe.text;
      if (focused) textarea.setSelectionRange(describe.text.length, describe.text.length);
    }
    const showing = describe.polish?.state === "showing";
    this.editor.classList.toggle("showing-changes", showing);
    this.editor.classList.toggle("polishing", describe.polish?.state === "running");
    if (showing) {
      const key = `${describe.text}→${describe.polish.result}`;
      if (this.diffKey !== key) {
        this.diffKey = key;
        clear(this.diff);
        for (const part of diffWords(describe.text, describe.polish.result)) {
          append(this.diff, h("span", { class: `diff-${part.type}` }, part.text));
        }
      }
    }
    this.backdrop.innerHTML = this.highlight(describe.text);
    this.backdrop.scrollTop = textarea.scrollTop;

    syncList(this.chipRow, describe.chips, (chip) => chip.id, (chip) => this.createChip(chip), (element, chip) => {
      element.classList.toggle("off", !chip.on);
      const toggle = element.querySelector(".chip-toggle");
      toggle.setAttribute("aria-pressed", String(chip.on));
      const label = element.querySelector(".chip-label");
      if (label.textContent !== chip.phrase) label.textContent = chip.phrase;
      app.tooltips.bind(toggle, "tip.describe.chip", { Chip: chip.phrase });
      app.tooltips.bind(element.querySelector(".chip-remove"), "tip.describe.chipRemove", { chip: chip.phrase });
    });

    const length = describe.text.length;
    this.counter.hidden = length < COUNTER_FROM;
    this.counter.textContent = spec.text("ui.describe.counter", { count: length });
    this.counter.classList.toggle("limit", length >= MAX_LENGTH);

    const running = describe.polish?.state === "running";
    setLabel(this.polishButton, running ? spec.text("phase.polishing") : spec.text("ui.describe.polish"));
    this.polishButton.classList.toggle("busy", running);
    const reason = describe.text.trim() === "" ? spec.text("ui.describe.reasonPolishEmpty")
      : !app.engineReady() ? spec.text("ui.describe.reasonPolishEngine") : null;
    setDisabled(app, this.polishButton, disabled ? spec.text("ui.describe.ghostNoInstrument") : reason, "tip.describe.polish");
    setDisabled(app, this.variations, disabled ? spec.text("ui.describe.ghostNoInstrument") : null, "tip.describe.variations");
    this.polishButton.hidden = showing;
    this.useButton.hidden = !showing;
    this.keepButton.hidden = !showing;
  }

  createChip(chip) {
    const app = this.app;
    const toggle = h("button", { type: "button", class: "chip-toggle", "aria-pressed": "true" }, h("span", { class: "chip-label" }, chip.phrase));
    const remove = h("button", { type: "button", class: "chip-remove" }, icon("close"));
    const element = h("span", { class: `chip dim-${chip.dimension}` }, toggle, remove);
    toggle.addEventListener("click", () => app.toggleChip(chip.id));
    remove.addEventListener("click", () => app.removeChip(chip.id));
    const menu = (event) => {
      event.preventDefault();
      this.openChipMenu(chip.id, toggle);
    };
    toggle.addEventListener("contextmenu", menu);
    toggle.addEventListener("keydown", (event) => {
      if (event.key === "ContextMenu" || (event.shiftKey && event.key === "F10")) menu(event);
    });
    return element;
  }

  // Chip phrases underlined in the accent colour; text matched by a shown hint underlined in the hint's colour.
  highlight(text) {
    const app = this.app;
    const describe = app.state.describe;
    const marks = [];
    for (const chip of describe.chips) {
      if (!chip.on) continue;
      const escaped = chip.phrase.replace(/[.*+?^${}()|[\]\\]/g, "\\$&");
      const match = new RegExp(`(?<![\\w-])${escaped}(?![\\w-])`, "i").exec(text);
      if (match) marks.push({ start: match.index, end: match.index + match[0].length, kind: "chip" });
    }
    for (const hint of this.currentHints ?? []) {
      if (hint.span) marks.push({ start: hint.span[0], end: hint.span[1], kind: hint.level === "warning" ? "warning" : "tip" });
    }
    marks.sort((a, b) => a.start - b.start || (a.kind === "chip" ? 1 : -1));
    let html = "";
    let position = 0;
    for (const mark of marks) {
      if (mark.start < position) continue;
      html += escapeHtml(text.slice(position, mark.start));
      html += `<mark class="mark-${mark.kind}">${escapeHtml(text.slice(mark.start, mark.end))}</mark>`;
      position = mark.end;
    }
    html += escapeHtml(text.slice(position));
    return `${html}\n`;
  }

  balanceState() {
    const app = this.app;
    const spec = app.spec;
    const coverage = this.coverage ?? {};
    const names = (list) => list.map((dimension) => spec.text(`ui.guide.${dimension}`)).join(", ") || "–";
    const covered = DIMENSIONS.filter((dimension) => coverage[dimension]);
    const missing = DIMENSIONS.filter((dimension) => !coverage[dimension]);
    return spec.html("tip.describe.balanceState", { covered: names(covered), missing: names(missing) });
  }

  renderStrip() {
    const app = this.app;
    const spec = app.spec;
    const describe = app.state.describe;
    const result = app.check();
    this.coverage = result.coverage;
    this.currentHints = result.hints;
    this.backdrop.innerHTML = this.highlight(describe.text);
    const covered = DIMENSIONS.filter((dimension) => result.coverage[dimension]);
    for (const [dimension, dot] of this.dots) dot.classList.toggle("lit", Boolean(result.coverage[dimension]));
    const coverageKey = covered.join(",");
    if (this.coverageKey !== undefined && coverageKey !== this.coverageKey && describe.instrument) {
      const names = covered.map((dimension) => spec.text(`ui.guide.${dimension}`)).join(", ");
      if (names) app.announcer.say(spec.text("a11y.coverage", { covered: names }), { replaceKey: "coverage" });
    }
    this.coverageKey = coverageKey;
    const enabled = Boolean(describe.instrument);
    for (const menuButton of this.menuButtons.values()) menuButton.setAttribute("aria-disabled", String(!enabled));

    const key = JSON.stringify([result.hints.map((hint) => [hint.id, hint.text]), describe.checkFailed, app.state.settings.tips]);
    if (key === this.checkKey) return;
    const previous = new Set((this.shownHints ?? []).map((hint) => hint.id));
    this.checkKey = key;
    this.shownHints = result.hints;
    clear(this.checkLine);
    if (describe.checkFailed) {
      const retry = button(app, { label: spec.text("ui.common.tryAgain"), kind: "secondary small", onClick: () => app.polish() });
      append(this.checkLine, h("div", { class: "hint warning" }, icon("error"), h("span", { class: "hint-text", html: spec.html(describe.checkFailed) }), retry));
      return;
    }
    for (const hint of result.hints) {
      const text = h("span", { class: "hint-text" }, hint.text);
      app.tooltips.bindContent(text, () => ({ title: spec.tooltip("tip.describe.balance").title, body: hint.text.replace(/[&<>]/g, "") }));
      const fixes = hint.fixes.map((fix) => {
        const element = button(app, { label: fix.label, kind: "secondary small", onClick: () => app.applyFix(hint, fix) });
        app.tooltips.bind(element, "tip.describe.fix", { "Fix label": fix.label });
        return element;
      });
      const dismiss = iconButton(app, { iconName: "close", tip: "tip.describe.dismiss", className: "small", onClick: () => app.dismissHint(hint.id) });
      append(this.checkLine, h("div", { class: `hint ${hint.level}` }, icon(hint.level === "warning" ? "warning" : "tip"), text, fixes, dismiss));
      if (hint.level === "warning" && !previous.has(hint.id)) app.announcer.say(spec.text("a11y.hint", { hint: hint.text }));
    }
  }

  // --- Menus and popovers ----------------------------------------------------------------------------------------

  openDimensionMenu(dimension, anchor) {
    const app = this.app;
    const spec = app.spec;
    const track = app.state.describe.instrument;
    if (!track) return;
    const phrases = app.content.phrases(track, dimension);
    const name = dimension.charAt(0).toUpperCase() + dimension.slice(1);
    app.popovers.menu({
      anchor: anchor ?? this.menuButtons.get(dimension),
      label: spec.text(`ui.describe.add${name}`),
      search: spec.text("ui.guide.search"),
      width: 260,
      placement: "above",
      items: phrases.map((phrase) => ({
        label: phrase,
        checked: containsPhrase(app.state.describe.text, phrase),
        tooltip: app.content.phraseTips.get(phrase),
        run: () => app.togglePhrase(phrase, dimension),
      })),
    });
  }

  openChipMenu(id, anchor) {
    const app = this.app;
    const chip = app.state.describe.chips.find((entry) => entry.id === id);
    if (!chip) return;
    app.popovers.menu({
      anchor,
      label: chip.phrase,
      width: 240,
      placement: "above",
      items: app.content.alternatives(app.state.describe.instrument, chip).map((phrase) => ({
        label: phrase,
        tooltip: app.content.phraseTips.get(phrase),
        run: () => app.replaceChip(id, phrase),
      })),
    });
  }

  openVariations() {
    const app = this.app;
    const spec = app.spec;
    const describe = app.state.describe;
    if (!describe.instrument) return;
    const variations = app.guidance.variations(describe.instrument, describe.chips);
    app.popovers.open({
      anchor: this.variations,
      label: spec.text("ui.describe.variations"),
      width: 380,
      placement: "above",
      build: (body, close) => {
        append(body, h("div", { class: "popover-title" }, spec.text("ui.describe.variations")));
        if (variations.length === 0) {
          append(body, h("div", { class: "popover-text" }, spec.text("ui.describe.variationsNeedChips")));
          return;
        }
        for (const variation of variations) {
          const option = h("button", { type: "button", class: "variation" },
            variation.phrases.map((entry, index) => [index > 0 ? ", " : "", h("span", { class: entry.changed ? "changed" : "" }, entry.phrase)]));
          option.addEventListener("click", () => {
            close();
            app.useVariation(variation);
          });
          append(body, option);
        }
      },
    });
  }
}
