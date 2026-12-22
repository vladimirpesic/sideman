// Generate region (§3.2, §5.5, §6.8, §7.7): Quality, Takes, Length without a song, More options, Generate, and the
// progress ring with the phase list while Sideman writes the part.

import { h, icon, clear, formatTime, formatSize, append } from "../dom.js";
import { button, setDisabled, setLabel, Segmented, textButton, banner, ring, setRing } from "../components.js";

export class Generate {
  constructor(app) {
    this.app = app;
    const spec = app.spec;
    this.quality = new Segmented(app, {
      label: spec.text("ui.generate.quality"),
      options: ["draft", "good", "best"].map((value) => ({ value, label: spec.text(`ui.generate.${value}`) })),
      value: app.state.generate.quality,
      tip: "tip.generate.quality",
      tipParams: () => ({ eta: this.etaPerTake() ?? "–" }),
      onChange: (value) => {
        app.state.generate.quality = value;
        app.update();
      },
    });
    this.line = h("div", { class: "generate-line" });
    this.takes = new Segmented(app, {
      label: spec.text("ui.generate.takes"),
      options: [1, 2, 3].map((value) => ({ value, label: String(value) })),
      value: app.state.generate.takes,
      tip: "tip.generate.takes",
      onChange: (value) => {
        app.state.generate.takes = value;
        app.update();
      },
    });
    const { choices } = app.lengthChoices();
    this.length = new Segmented(app, {
      label: spec.text("ui.generate.length"),
      options: choices.map((value) => ({ value, label: value })),
      value: app.lengthChoices().fallback,
      tip: "tip.generate.length",
      className: "length",
      onChange: (value) => {
        app.state.generate.length = value;
        app.update();
      },
    });
    this.lengthLabel = h("span", { class: "length-label" });
    this.moreToggle = h("button", { type: "button", class: "text-button more-toggle", "aria-expanded": "false" },
      icon("moreOptions"), h("span", {}, spec.text("ui.generate.moreOptions")), icon("chevronDown", "chevron"));
    this.moreToggle.addEventListener("click", () => this.openOptionsPopover());
    app.tooltips.bind(this.moreToggle, "tip.generate.moreOptions");
    this.button = button(app, { label: spec.text("ui.generate.generate"), kind: "primary generate-button", shortcut: spec.osText("Ctrl/Cmd+Enter"),
      onClick: () => app.generate(this.button) });
    this.controls = h("div", { class: "generate-controls" },
      this.quality.element, this.takes.element, this.length.element, this.lengthLabel, this.moreToggle, this.button, this.line);

    this.ring = ring(40);
    this.percent = h("span", { class: "ring-percent numeric" });
    this.phases = h("ol", { class: "phase-list" });
    this.takeOf = h("span", { class: "take-of numeric" });
    this.left = h("span", { class: "eta-left numeric" });
    this.cancel = button(app, { label: spec.text("ui.common.cancel"), kind: "secondary", tip: "tip.generate.cancel", onClick: () => app.cancelJob() });
    this.progress = h("div", { class: "progress-area", role: "group", "aria-label": spec.text("ui.generate.generate") },
      h("span", { class: "ring-wrap", tabindex: "0" }, this.ring, this.percent), this.phases,
      h("span", { class: "spacer" }), h("div", { class: "progress-side" }, this.takeOf, this.left), this.cancel);
    app.tooltips.bind(this.progress.querySelector(".ring-wrap"), "tip.generate.cancel");

    this.bannerSlot = h("div", { class: "banner-slot" });
    this.body = h("div", { class: "region-body" }, h("div", { class: "generate-stage" }, this.controls, this.progress), this.bannerSlot);
    this.element = h("section", { class: "region generate", "aria-label": spec.text("ui.step.generate") },
      h("div", { class: "gutter" }, h("h2", { class: "step-heading" }, spec.text("ui.step.generate"))), this.body);
    this.bannerKey = "";
  }

  // More options (§6.8, §7.7, D23): a popover above its toggle, one segmented control per line.
  openOptionsPopover() {
    const app = this.app;
    const spec = app.spec;
    const generate = app.state.generate;
    app.popovers.open({
      anchor: this.moreToggle,
      label: spec.text("ui.generate.moreOptions"),
      width: 420,
      placement: "above",
      className: "options-popover",
      onClose: () => {
        this.optionsInPopover = false;
        app.update();
      },
      build: (body) => {
        this.optionsInPopover = true;
        const keepLabel = () => (generate.keepSeed ? spec.text("ui.options.keepSeed", { seed: generate.keepSeed }) : spec.text("ui.options.keep"));
        const segmented = (key, labelId, values, tip) => new Segmented(app, {
          label: spec.text(labelId),
          options: values.map(([value, id]) => ({ value, label: id ? spec.text(id) : keepLabel() })),
          value: generate[key],
          tip,
          showLabel: false,
          className: "small",
          onChange: (value) => {
            generate[key] = value;
            if (key === "performance" && value === "keep" && !generate.keepSeed) {
              const take = app.selectedTake() ?? app.state.takes[0];
              generate.keepSeed = take ? take.seed : Math.floor(10000 + Math.random() * 89999);
              performance.setLabels([spec.text("ui.options.newEachTime"), keepLabel()]);
            }
            app.update();
          },
        });
        const follow = segmented("follow", "ui.options.follow", [["loose", "ui.options.loose"], ["balanced", "ui.options.balanced"], ["strict", "ui.options.strict"]], "tip.generate.follow");
        const variation = segmented("variation", "ui.options.variation", [["steady", "ui.options.steady"], ["balanced", "ui.options.balanced"], ["adventurous", "ui.options.adventurous"]], "tip.generate.variation");
        const performance = segmented("performance", "ui.options.performance", [["new", "ui.options.newEachTime"], ["keep", null]], "tip.generate.performance");
        const example = /placeholder "([^"]+)"/.exec(spec.table("7.7").rows.find((row) => row[0] === "Avoid")[1])[1];
        const avoid = h("input", { type: "text", class: "avoid-field", maxlength: "100", placeholder: example });
        avoid.value = generate.avoid;
        avoid.addEventListener("input", () => {
          generate.avoid = avoid.value;
        });
        app.tooltips.bind(avoid, "tip.generate.avoid");
        const reset = textButton(app, { label: spec.text("ui.options.reset"), tip: "tip.generate.reset", onClick: () => {
          Object.assign(generate, { follow: "balanced", variation: "balanced", performance: "new", keepSeed: null, avoid: "" });
          follow.set("balanced");
          variation.set("balanced");
          performance.set("new");
          performance.setLabels([spec.text("ui.options.newEachTime"), keepLabel()]);
          avoid.value = "";
          app.update();
        } });
        const row = (labelId, control) => h("div", { class: "option-row" }, h("span", { class: "option-label" }, spec.text(labelId)), control);
        const conditional = app.state.env.conditional;
        append(body, h("div", { class: "popover-title" }, spec.text("ui.generate.moreOptions")),
          conditional ? row("ui.options.follow", follow.element) : null,
          conditional ? row("ui.options.variation", variation.element) : null,
          row("ui.options.performance", performance.element),
          conditional ? row("ui.options.avoid", avoid) : null,
          h("div", { class: "popover-actions" }, reset));
      },
    });
  }

  etaPerTake() {
    const app = this.app;
    if (!app.state.setup.measured) return null;
    return app.listen.eta(app.computer().perTake[app.state.generate.quality]);
  }

  askSketch(anchor) {
    const app = this.app;
    const spec = app.spec;
    const sketch = app.set(app.computer().sketch);
    app.popovers.open({
      anchor: anchor ?? this.button,
      label: spec.text("ui.generate.downloadAndGenerate"),
      width: 320,
      placement: "above",
      build: (body, close) => {
        const go = button(app, { label: spec.text("ui.generate.downloadAndGenerate"), kind: "primary small", tip: "tip.generate.downloadAndGenerate",
          tipParams: { size: formatSize(sketch.size) }, onClick: () => {
            close();
            app.downloadSketchAndGenerate();
          } });
        const cancel = button(app, { label: spec.text("ui.common.cancel"), kind: "secondary small", onClick: () => close() });
        append(body, h("div", { class: "popover-text" }, spec.text("ui.generate.sketchNeeded", { size: formatSize(sketch.size) })),
          h("div", { class: "popover-actions" }, go, cancel));
      },
    });
  }

  render() {
    const app = this.app;
    const spec = app.spec;
    const { generate, song } = app.state;
    this.quality.set(generate.quality);
    this.takes.set(generate.takes);

    // Without a song: the loop or time selection gives the length, else the Length choice (D7).
    const noSong = !song;
    const range = noSong ? app.noSongLength() : null;
    this.length.element.hidden = !noSong || Boolean(range);
    this.length.set(generate.length ?? app.lengthChoices().fallback);
    this.lengthLabel.hidden = !range;
    if (range) {
      const first = app.daw.barAt(range.start);
      const last = app.daw.barAt(range.end - 0.001);
      this.lengthLabel.textContent = spec.text(range.kind === "selection" ? "ui.generate.lengthFromSelection" : "ui.generate.lengthFromLoop",
        { length: formatTime(range.end - range.start), first, last });
    }

    const reason = app.generateReason();
    const eta = this.etaPerTake();
    this.line.classList.toggle("reason", Boolean(reason));
    this.line.textContent = reason ? spec.text(reason)
      : noSong ? spec.text("ui.generate.noSong")
        : eta ? spec.text("msg.generate.etaPerTake", { eta }) : spec.text("msg.generate.etaUnknown");
    setDisabled(app, this.button, reason ? spec.text(reason) : null, "tip.generate.generate");

    this.moreToggle.setAttribute("aria-expanded", String(Boolean(this.optionsInPopover)));
    this.moreToggle.classList.toggle("open", Boolean(this.optionsInPopover));

    // Below 900 px, or whenever the row would not fit, Quality, Takes and Length show their segments without labels (§3.4).
    const labels = [this.quality.labelElement, this.takes.labelElement, this.length.labelElement];
    labels.forEach((label) => { label.hidden = false; });
    const narrow = app.window.dataset.width === "narrow";
    if (narrow || this.controls.scrollWidth > this.controls.clientWidth + 1) labels.forEach((label) => { label.hidden = true; });

    const status = app.jobStatus();
    this.element.classList.toggle("busy", Boolean(status));
    if (status) this.renderProgress(status);

    const state = generate.banner;
    const key = state ? `${state.id}:${JSON.stringify(state.params)}` : "";
    if (key !== this.bannerKey) {
      this.bannerKey = key;
      clear(this.bannerSlot);
      if (state) {
        append(this.bannerSlot, banner(app, { ...state, onDismiss: () => {
          generate.banner = null;
          app.update();
        } }));
      }
    }
  }

  renderProgress(status) {
    const app = this.app;
    const spec = app.spec;
    const job = app.state.generate.job;
    const instrument = app.content.instrument(job.request.instrument);
    const params = { part: instrument.part, instrument: instrument.name.toLowerCase() };
    setRing(this.ring, job.cancelling ? null : status.percent / 100);
    this.percent.textContent = job.cancelling ? "" : `${status.percent} %`;
    const index = status.phases.indexOf(status.phase);
    const from = Math.max(0, Math.min(index - 1, status.phases.length - 3));
    const visible = status.phases.slice(from, from + 3);
    const key = `${job.cancelling}:${status.phase}:${status.take}:${visible.join()}`;
    if (key !== this.phaseKey) {
      if (this.phaseKey && !job.cancelling && status.phase !== this.lastPhase) {
        app.announcer.say(spec.text(`phase.${status.phase}`, params), { replaceKey: "phase" });
      }
      this.lastPhase = status.phase;
      this.phaseKey = key;
      clear(this.phases);
      if (job.cancelling) {
        append(this.phases, h("li", { class: "phase current" }, spec.text("ui.generate.stopping")));
      } else {
        for (const phase of visible) {
          const position = status.phases.indexOf(phase);
          const state = position < index ? "done" : position === index ? "current" : "upcoming";
          // The current phase animates its own ellipsis in place of the copy's "…".
          const copy = spec.text(`phase.${phase}`, params);
          const text = state === "current" ? copy.replace(/…$/, "") : copy;
          append(this.phases, h("li", { class: `phase ${state}` }, state === "done" ? icon("check") : h("span", { class: "phase-bullet" }),
            h("span", {}, text)));
        }
      }
    }
    this.takeOf.textContent = spec.text("ui.generate.takeOf", { n: status.take, count: job.count });
    this.left.textContent = spec.text("ui.generate.etaLeft", { eta: app.listen.eta(status.left) });
    setLabel(this.cancel, spec.text("ui.common.cancel"));
    this.cancel.setAttribute("aria-disabled", String(job.cancelling));
  }
}
