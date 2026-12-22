// Settings (§6.13): a slide-over with the sections Sound engine, Performance, Notes, Takes, Appearance, Help, About.

import { h, icon, formatSize, append } from "../dom.js";
import { button, textButton, Segmented } from "../components.js";

// Before the first release tag the version is 0.0.0 with a "-dev" pre-release (cmake/Product.cmake).
const VERSION = "0.0.0-dev";

function toggle(app, { labelId, tip, value, onChange, note, badge }) {
  const element = h("button", { type: "button", class: "switch", role: "switch", "aria-checked": String(value) }, h("span", { class: "switch-thumb" }));
  element.addEventListener("click", () => onChange(!value));
  const row = h("div", { class: "setting-row" },
    h("span", { class: "setting-label" }, app.spec.text(labelId), badge ? h("span", { class: "badge" }, badge) : null),
    element);
  app.tooltips.bind(element, tip);
  app.tooltips.bind(row.querySelector(".setting-label"), tip);
  return note ? [row, h("p", { class: "setting-note secondary" }, note)] : row;
}

function choice(app, { labelId, tip, options, value, onChange }) {
  const current = options.find((option) => option.value === value) ?? options[0];
  const element = h("button", { type: "button", class: "option-button wide" }, h("span", { class: "option-value" }, current.label), icon("chevronDown"));
  element.addEventListener("click", () => {
    app.popovers.menu({
      anchor: element,
      label: app.spec.text(labelId),
      width: 280,
      items: options.map((option) => ({ label: option.label, checked: option.value === value, run: () => onChange(option.value) })),
    });
  });
  app.tooltips.bind(element, tip);
  return h("div", { class: "setting-row" }, h("span", { class: "setting-label" }, app.spec.text(labelId)), element);
}

function segmented(app, { labelId, tip, options, value, onChange }) {
  const control = new Segmented(app, { label: app.spec.text(labelId), options, value, tip, showLabel: false, className: "small", onChange });
  return h("div", { class: "setting-row" }, h("span", { class: "setting-label" }, app.spec.text(labelId)), control.element);
}

export function openSettings(app, opener, focusSection) {
  const spec = app.spec;
  app.slideOver.open("settings", spec.text("ui.settings.title"), (body) => build(app, body), opener);
  if (focusSection) {
    requestAnimationFrame(() => body().querySelector(`[data-section="${focusSection}"]`)?.scrollIntoView({ block: "start" }));
  }
  function body() {
    return app.layer.querySelector(".slide-over .slide-body");
  }
}

function build(app, body) {
  const spec = app.spec;
  const { settings, setup } = app.state;
  const rebuild = () => {
    app.slideOver.rebuild();
    app.update();
  };
  const set = (key, value) => {
    settings[key] = value;
    rebuild();
  };
  const section = (id, labelId, tip, ...children) => {
    const heading = h("h3", { class: "section-heading", tabindex: tip ? "0" : null }, spec.text(labelId));
    if (tip) app.tooltips.bind(heading, tip);
    return h("section", { class: "settings-section", "data-section": id }, heading, children);
  };

  // Sound engine
  const computer = app.computer();
  const sets = [...app.tierSets(), app.set(computer.sketch)];
  const statusText = (state) => ({
    ready: spec.text("ui.settings.statusReady"),
    missing: spec.text("ui.settings.statusMissing"),
    damaged: spec.text("ui.settings.statusDamaged"),
    checking: spec.text("ui.settings.statusChecking"),
    paused: spec.text("ui.settings.statusPaused"),
  })[state] ?? spec.text("ui.settings.statusMissing");
  const download = setup.download;
  const rows = sets.map((entry) => {
    let state = setup.components[entry.id] ?? "missing";
    let status = statusText(state);
    if (download && state === "missing" && entry.id !== computer.sketch) {
      const percent = `${Math.floor((download.done / download.total) * 100)} %`;
      if (download.state === "downloading") status = spec.text("ui.settings.statusDownloading", { percent });
      if (download.state === "paused") status = spec.text("ui.settings.statusPaused");
      if (download.state === "checking") status = spec.text("ui.settings.statusChecking");
      state = "busy";
    }
    let action = null;
    if (state === "missing") {
      action = button(app, { label: spec.text("ui.settings.componentDownload", { size: formatSize(entry.size) }), kind: "secondary small",
        tip: "tip.settings.download", tipParams: { component: entry.name, size: formatSize(entry.size) }, onClick: () => {
          if (entry.id === computer.sketch) setup.sketch = true;
          setup.components[entry.id] = "ready";
          rebuild();
        } });
    } else if (state === "damaged") {
      action = button(app, { label: spec.text("ui.settings.componentRepair"), kind: "secondary small", tip: "tip.settings.repair", tipParams: { component: entry.name },
        onClick: () => {
          setup.components[entry.id] = "ready";
          rebuild();
        } });
    } else if (state === "ready") {
      action = button(app, { label: spec.text("ui.settings.componentDelete"), kind: "secondary small", tip: "tip.settings.delete",
        tipParams: { component: entry.name, size: formatSize(entry.size) }, onClick: (event) => confirmDelete(app, event.currentTarget, entry, rebuild) });
    }
    return h("div", { class: "component-row" }, h("span", { class: "numeric" }, `${entry.name} · ${formatSize(entry.size)} · ${status}`), action);
  });
  const total = sets.filter((entry) => setup.components[entry.id] === "ready").reduce((sum, entry) => sum + entry.size, 0);
  const folderLabel = spec.text("ui.settings.folder", { path: app.modelsFolder() });
  const show = textButton(app, { label: spec.actions("ui.settings.folder")[0], tip: "tip.settings.showFolder", onClick: () => app.logHostAction(`Show ${app.modelsFolder()}`) });

  append(body, section("engine", "ui.settings.sectionEngine", "tip.settings.engine",
    h("div", { class: "setting-folder" }, h("span", { class: "selectable numeric" }, folderLabel), show),
    rows,
    h("div", { class: "setting-total secondary numeric" }, spec.text("ui.settings.total", { size: formatSize(total) }))));

  // Performance
  const deviceOptions = [{ value: "auto", label: spec.text("ui.settings.deviceAuto") }, { value: "cpu", label: spec.text("ui.settings.deviceCpu") }];
  if (computer.device === "gpu") deviceOptions.push({ value: "gpu", label: computer.deviceName });
  else deviceOptions.push({ value: "integrated", label: spec.text("ui.settings.deviceIntegrated", { name: "Intel UHD Graphics" }) });
  const qualityOptions = [
    { value: null, label: spec.text("ui.settings.qualityRecommended", { quality: app.qualityLabel(computer.quality) }) },
    ...["draft", "good", "best"].map((value) => ({ value, label: app.qualityLabel(value) })),
  ];
  const memoryAuto = settings.memory === "auto";
  const memory = h("input", { type: "range", min: "4", max: String(computer.memoryGb), step: "1", class: "memory-slider" });
  memory.value = memoryAuto ? String(Math.round(computer.memoryGb / 2)) : String(settings.memory);
  memory.disabled = memoryAuto;
  const memoryValue = h("span", { class: "numeric secondary" }, memoryAuto ? spec.text("ui.settings.memoryAuto") : `${settings.memory} GB`);
  memory.addEventListener("input", () => {
    settings.memory = Number(memory.value);
    memoryValue.textContent = `${settings.memory} GB`;
  });
  const autoBox = h("input", { type: "checkbox" });
  autoBox.checked = memoryAuto;
  autoBox.addEventListener("change", () => set("memory", autoBox.checked ? "auto" : Math.round(computer.memoryGb / 2)));
  const memoryRow = h("div", { class: "setting-row column" },
    h("span", { class: "setting-label" }, spec.text("ui.settings.memory")),
    h("div", { class: "memory-controls" }, h("label", { class: "check-label" }, autoBox, spec.text("ui.settings.memoryAuto")), memory, memoryValue));
  app.tooltips.bind(memoryRow.querySelector(".setting-label"), "tip.settings.memory");
  append(body, section("performance", "ui.settings.sectionPerformance", null,
    choice(app, { labelId: "ui.settings.device", tip: "tip.settings.device", options: deviceOptions, value: settings.device, onChange: (value) => set("device", value) }),
    choice(app, { labelId: "ui.settings.defaultQuality", tip: "tip.settings.defaultQuality", options: qualityOptions, value: settings.defaultQuality,
      onChange: (value) => set("defaultQuality", value) }),
    memoryRow));

  // Notes
  append(body, section("notes", "ui.settings.sectionNotes", null,
    toggle(app, { labelId: "ui.settings.notesAuto", tip: "tip.settings.notesAuto", value: settings.notesAuto, onChange: (value) => set("notesAuto", value) }),
    segmented(app, { labelId: "ui.settings.midiTiming", tip: "tip.settings.midiTiming", value: settings.midiTiming,
      options: [{ value: "asPlayed", label: spec.text("ui.settings.asPlayed") }, { value: "quantised", label: spec.text("ui.settings.quantised") }],
      onChange: (value) => set("midiTiming", value) }),
    toggle(app, { labelId: "ui.settings.pitchBends", tip: "tip.settings.pitchBends", value: settings.pitchBends, onChange: (value) => set("pitchBends", value) })));

  // Takes
  const takesBytes = app.state.takes.reduce((sum, take) => sum + take.duration * 48000 * 2 * 3, 0);
  append(body, section("takes", "ui.settings.sectionTakes", null,
    toggle(app, { labelId: "ui.settings.autoSelect", tip: "tip.settings.autoSelect", value: settings.autoSelect, onChange: (value) => set("autoSelect", value) }),
    toggle(app, { labelId: "ui.settings.embed", tip: "tip.settings.embed", value: settings.embed, badge: spec.text("ui.settings.thisProject"),
      onChange: (value) => set("embed", value),
      note: settings.embed && takesBytes > 50e6 ? spec.text("ui.settings.embedWarning", { size: formatSize(takesBytes) }) : null })));

  // Appearance
  append(body, section("appearance", "ui.settings.sectionAppearance", null,
    segmented(app, { labelId: "ui.settings.theme", tip: "tip.settings.theme", value: settings.theme,
      options: [{ value: "dark", label: spec.text("ui.settings.dark") }, { value: "light", label: spec.text("ui.settings.light") }, { value: "system", label: spec.text("ui.settings.matchSystem") }],
      onChange: (value) => set("theme", value) }),
    segmented(app, { labelId: "ui.settings.reduceMotion", tip: "tip.settings.reduceMotion", value: settings.reduceMotion,
      options: [{ value: "system", label: spec.text("ui.settings.matchSystem") }, { value: "on", label: spec.text("ui.settings.on") }, { value: "off", label: spec.text("ui.settings.off") }],
      onChange: (value) => set("reduceMotion", value) })));

  // Help
  const guide = button(app, { label: spec.text("ui.settings.guide"), kind: "secondary small", tip: "tip.settings.guide", onClick: (event) => app.openGuide(event.currentTarget) });
  const tour = button(app, { label: spec.text("ui.settings.tour"), kind: "secondary small", tip: "tip.settings.tour", onClick: () => {
    app.pendingTour = true;
    app.slideOver.close();
  } });
  const userGuide = button(app, { label: spec.text("ui.settings.userGuide"), kind: "secondary small", iconName: "userGuide", tip: "tip.settings.userGuide",
    onClick: () => app.logHostAction("Open the user guide installed with Sideman in the system's viewer") });
  append(body, section("help", "ui.settings.sectionHelp", null,
    toggle(app, { labelId: "ui.settings.tips", tip: "tip.settings.tips", value: settings.tips, onChange: (value) => set("tips", value) }),
    h("div", { class: "setting-buttons" }, guide, tour, userGuide)));

  // About
  const licences = button(app, { label: spec.text("ui.settings.licences"), kind: "secondary small", iconName: "licences", tip: "tip.settings.licences",
    onClick: () => app.logHostAction("Open THIRD_PARTY_NOTICES.md in the system's text viewer") });
  const diagnostics = button(app, { label: spec.text("ui.settings.diagnostics"), kind: "secondary small", iconName: "diagnostics", tip: "tip.settings.diagnostics",
    onClick: () => app.copyDiagnostics() });
  append(body, section("about", "ui.settings.sectionAbout", null,
    h("div", { class: "setting-row" }, h("span", { class: "setting-label numeric" }, spec.text("ui.settings.version", { version: VERSION }))),
    h("div", { class: "setting-buttons" }, licences, diagnostics),
    toggle(app, { labelId: "ui.settings.verbose", tip: "tip.settings.verbose", value: settings.verbose, onChange: (value) => set("verbose", value),
      note: spec.text("ui.settings.verboseNote") })));
}

function confirmDelete(app, anchor, entry, rebuild) {
  const spec = app.spec;
  const [deleteLabel, cancelLabel] = spec.actions("ui.settings.deleteConfirm");
  app.popovers.open({
    anchor,
    label: spec.text("ui.settings.deleteConfirm", { component: entry.name, size: formatSize(entry.size) }),
    width: 300,
    build: (body, close) => {
      const confirm = button(app, { label: deleteLabel, kind: "primary small danger", onClick: () => {
        close();
        app.state.setup.components[entry.id] = "missing";
        if (entry.id === app.computer().sketch) app.state.setup.sketch = false;
        else app.state.engine = { status: "filesNeeded", error: null };
        app.toasts.show({ text: spec.text("msg.settings.componentDeleted", { component: entry.name, size: formatSize(entry.size) }) });
        rebuild();
      } });
      const cancel = button(app, { label: cancelLabel, kind: "secondary small", onClick: () => close() });
      append(body, h("div", { class: "popover-text" }, spec.text("ui.settings.deleteConfirm", { component: entry.name, size: formatSize(entry.size) })),
        h("div", { class: "popover-actions" }, confirm, cancel));
    },
  });
}
