// Small DOM and formatting helpers shared by the prototype's modules.

export function h(tag, props = {}, ...children) {
  const element = document.createElement(tag);
  for (const [key, value] of Object.entries(props ?? {})) {
    if (value === null || value === undefined || value === false) continue;
    if (key === "class") element.className = value;
    else if (key === "style" && typeof value === "object") Object.assign(element.style, value);
    else if (key === "dataset") Object.assign(element.dataset, value);
    else if (key === "html") element.innerHTML = value;
    else if (key.startsWith("on") && typeof value === "function") element.addEventListener(key.slice(2).toLowerCase(), value);
    else if (value === true) element.setAttribute(key, "");
    else element.setAttribute(key, String(value));
  }
  append(element, children);
  return element;
}

// Like Element.append, but skips null, undefined and false, so optional children can be written inline.
export function append(element, ...children) {
  for (const child of children.flat(Infinity)) {
    if (child === null || child === undefined || child === false) continue;
    element.append(child instanceof Node ? child : document.createTextNode(String(child)));
  }
  return element;
}

export function clear(element) {
  while (element.firstChild) element.firstChild.remove();
  return element;
}

// Keyed list update: keeps elements whose key stays, creates new ones, removes the rest and orders them.
export function syncList(container, items, keyOf, create, update) {
  const existing = new Map();
  for (const child of [...container.children]) {
    if (child.dataset.key !== undefined) existing.set(child.dataset.key, child);
  }
  const wanted = new Set();
  let previous = null;
  for (const item of items) {
    const key = String(keyOf(item));
    wanted.add(key);
    let element = existing.get(key);
    if (!element) {
      element = create(item);
      element.dataset.key = key;
    }
    update?.(element, item);
    // Children without a key (elements animating out) are skipped, so a focused element is never moved needlessly:
    // moving a node in the DOM takes its keyboard focus away.
    let next = previous ? previous.nextElementSibling : container.firstElementChild;
    while (next && next !== element && next.dataset.key === undefined) next = next.nextElementSibling;
    if (next !== element) container.insertBefore(element, next);
    previous = element;
  }
  for (const [key, element] of existing) if (!wanted.has(key)) element.remove();
}

// --- Icons -------------------------------------------------------------------------------------------------------

const iconCache = new Map();

export async function loadIcons(tokens, designBase) {
  await Promise.all(
    Object.entries(tokens.icons).map(async ([name, file]) => {
      const response = await fetch(new URL(file, designBase));
      if (!response.ok) throw new Error(`Cannot read icon ${file}`);
      const text = await response.text();
      const svg = new DOMParser().parseFromString(text, "image/svg+xml").documentElement;
      svg.removeAttribute("width");
      svg.removeAttribute("height");
      svg.setAttribute("aria-hidden", "true");
      svg.setAttribute("focusable", "false");
      iconCache.set(name, svg);
    }),
  );
}

export function icon(name, className = "") {
  const svg = iconCache.get(name);
  if (!svg) throw new Error(`No icon named ${name} in design/tokens.json`);
  return h("span", { class: `icon ${className}`.trim() }, svg.cloneNode(true));
}

// --- Formatting (§1.1) -------------------------------------------------------------------------------------------

export function formatTime(seconds) {
  const whole = Math.max(0, Math.floor(seconds + 1e-6));
  return `${Math.floor(whole / 60)}:${String(whole % 60).padStart(2, "0")}`;
}

export function formatSize(bytes) {
  const units = [["GB", 1e9], ["MB", 1e6], ["kB", 1e3]];
  for (const [unit, size] of units) {
    if (bytes >= size) {
      const value = bytes / size;
      return `${value < 10 ? value.toFixed(1) : Math.round(value)} ${unit}`;
    }
  }
  return `${bytes} B`;
}

// "A minor" → "A minor", "F# minor" → "F♯ minor", "Bb major" → "B♭ major".
export function formatKey(keyscale) {
  if (!keyscale) return null;
  const match = /^([A-G])([#b♯♭]?)\s*(major|minor)$/i.exec(keyscale.trim());
  if (!match) return keyscale;
  const accidental = { "#": "♯", b: "♭", "♯": "♯", "♭": "♭", "": "" }[match[2]];
  return `${match[1]}${accidental} ${match[3].toLowerCase()}`;
}

// The request form of a key: "F♯ minor" → "F# minor" (plan §6.7).
export function requestKey(key) {
  return key ? key.replace("♯", "#").replace("♭", "b") : null;
}

export function clamp(value, low, high) {
  return Math.min(high, Math.max(low, value));
}

export function dbToGain(db) {
  return db <= -60 ? 0 : 10 ** (db / 20);
}

export function noteName(pitch) {
  const names = ["C", "C♯", "D", "E♭", "E", "F", "F♯", "G", "A♭", "A", "B♭", "B"];
  return `${names[pitch % 12]}${Math.floor(pitch / 12) - 1}`;
}

export function prefersReducedMotion() {
  return window.matchMedia("(prefers-reduced-motion: reduce)").matches;
}

export function nextFrame() {
  return new Promise((resolve) => requestAnimationFrame(() => resolve()));
}
