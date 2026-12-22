// The welcome card (§6.1.1): over the Listen and Describe regions until the user chooses Download or Not now (D10).

import { h, icon, clear, formatSize, append } from "../dom.js";
import { button, textButton } from "../components.js";

export class Welcome {
  constructor(app) {
    this.app = app;
    this.card = h("div", { class: "welcome-card glass", role: "dialog", "aria-modal": "false" });
    this.element = h("div", { class: "welcome-layer" }, this.card);
    this.key = "";
    this.expanded = false;
  }

  render() {
    const app = this.app;
    const { setup } = app.state;
    const shown = setup.welcome;
    this.element.classList.toggle("shown", shown);
    app.window.classList.toggle("welcome-open", shown);
    if (!shown) return;
    const key = JSON.stringify([app.state.env.computer, app.state.env.os, app.state.env.lowSpace, this.expanded, app.downloadSize()]);
    if (key === this.key) return;
    this.key = key;
    this.build();
  }

  build() {
    const app = this.app;
    const spec = app.spec;
    const computer = app.computer();
    const size = app.downloadSize();
    const free = app.freeSpace();
    const enough = free >= size;
    const [processor, graphics] = spec.find(/`\{device\}` is "([^"]+)" or "([^"]+)"/).slice(1);
    const device = computer.device === "gpu" ? graphics.replace("{name}", computer.deviceName) : processor;
    clear(this.card);
    const download = button(app, { label: spec.text("ui.welcome.download", { size: formatSize(size) }), kind: "primary", iconName: "download",
      onClick: () => app.startDownload() });
    app.tooltips.bind(download, "tip.welcome.download", {}, {
      reason: enough ? null : spec.text("ui.welcome.notEnoughSpace", { free: formatSize(free), needed: formatSize(size) }),
    });
    download.setAttribute("aria-disabled", String(!enough));
    download.classList.toggle("disabled", !enough);
    const later = button(app, { label: spec.text("ui.welcome.notNow"), kind: "secondary", tip: "tip.welcome.notNow", onClick: () => app.postponeDownload() });
    const toggle = h("button", { type: "button", class: "text-button included-toggle", "aria-expanded": String(this.expanded) },
      spec.text("ui.welcome.included"), icon(this.expanded ? "chevronUp" : "chevronDown"));
    app.tooltips.bind(toggle, "tip.welcome.included");
    toggle.addEventListener("click", () => {
      this.expanded = !this.expanded;
      this.key = "";
      app.update();
    });
    const sketch = app.set(computer.sketch);
    const details = this.expanded ? h("div", { class: "included" },
      app.tierSets().map((set) => h("div", { class: "included-row numeric" }, spec.textWithoutNote("ui.welcome.componentRow", { component: set.name, size: formatSize(set.size) }))),
      h("div", { class: "included-note secondary" }, spec.text("ui.welcome.sketchLater", { size: formatSize(sketch.size) }))) : null;
    const openFolder = textButton(app, { label: spec.actions("ui.welcome.notEnoughSpace")[0], onClick: () => app.logHostAction(`Open folder ${app.modelsFolder()}`) });
    append(this.card,
      h("h2", { class: "welcome-title" }, spec.text("ui.welcome.title")),
      h("p", { class: "welcome-body" }, spec.text("ui.welcome.body")),
      h("p", { class: "welcome-line strong" }, spec.text("ui.welcome.downloadNeeded")),
      h("p", { class: "welcome-line" }, spec.text("ui.welcome.tier", { device, quality: app.qualityLabel(computer.quality) })),
      h("p", { class: "welcome-line numeric" }, spec.text("ui.welcome.sizeAndFolder", { size: formatSize(size), path: app.modelsFolder() })),
      enough
        ? h("p", { class: "welcome-line secondary numeric" }, spec.text("ui.welcome.freeSpace", { free: formatSize(free) }))
        : h("p", { class: "welcome-line warning-text" }, icon("warning"),
          h("span", {}, spec.text("ui.welcome.notEnoughSpace", { free: formatSize(free), needed: formatSize(size) })), openFolder),
      computer.lowMemory ? h("p", { class: "welcome-line warning-text" }, icon("warning"),
        h("span", {}, spec.text("ui.welcome.lowMemory", { memory: `${computer.memoryGb} GB` }))) : null,
      toggle, details,
      h("p", { class: "welcome-line secondary" }, spec.text("ui.welcome.keepWorking")),
      h("div", { class: "welcome-actions" }, download, later));
  }
}
