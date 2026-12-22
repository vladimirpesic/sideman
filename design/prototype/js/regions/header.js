// Header (§3.2): the mark and name, the engine status chip (§5.1) and Settings.

import { h, append } from "../dom.js";
import { iconButton } from "../components.js";

export class Header {
  constructor(app) {
    this.app = app;
    const spec = app.spec;
    this.dot = h("span", { class: "status-dot" });
    this.label = h("span", { class: "status-label" });
    this.chip = h("button", { type: "button", class: "engine-chip" }, this.dot, this.label);
    this.chip.addEventListener("click", () => this.onChip());
    app.tooltips.bind(this.chip, "tip.header.engine");
    this.settings = iconButton(app, { iconName: "settings", tip: "tip.header.settings", onClick: (event) => app.openSettings(event.currentTarget) });
    const mark = h("span", {
      class: "mark",
      "aria-hidden": "true",
      html: '<svg viewBox="0 0 20 20" width="20" height="20"><rect width="20" height="20" rx="6" class="mark-tile"/>'
        + '<path d="M6 12.5v-5M10 15V5M14 12.5v-5" class="mark-bars"/></svg>',
    });
    this.element = h("header", { class: "region header" },
      h("div", { class: "brand" }, mark, h("span", { class: "brand-name" }, spec.text("ui.app.name"))),
      h("div", { class: "header-actions" }, this.chip, this.settings));
  }

  status() {
    const { engine, setup } = this.app.state;
    const spec = this.app.spec;
    const download = setup.download;
    switch (engine.status) {
      case "notStarted": return { id: "notStarted", text: spec.text("ui.engine.notStarted"), dot: "grey" };
      case "starting": return { id: "starting", text: spec.text("ui.engine.starting"), dot: "grey pulsing" };
      case "restarting": return { id: "restarting", text: spec.text("ui.engine.restarting"), dot: "grey pulsing" };
      case "ready": return { id: "ready", text: spec.text("ui.engine.readyOn", { device: this.app.deviceLabel() }), dot: "green" };
      case "downloading": {
        const percent = download ? `${Math.floor((download.done / download.total) * 100)} %` : "";
        return download?.state === "downloading" || download?.state === "checking"
          ? { id: "downloading", text: spec.text("ui.engine.downloading", { percent }), dot: "accent" }
          : { id: "filesNeeded", text: spec.text("ui.engine.filesNeeded"), dot: "amber" };
      }
      case "filesNeeded": return { id: "filesNeeded", text: spec.text("ui.engine.filesNeeded"), dot: "amber" };
      default: return { id: "stopped", text: spec.text("ui.engine.stopped"), dot: "red" };
    }
  }

  onChip() {
    const status = this.status();
    if (status.id === "filesNeeded" || status.id === "downloading") {
      this.app.openSettings(this.chip, "engine");
      return;
    }
    this.openPopover();
  }

  openPopover() {
    const app = this.app;
    const spec = app.spec;
    app.popovers.open({
      anchor: this.chip,
      label: spec.text("ui.engine.statusTitle"),
      width: 300,
      build: (body, close) => {
        const { engine } = app.state;
        const statusText = {
          ready: spec.text("ui.engine.ready"),
          starting: spec.text("ui.engine.starting"),
          restarting: spec.text("ui.engine.restarting"),
          notStarted: spec.text("ui.engine.notStarted"),
          stopped: spec.text("ui.engine.stopped"),
        }[engine.status] ?? spec.text("ui.engine.ready");
        const computer = app.computer();
        const device = spec.text(computer.device === "gpu" ? "ui.engine.runsOnGpu" : "ui.engine.runsOnCpu", { name: computer.deviceName });
        const restart = h("button", { type: "button", class: "button secondary small" }, spec.text("ui.engine.restart"));
        app.tooltips.bind(restart, "tip.engine.restart");
        restart.addEventListener("click", () => {
          close();
          app.restartEngine();
        });
        const settings = h("button", { type: "button", class: "text-button accent" }, spec.text("ui.engine.openSettings"));
        app.tooltips.bind(settings, "tip.engine.settings");
        settings.addEventListener("click", () => {
          close();
          app.openSettings(this.chip, "engine");
        });
        append(body,
          h("div", { class: "popover-title" }, spec.text("ui.engine.statusTitle")),
          h("div", { class: "engine-status-line" }, h("span", { class: `status-dot ${this.status().dot}` }), statusText),
          h("div", { class: "popover-text secondary" }, device),
          engine.error ? h("div", { class: "popover-text error-text", html: spec.html(engine.error) }) : null,
          h("div", { class: "popover-actions" }, restart, settings),
        );
      },
    });
  }

  render() {
    const status = this.status();
    if (this.label.textContent !== status.text) this.label.textContent = status.text;
    this.dot.className = `status-dot ${status.dot}`;
    this.chip.dataset.status = status.id;
  }
}
