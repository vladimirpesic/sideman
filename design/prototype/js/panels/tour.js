// The first-session tour (§6.16): three coach marks, after the first download and from Show the tour again.

import { h, clear, append } from "../dom.js";
import { rectIn } from "../overlays.js";

export class Tour {
  constructor(app) {
    this.app = app;
    this.cutout = h("div", { class: "coach-cutout" });
    this.bubble = h("div", { class: "coach-bubble glass", role: "dialog", "aria-live": "polite" });
    this.element = h("div", { class: "coach" }, this.cutout, this.bubble);
  }

  mount(layer) {
    append(layer, this.element);
  }

  steps() {
    const reaper = this.app.hasReaper();
    return [
      { regions: ["listen"], copy: reaper ? "ui.tour.listenReaper" : "ui.tour.listen" },
      { regions: ["describe"], copy: "ui.tour.describe" },
      { regions: ["generate", "takes"], copy: reaper ? "ui.tour.generateReaper" : "ui.tour.generate" },
    ];
  }

  start() {
    const app = this.app;
    if (!app.state.settings.tips) return;
    // The tour waits for banners, slide-overs and popovers to close (§5.8).
    const blocked = app.slideOver.isOpen() || app.popovers.isOpen() || app.state.listen.banner || app.state.generate.banner;
    if (blocked) {
      setTimeout(() => this.start(), 1000);
      return;
    }
    app.state.tour = 0;
    app.update();
  }

  next() {
    const app = this.app;
    if (app.state.tour === null) return;
    if (app.state.tour >= this.steps().length - 1) {
      this.finish();
      return;
    }
    app.state.tour += 1;
    app.update();
  }

  skip() {
    this.finish();
  }

  finish() {
    this.app.state.tour = null;
    this.app.state.setup.tourDone = true;
    this.app.update();
  }

  render() {
    const app = this.app;
    const step = app.state.tour;
    this.element.classList.toggle("shown", step !== null);
    if (step === null) {
      this.renderedStep = null;
      return;
    }
    const spec = app.spec;
    const steps = this.steps();
    const current = steps[step];
    const regions = current.regions.map((name) => app.window.querySelector(`.region.${name}`));
    const rects = regions.map((region) => rectIn(app.window, region, app.scale));
    const box = {
      left: Math.min(...rects.map((rect) => rect.left)), top: Math.min(...rects.map((rect) => rect.top)),
      right: Math.max(...rects.map((rect) => rect.right)), bottom: Math.max(...rects.map((rect) => rect.bottom)),
    };
    Object.assign(this.cutout.style, { left: `${box.left + 4}px`, top: `${box.top + 2}px`, width: `${box.right - box.left - 8}px`, height: `${box.bottom - box.top - 4}px` });
    if (this.renderedStep === step) return;
    this.renderedStep = step;
    clear(this.bubble);
    const last = step === steps.length - 1;
    const next = h("button", { type: "button", class: "button primary small" }, spec.text(last ? "ui.tour.done" : "ui.tour.next"));
    app.tooltips.bind(next, "tip.tour.next");
    next.addEventListener("click", () => this.next());
    const skip = h("button", { type: "button", class: "button secondary small" }, spec.text("ui.tour.skip"));
    app.tooltips.bind(skip, "tip.tour.skip");
    skip.addEventListener("click", () => this.skip());
    const dots = h("span", { class: "coach-dots", "aria-hidden": "true" }, steps.map((_, index) => h("span", { class: `coach-dot${index === step ? " current" : ""}` })));
    append(this.bubble, h("p", { class: "coach-text" }, spec.text(current.copy)), h("div", { class: "coach-actions" }, dots, h("span", { class: "spacer" }), last ? null : skip, next));
    const height = app.window.offsetHeight;
    const below = box.bottom + 150 < height;
    const top = below ? box.bottom + 12 : Math.max(8, box.top - 12 - 120);
    Object.assign(this.bubble.style, { top: `${top}px`, left: `${Math.min(Math.max(16, box.left + 96), app.window.offsetWidth - 376)}px` });
    requestAnimationFrame(() => next.focus({ preventScroll: true }));
  }
}
