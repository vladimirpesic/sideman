// Components of §4 shared by the regions: buttons, icon buttons, segmented controls, banners and the progress ring.
// Disabled controls stay focusable and keep their tooltip, which gives the reason (§4).

import { h, icon, clear, append } from "./dom.js";

export function button(app, { label, kind = "secondary", iconName, tip, tipParams, onClick, shortcut, className = "" }) {
  const element = h("button", { type: "button", class: `button ${kind} ${className}`.trim() },
    iconName ? icon(iconName) : null,
    h("span", { class: "button-label" }, label),
    shortcut ? h("span", { class: "button-shortcut" }, shortcut) : null);
  element.addEventListener("click", (event) => {
    if (element.getAttribute("aria-disabled") === "true") {
      event.preventDefault();
      return;
    }
    onClick?.(event);
  });
  if (tip) app.tooltips.bind(element, tip, tipParams ?? {});
  return element;
}

export function setDisabled(app, element, reason, tip, tipParams = {}) {
  const disabled = Boolean(reason);
  element.setAttribute("aria-disabled", disabled ? "true" : "false");
  element.classList.toggle("disabled", disabled);
  if (tip) app.tooltips.bind(element, tip, tipParams, { reason: disabled ? reason : null });
}

export function setLabel(element, text) {
  const label = element.querySelector(".button-label");
  if (label && label.textContent !== text) label.textContent = text;
}

export function iconButton(app, { iconName, tip, tipParams, onClick, className = "", options }) {
  const element = h("button", { type: "button", class: `icon-button ${className}`.trim() }, icon(iconName));
  element.addEventListener("click", (event) => {
    if (element.getAttribute("aria-disabled") === "true") return;
    onClick?.(event);
  });
  if (tip) app.tooltips.bind(element, tip, tipParams ?? {}, options);
  return element;
}

export function textButton(app, { label, tip, tipParams, onClick, accent = true, className = "" }) {
  const element = h("button", { type: "button", class: `text-button ${accent ? "accent" : ""} ${className}`.trim() }, label);
  element.addEventListener("click", (event) => {
    if (element.getAttribute("aria-disabled") === "true") return;
    onClick?.(event);
  });
  if (tip) app.tooltips.bind(element, tip, tipParams ?? {});
  return element;
}

// A segmented control (§4): a radio group with a sliding selection pill; arrow keys move the selection.
export class Segmented {
  constructor(app, { label, options, value, onChange, tip, tipParams, className = "", showLabel = true }) {
    this.app = app;
    this.options = options;
    this.value = value;
    this.onChange = onChange;
    this.pill = h("span", { class: "segment-pill", "aria-hidden": "true" });
    this.buttons = options.map((option) => {
      const element = h("button", { type: "button", role: "radio", class: "segment", "aria-checked": "false", tabindex: "-1" },
        option.label);
      element.addEventListener("click", () => this.choose(option.value, true));
      if (option.tip) app.tooltips.bind(element, option.tip, option.tipParams ?? {});
      return element;
    });
    this.group = h("div", { class: "segments", role: "radiogroup", "aria-label": label }, this.pill, this.buttons);
    this.group.addEventListener("keydown", (event) => {
      if (!["ArrowLeft", "ArrowRight", "Home", "End"].includes(event.key)) return;
      event.preventDefault();
      event.stopPropagation();
      const index = this.options.findIndex((option) => option.value === this.value);
      const last = this.options.length - 1;
      const next = { ArrowLeft: Math.max(0, index - 1), ArrowRight: Math.min(last, index + 1), Home: 0, End: last }[event.key];
      this.choose(this.options[next].value, true);
      this.buttons[next].focus();
    });
    this.labelElement = showLabel ? h("span", { class: "segmented-label" }, label) : null;
    this.element = h("div", { class: `segmented ${className}`.trim() }, this.labelElement, this.group);
    if (tip) app.tooltips.bind(this.group, tip, tipParams ?? {});
    this.set(value);
  }

  choose(value, notify) {
    if (this.disabled) return;
    this.set(value);
    if (notify) this.onChange?.(value);
  }

  set(value) {
    this.value = value;
    this.buttons.forEach((element, index) => {
      const selected = this.options[index].value === value;
      element.setAttribute("aria-checked", String(selected));
      element.tabIndex = selected ? 0 : -1;
      element.classList.toggle("selected", selected);
    });
    requestAnimationFrame(() => this.placePill());
  }

  setLabels(labels) {
    labels.forEach((label, index) => {
      if (this.buttons[index].textContent !== label) this.buttons[index].textContent = label;
    });
    requestAnimationFrame(() => this.placePill());
  }

  placePill() {
    const index = this.options.findIndex((option) => option.value === this.value);
    const target = this.buttons[index];
    if (!target || target.offsetWidth === 0) return;
    this.pill.style.width = `${target.offsetWidth}px`;
    this.pill.style.transform = `translateX(${target.offsetLeft}px)`;
  }

  setDisabled(disabled) {
    this.disabled = disabled;
    this.element.classList.toggle("disabled", disabled);
    this.buttons.forEach((element) => element.setAttribute("aria-disabled", String(disabled)));
  }
}

// A banner (§3.3): icon, what and why, fix buttons and ×. It overlays the top of its region in reserved space.
export function banner(app, { id, params = {}, fixes = [], level = "error", onDismiss }) {
  const close = iconButton(app, { iconName: "close", tip: "tip.panel.close", onClick: onDismiss, className: "small" });
  return h("div", { class: `banner ${level}`, role: "alert" },
    icon(level === "warning" ? "warning" : "error", "banner-icon"),
    h("span", { class: "banner-text", html: app.spec.html(id, params) }),
    h("span", { class: "banner-fixes" }, fixes.filter((fix) => fix.label).map((fix) => {
      const element = h("button", { type: "button", class: "button secondary small" }, fix.label);
      element.addEventListener("click", () => fix.run());
      return element;
    })),
    close);
}

// The progress ring (§4): determinate with a percentage, indeterminate as a sweep.
export function ring(size = 40) {
  const stroke = size > 24 ? 3 : 2;
  const radius = (size - stroke) / 2;
  const circumference = 2 * Math.PI * radius;
  const svg = `<svg viewBox="0 0 ${size} ${size}" width="${size}" height="${size}" aria-hidden="true">
    <circle class="ring-track" cx="${size / 2}" cy="${size / 2}" r="${radius}" stroke-width="${stroke}" fill="none"/>
    <circle class="ring-value" cx="${size / 2}" cy="${size / 2}" r="${radius}" stroke-width="${stroke}" fill="none"
      stroke-dasharray="${circumference}" stroke-dashoffset="${circumference}" transform="rotate(-90 ${size / 2} ${size / 2})"/>
  </svg>`;
  const element = h("span", { class: "ring", html: svg, style: { width: `${size}px`, height: `${size}px` } });
  element.dataset.circumference = String(circumference);
  return element;
}

export function setRing(element, fraction) {
  const value = element.querySelector(".ring-value");
  const circumference = Number(element.dataset.circumference);
  element.classList.toggle("indeterminate", fraction === null);
  value.setAttribute("stroke-dashoffset", String(fraction === null ? circumference * 0.7 : circumference * (1 - fraction)));
}

export function replaceChildren(element, ...children) {
  clear(element);
  for (const child of children.flat()) if (child) append(element, child);
}
