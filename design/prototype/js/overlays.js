// Overlays of §3.3: tooltips, popovers and menus, toasts, slide-overs, and the screen-reader announcer (§9.5).
// All of them live in the plugin window's overlay layer and use the motion values of design/tokens.json.

import { h, icon, clear, append } from "./dom.js";

// Position of an element relative to the plugin window, in the window's own (unscaled) pixels.
export function rectIn(window, element, scale) {
  const outer = window.getBoundingClientRect();
  const inner = element.getBoundingClientRect();
  return {
    left: (inner.left - outer.left) / scale,
    top: (inner.top - outer.top) / scale,
    width: inner.width / scale,
    height: inner.height / scale,
    right: (inner.right - outer.left) / scale,
    bottom: (inner.bottom - outer.top) / scale,
  };
}

// --- Tooltips (§8) -----------------------------------------------------------------------------------------------

export class Tooltips {
  constructor(app) {
    this.app = app;
    this.providers = new WeakMap();
    this.element = h("div", { class: "tooltip glass", role: "tooltip", "aria-hidden": "true" });
    this.target = null;
    this.timer = 0;
    this.lastHidden = -Infinity;
    this.suppressed = false;
  }

  mount(layer, root) {
    append(layer, this.element);
    root.addEventListener("pointerover", (event) => this.onEnter(event.target, false));
    root.addEventListener("pointerout", (event) => {
      const target = this.find(event.target);
      if (target && !target.contains(event.relatedTarget)) this.leave(target);
    });
    root.addEventListener("focusin", (event) => {
      if (event.target.matches(":focus-visible")) this.onEnter(event.target, true);
    });
    root.addEventListener("focusout", (event) => {
      const target = this.find(event.target);
      if (target) this.leave(target);
    });
    root.addEventListener("pointerdown", () => this.hide());
    root.addEventListener("keydown", (event) => {
      if (event.target.matches("textarea, input[type=text], input[type=search]") && event.key.length === 1) this.hide();
    });
  }

  // Binds a catalogue entry (§8) to a control: tooltip, accessible name and description (§11).
  bind(element, id, params = {}, options = {}) {
    const provider = () => {
      const content = this.app.spec.tooltip(id, typeof params === "function" ? params() : params);
      const reason = typeof options.reason === "function" ? options.reason() : options.reason;
      const extra = typeof options.extra === "function" ? options.extra() : options.extra;
      return { ...content, reason, extra, warning: options.warning?.() ?? false };
    };
    this.providers.set(element, provider);
    element.dataset.tipped = "";
    const content = provider();
    element.setAttribute("aria-label", content.title);
    const description = [content.body, content.reason, this.app.state.settings.tips ? content.tip : ""]
      .filter(Boolean)
      .join(" ")
      .replace(/<[^>]+>/g, "");
    if (description) element.setAttribute("aria-description", description);
    else element.removeAttribute("aria-description");
    if (this.target === element && this.element.classList.contains("shown")) this.render(provider());
    return element;
  }

  // A tooltip with free content (the check line's truncated hints, chips of the song card).
  bindContent(element, provider) {
    this.providers.set(element, provider);
    element.dataset.tipped = "";
    return element;
  }

  find(node) {
    let current = node instanceof Element ? node : null;
    while (current && current !== document.body) {
      if (this.providers.has(current)) return current;
      current = current.parentElement;
    }
    return null;
  }

  onEnter(node, fromKeyboard) {
    const target = this.find(node);
    if (!target || target === this.target) return;
    clearTimeout(this.timer);
    this.target = target;
    if (this.suppressed || this.app.popovers.isMenuOpen()) return;
    const timing = this.app.tokens.timing;
    const quick = performance.now() - this.lastHidden < timing.tooltipQuickWindow;
    const delay = quick ? timing.tooltipQuickDelay : timing.tooltipDelay;
    this.timer = setTimeout(() => this.show(target, fromKeyboard), delay);
  }

  leave(target) {
    if (this.target !== target) return;
    this.hide();
  }

  show(target) {
    if (!target.isConnected || this.app.popovers.isMenuOpen()) return;
    this.render(this.providers.get(target)());
    this.place(target);
    this.element.classList.add("shown");
  }

  render(content) {
    clear(this.element);
    const tips = this.app.state.settings.tips;
    this.element.classList.toggle("warning", Boolean(content.warning));
    append(this.element,
      h("div", { class: "tooltip-head" },
        h("span", { class: "tooltip-title" }, content.title),
        content.shortcut ? h("span", { class: "tooltip-shortcut" }, content.shortcut) : null),
      content.extra ? h("div", { class: "tooltip-body", html: content.extra }) : null,
      content.body ? h("div", { class: "tooltip-body", html: content.body }) : null,
      content.reason ? h("div", { class: "tooltip-body tooltip-reason" }, content.reason) : null,
      tips && content.tip ? h("div", { class: "tooltip-tip", html: content.tip }) : null,
    );
  }

  place(target) {
    const app = this.app;
    const window = app.window;
    const rect = rectIn(window, target, app.scale);
    const bounds = { width: window.offsetWidth, height: window.offsetHeight };
    const width = this.element.offsetWidth;
    const height = this.element.offsetHeight;
    const gap = 8;
    // Never cover a focused text field: place above it.
    const preferAbove = target.matches("textarea, .editor, .editor *") || rect.bottom + gap + height > bounds.height - 4;
    let top = preferAbove ? rect.top - gap - height : rect.bottom + gap;
    if (top < 4) top = rect.bottom + gap;
    let left = rect.left + rect.width / 2 - width / 2;
    left = Math.min(Math.max(4, left), bounds.width - width - 4);
    this.element.style.left = `${left}px`;
    this.element.style.top = `${top}px`;
  }

  hide() {
    clearTimeout(this.timer);
    if (this.element.classList.contains("shown")) this.lastHidden = performance.now();
    this.element.classList.remove("shown");
    this.target = null;
  }
}

// --- Popovers and menus ------------------------------------------------------------------------------------------

export class Popovers {
  constructor(app) {
    this.app = app;
    this.current = null;
  }

  mount(layer) {
    this.layer = layer;
    document.addEventListener("pointerdown", (event) => {
      if (!this.current) return;
      if (this.current.element.contains(event.target) || this.current.anchor.contains(event.target)) return;
      this.close();
    }, true);
  }

  isOpen() {
    return this.current !== null;
  }

  isMenuOpen() {
    return this.current?.kind === "menu";
  }

  // Opens a popover anchored to a control (§3.3). build(body, close) fills it.
  open({ anchor, build, kind = "popover", label, width, placement = "below", className = "", onClose }) {
    this.close();
    this.app.tooltips.hide();
    const body = h("div", { class: "popover-body" });
    const arrow = h("div", { class: "popover-arrow" });
    const element = h("div", {
      class: `popover glass ${kind} ${className}`.trim(),
      role: kind === "menu" ? "menu" : "dialog",
      "aria-label": label,
      style: width ? { width: `${width}px` } : {},
    }, arrow, body);
    const restoreFocus = document.activeElement;
    const close = () => {
      if (this.current?.element !== element) return;
      this.current = null;
      element.classList.remove("shown");
      element.classList.add("leaving");
      setTimeout(() => element.remove(), this.app.motionMs("quick"));
      anchor.classList.remove("open");
      onClose?.();
      if (restoreFocus && restoreFocus.isConnected && this.app.window.contains(document.activeElement ?? document.body)) {
        restoreFocus.focus({ preventScroll: true });
      } else if (restoreFocus?.isConnected && document.activeElement === document.body) {
        restoreFocus.focus({ preventScroll: true });
      }
    };
    this.current = { element, anchor, kind, close };
    anchor.classList.add("open");
    build(body, close);
    append(this.layer, element);
    this.place(element, arrow, anchor, placement);
    requestAnimationFrame(() => element.classList.add("shown"));
    const focusable = element.querySelector("input, [role=menuitem]:not([aria-disabled=true]), button, [tabindex='0']");
    focusable?.focus({ preventScroll: true });
    return close;
  }

  place(element, arrow, anchor, placement) {
    const app = this.app;
    const window = app.window;
    const rect = rectIn(window, anchor, app.scale);
    const width = element.offsetWidth;
    const height = element.offsetHeight;
    const bounds = { width: window.offsetWidth, height: window.offsetHeight };
    const gap = 10;
    let above = placement === "above";
    if (!above && rect.bottom + gap + height > bounds.height - 4 && rect.top - gap - height > 4) above = true;
    if (above && rect.top - gap - height < 4) above = false;
    const top = above ? rect.top - gap - height : rect.bottom + gap;
    let left = rect.left + rect.width / 2 - width / 2;
    left = Math.min(Math.max(6, left), bounds.width - width - 6);
    element.style.left = `${left}px`;
    element.style.top = `${Math.max(4, top)}px`;
    element.classList.toggle("above", above);
    const arrowLeft = Math.min(Math.max(12, rect.left + rect.width / 2 - left), width - 12);
    arrow.style.left = `${arrowLeft}px`;
    element.style.transformOrigin = `${arrowLeft}px ${above ? "100%" : "0"}`;
  }

  // Keeps an open popover attached to its control; closes it when the control has gone or scrolled away.
  follow() {
    if (!this.current) return;
    const { anchor, close } = this.current;
    if (!anchor.isConnected || anchor.offsetParent === null) close();
  }

  close() {
    this.current?.close();
  }

  // A menu (§3.3): arrow keys move, Enter chooses, Home and End jump; with a search field, typing filters.
  menu({ anchor, items, label, search, width, placement, className }) {
    return this.open({
      anchor,
      kind: "menu",
      label,
      width,
      placement,
      className,
      build: (body, close) => {
        const list = h("div", { class: "menu-items" });
        let field = null;
        const render = (filter) => {
          clear(list);
          const needle = filter.trim().toLowerCase();
          const visible = items.filter((item) => item.separator ? !needle : !needle || item.label.toLowerCase().includes(needle));
          visible.forEach((item, index) => {
            if (item.separator) {
              if (index > 0 && index < visible.length - 1) append(list, h("div", { class: "menu-separator", role: "separator" }));
              return;
            }
            const row = h("div", {
              class: `menu-item${item.checked ? " checked" : ""}${item.danger ? " danger" : ""}`,
              role: item.checked === undefined ? "menuitem" : "menuitemcheckbox",
              "aria-checked": item.checked === undefined ? null : String(item.checked),
              "aria-disabled": item.disabled ? "true" : null,
              tabindex: "-1",
            },
            h("span", { class: "menu-check" }, item.checked ? icon("check") : null),
            item.icon ? icon(item.icon) : null,
            h("span", { class: "menu-label" }, item.label));
            if (item.tip) this.app.tooltips.bind(row, item.tip, item.tipParams ?? {}, { reason: item.reason });
            else if (item.tooltip) this.app.tooltips.bindContent(row, () => ({ title: item.label, body: item.tooltip }));
            row.addEventListener("click", () => {
              if (item.disabled) return;
              close();
              item.run();
            });
            append(list, row);
          });
        };
        if (search) {
          field = h("input", { type: "search", class: "menu-search", placeholder: search, "aria-label": search });
          field.addEventListener("input", () => render(field.value));
          append(body, h("div", { class: "menu-search-row" }, icon("search"), field));
        }
        append(body, list);
        render("");
        body.addEventListener("keydown", (event) => {
          const rows = [...list.querySelectorAll("[role^=menuitem]:not([aria-disabled=true])")];
          const index = rows.indexOf(document.activeElement);
          if (event.key === "ArrowDown" || event.key === "ArrowUp") {
            event.preventDefault();
            const step = event.key === "ArrowDown" ? 1 : -1;
            const next = index < 0 ? (step > 0 ? 0 : rows.length - 1) : (index + step + rows.length) % rows.length;
            rows[next]?.focus();
          } else if (event.key === "Home" || event.key === "End") {
            event.preventDefault();
            rows[event.key === "Home" ? 0 : rows.length - 1]?.focus();
          } else if (event.key === "Enter" && index >= 0) {
            event.preventDefault();
            rows[index].click();
          } else if (field && event.key.length === 1 && document.activeElement !== field) {
            field.focus();
          }
        });
      },
    });
  }
}

// --- Toasts (§3.3, §9.3) -----------------------------------------------------------------------------------------

export class Toasts {
  constructor(app) {
    this.app = app;
    this.current = null;
  }

  mount(layer) {
    this.layer = layer;
  }

  show({ text, action, undo = false, iconName = null }) {
    this.dismiss();
    const timing = this.app.tokens.timing;
    const duration = undo ? timing.toastWithUndo : timing.toast;
    const element = h("div", { class: "toast glass", role: "status" },
      iconName ? icon(iconName) : null,
      h("span", { class: "toast-text" }, text));
    if (action) {
      const button = h("button", { class: "text-button accent", type: "button" }, action.label);
      if (action.tip) this.app.tooltips.bind(button, action.tip);
      button.addEventListener("click", () => {
        this.dismiss();
        action.run();
      });
      append(element, button);
    }
    let remaining = duration;
    let started = performance.now();
    let timer = setTimeout(() => this.dismiss(), remaining);
    element.addEventListener("pointerenter", () => {
      clearTimeout(timer);
      remaining -= performance.now() - started;
    });
    element.addEventListener("pointerleave", () => {
      started = performance.now();
      timer = setTimeout(() => this.dismiss(), Math.max(800, remaining));
    });
    this.current = { element, timer: () => timer, undo: undo ? action : null };
    append(this.layer, element);
    requestAnimationFrame(() => element.classList.add("shown"));
  }

  // Ctrl/Cmd+Z restores a deleted take while its toast shows (§10).
  undoIfOffered() {
    const undo = this.current?.undo;
    if (!undo) return false;
    this.dismiss();
    undo.run();
    return true;
  }

  dismiss() {
    if (!this.current) return;
    const { element, timer } = this.current;
    clearTimeout(timer());
    this.current = null;
    element.classList.remove("shown");
    element.classList.add("leaving");
    setTimeout(() => element.remove(), this.app.motionMs("state"));
  }
}

// --- Slide-over panels (§3.3) -------------------------------------------------------------------------------------

export class SlideOver {
  constructor(app) {
    this.app = app;
    this.current = null;
  }

  mount(layer) {
    this.layer = layer;
  }

  isOpen(kind) {
    return kind ? this.current?.kind === kind : this.current !== null;
  }

  open(kind, title, build, opener) {
    if (this.current?.kind === kind) {
      this.current.rebuild();
      return;
    }
    this.close(false);
    this.app.popovers.close();
    const body = h("div", { class: "slide-body" });
    const closeButton = h("button", { class: "icon-button", type: "button" }, icon("close"));
    this.app.tooltips.bind(closeButton, "tip.panel.close");
    const heading = h("h2", { class: "slide-title" }, title);
    const element = h("aside", { class: "slide-over glass", role: "dialog", "aria-modal": "false", "aria-label": title },
      h("div", { class: "slide-head" }, heading, closeButton), body);
    const restore = opener ?? document.activeElement;
    const rebuild = () => {
      const scroll = body.scrollTop;
      clear(body);
      build(body);
      body.scrollTop = scroll;
    };
    closeButton.addEventListener("click", () => this.close());
    this.current = { kind, element, restore, rebuild };
    rebuild();
    append(this.layer, element);
    requestAnimationFrame(() => element.classList.add("shown"));
    closeButton.focus({ preventScroll: true });
  }

  rebuild() {
    this.current?.rebuild();
  }

  close(restoreFocus = true) {
    if (!this.current) return;
    const { element, restore } = this.current;
    this.current = null;
    element.classList.remove("shown");
    element.classList.add("leaving");
    setTimeout(() => element.remove(), this.app.motionMs("panel"));
    if (restoreFocus && restore?.isConnected) restore.focus({ preventScroll: true });
    this.app.onSlideOverClosed();
  }
}

// --- Screen-reader announcements (§9.5) ----------------------------------------------------------------------------

export class Announcer {
  constructor(app, log) {
    this.app = app;
    this.log = log;
    this.queue = [];
    this.last = -Infinity;
    this.timer = 0;
    this.region = h("div", { class: "sr-only", "aria-live": "polite", "aria-atomic": "true" });
  }

  mount(root) {
    append(root, this.region);
  }

  say(text, { replaceKey } = {}) {
    if (replaceKey) this.queue = this.queue.filter((item) => item.key !== replaceKey);
    this.queue.push({ text, key: replaceKey });
    this.pump();
  }

  pump() {
    if (this.timer || this.queue.length === 0) return;
    const wait = Math.max(0, this.last + this.app.tokens.timing.announcementInterval - performance.now());
    this.timer = setTimeout(() => {
      this.timer = 0;
      const { text } = this.queue.shift();
      this.region.textContent = text;
      this.last = performance.now();
      this.log(text);
      this.pump();
    }, wait);
  }
}
