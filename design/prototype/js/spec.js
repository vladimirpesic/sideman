// Reads design/UX_SPEC.md at run time and serves its copy by string ID, so every word the prototype shows comes from
// the specification. Tables with an ID column give the copy (and, for tooltips, title, body, tip and shortcut); prose
// gives the IDs it defines inline ("Copy" (`id`)). Content tables (instruments, vocabulary, ghost text, guide pairs)
// are read the same way.

const ID_PREFIXES = ["ui.", "msg.", "err.", "phase.", "a11y.", "tip.", "hint."];
const ID_TEXT = "[a-z][a-zA-Z0-9]*(?:\\.[a-zA-Z0-9]+)+";
const ID_GROUP = new RegExp("`" + ID_TEXT + "`(?:\\s*(?:,|and)\\s*`" + ID_TEXT + "`)*", "g");
const ONE_ID = new RegExp("`(" + ID_TEXT + ")`", "g");
const QUOTED = /"([^"]+)"((?:\s*\[[^\]]+\])*)|\*\*([^*]+)\*\*|\*([^*]+)\*/g;

function isCopyId(id) {
  return ID_PREFIXES.some((prefix) => id.startsWith(prefix));
}

function splitCells(line) {
  const cells = line.trim().split("|").map((cell) => cell.trim());
  return cells.slice(1, cells.length - 1);
}

// "Free up space. [Open folder]" → { text: "Free up space.", actions: ["Open folder"] }
function splitActions(text) {
  const actions = [];
  const stripped = text.replace(/\s*\[([^\]]+)\]/g, (_, label) => {
    actions.push(label);
    return "";
  });
  return { text: stripped.trim(), actions };
}

function idsIn(cell) {
  return [...cell.matchAll(ONE_ID)].map((match) => match[1]).filter(isCopyId);
}

// Splits multi-ID copy ("Draft · Good · Best") into one piece per ID.
function splitForIds(copy, count) {
  if (count === 1) return [copy];
  for (const separator of [" · ", " / ", "; "]) {
    const pieces = copy.split(separator);
    if (pieces.length === count) return pieces;
  }
  return Array(count).fill(copy);
}

export class Spec {
  constructor(markdown) {
    this.entries = new Map();
    this.tables = [];
    this.items = [];
    this.os = "mac";
    this.parse(markdown);
  }

  static async load(url) {
    const response = await fetch(url);
    if (!response.ok) throw new Error(`Cannot read ${url}: ${response.status}`);
    return new Spec(await response.text());
  }

  parse(markdown) {
    const lines = markdown.split("\n");
    let section = "";
    let item = null;
    const flushItem = () => {
      if (item) this.items.push({ section, text: item.join(" ") });
      item = null;
    };
    for (let i = 0; i < lines.length; i += 1) {
      const line = lines[i];
      const heading = /^#{1,4}\s+(.*)$/.exec(line);
      if (heading) {
        flushItem();
        section = heading[1].trim();
        continue;
      }
      if (line.trim().startsWith("|")) {
        flushItem();
        const block = [];
        while (i < lines.length && lines[i].trim().startsWith("|")) block.push(lines[i++]);
        i -= 1;
        const headers = splitCells(block[0]);
        const rows = block.slice(2).map(splitCells);
        this.tables.push({ section, headers, rows });
        continue;
      }
      if (line.trim() === "") {
        flushItem();
        continue;
      }
      if (/^\s*(?:[-*]|\d+\.)\s/.test(line)) {
        flushItem();
        item = [line.replace(/^\s*(?:[-*]|\d+\.)\s+/, "")];
        continue;
      }
      if (!item) item = [];
      item.push(line.trim());
    }
    flushItem();
    for (const table of this.tables) this.readTable(table);
    for (const entry of this.items) this.readProse(entry.text);
  }

  readTable({ headers, rows }) {
    const idColumn = headers.indexOf("ID");
    if (idColumn < 0) return;
    const column = (...names) => names.map((name) => headers.indexOf(name)).find((index) => index >= 0);
    const copyColumn = column("Copy", "Chip copy", "Hint copy");
    const isTooltip = headers.includes("Title") && headers.includes("Body");
    for (const cells of rows) {
      const ids = idsIn(cells[idColumn] ?? "");
      if (ids.length === 0) continue;
      const extra = {};
      for (const name of ["Fix", "Fix buttons", "Level", "Action", "Where", "Shown", "When", "Control", "Values"]) {
        const index = headers.indexOf(name);
        if (index >= 0) extra[name.toLowerCase().replace(" ", "")] = cells[index];
      }
      if (isTooltip) {
        const value = (name) => cells[headers.indexOf(name)] ?? "";
        for (const id of ids) {
          this.entries.set(id, {
            ...extra,
            title: value("Title"),
            body: value("Body"),
            tip: value("Tip"),
            shortcut: value("Shortcut"),
          });
        }
        continue;
      }
      if (copyColumn === undefined) continue;
      const pieces = splitForIds(cells[copyColumn], ids.length);
      ids.forEach((id, index) => {
        const { text, actions } = splitActions(pieces[index]);
        this.entries.set(id, { ...extra, copy: text, actions });
      });
    }
  }

  readProse(text) {
    let previousEnd = 0;
    for (const group of text.matchAll(ID_GROUP)) {
      const ids = idsIn(group[0]);
      const before = text.slice(previousEnd, group.index);
      const after = text.slice(group.index + group[0].length);
      previousEnd = group.index + group[0].length;
      if (ids.length === 0) continue;
      const quoted = [...before.matchAll(QUOTED)].map((match) => {
        if (match[1] !== undefined) {
          const inside = splitActions(match[1]);
          const following = [...(match[2] ?? "").matchAll(/\[([^\]]+)\]/g)].map((action) => action[1]);
          return { text: inside.text, actions: [...inside.actions, ...following] };
        }
        return { text: match[3] ?? match[4], actions: [] };
      });
      let values = null;
      if (quoted.length > 0) {
        const last = quoted[quoted.length - 1];
        if (ids.length > 1 && last.actions.length >= ids.length - 1) {
          values = [last, ...last.actions.slice(0, ids.length - 1).map((label) => ({ text: label, actions: [] }))];
        } else if (quoted.length >= ids.length) {
          values = quoted.slice(quoted.length - ids.length);
        }
      } else if (ids.length === 1) {
        const following = /^[^"(]{0,12}"([^"]+)"/.exec(after);
        if (following) values = [{ text: following[1], actions: [] }];
      }
      if (!values) continue;
      ids.forEach((id, index) => {
        if (this.entries.has(id)) return;
        this.entries.set(id, { copy: values[index].text, actions: values[index].actions, prose: true });
      });
    }
  }

  // --- Lookups -----------------------------------------------------------------------------------------------

  has(id) {
    return this.entries.has(id);
  }

  entry(id) {
    const entry = this.entries.get(id);
    if (!entry) throw new Error(`UX_SPEC.md has no copy for ${id}`);
    return entry;
  }

  // Copy for an ID with its {braces} filled, emphasis markers removed and per-OS wording applied.
  text(id, params = {}) {
    const entry = this.entry(id);
    const copy = entry.copy ?? entry.title;
    return this.fill(copy, params);
  }

  // Like text(), but keeps *emphasis* as <em> for HTML rendering; params are escaped.
  html(id, params = {}) {
    const entry = this.entry(id);
    return this.fillHtml(entry.copy ?? entry.title, params);
  }

  actions(id) {
    const entry = this.entry(id);
    const fromCopy = entry.actions ?? [];
    const fromColumn = entry.action ? [entry.action] : [];
    return [...fromCopy, ...fromColumn].map((label) => this.osText(label));
  }

  // Copy whose cell ends in an editorial note for the reader, e.g. "{component} · {size} (one row per component…)".
  textWithoutNote(id, params = {}) {
    return this.text(id, params).replace(/\s*\([^(){}]*\)$/, "");
  }

  tooltip(id, params = {}) {
    const entry = this.entry(id);
    if (entry.title === undefined) throw new Error(`${id} is not a tooltip entry`);
    return {
      title: this.fill(entry.title, params),
      body: entry.body ? this.fillHtml(entry.body, params) : "",
      tip: entry.tip ? this.fillHtml(entry.tip, params) : "",
      shortcut: entry.shortcut ? this.osText(entry.shortcut) : "",
    };
  }

  fill(copy, params) {
    const filled = copy.replace(/\{([^{}]+)\}/g, (whole, key) => (key in params ? String(params[key]) : whole));
    return this.osText(filled.replace(/\*([^*]+)\*/g, "$1"));
  }

  fillHtml(copy, params) {
    const escape = (value) =>
      String(value).replace(/[&<>"]/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" })[c]);
    const safe = escape(copy).replace(/\*([^*]+)\*/g, "<em>$1</em>");
    const filled = safe.replace(/\{([^{}]+)\}/g, (whole, key) => (key in params ? escape(params[key]) : whole));
    return this.osText(filled);
  }

  // §1.1: shortcuts per OS ("Ctrl+Enter" or "⌘↩") and folder actions per OS ("Show in Finder").
  osText(text) {
    let result = text;
    if (this.os === "mac") {
      result = result
        .replace(/Shift\+Ctrl\/Cmd\+(\w)/g, "⇧⌘$1")
        .replace(/Ctrl\/Cmd\+Enter/g, "⌘↩")
        .replace(/Ctrl\/Cmd\+/g, "⌘");
    } else {
      result = result.replace(/Ctrl\/Cmd\+/g, "Ctrl+");
    }
    const folderId = { mac: "ui.common.showInFinder", windows: "ui.common.showInExplorer", linux: "ui.common.showInFiles" };
    if (result.includes("Show in folder") && this.entries.has(folderId[this.os])) {
      result = result.replace(/Show in folder/g, this.entries.get(folderId[this.os]).copy);
    }
    return result;
  }

  // --- Content tables ------------------------------------------------------------------------------------------

  table(sectionPrefix, index = 0) {
    const tables = this.tables.filter((table) => table.section.startsWith(sectionPrefix));
    if (!tables[index]) throw new Error(`UX_SPEC.md has no table ${index} in section ${sectionPrefix}`);
    return tables[index];
  }

  // Finds a sentence of the specification and returns the regular expression's groups.
  find(pattern) {
    for (const item of this.items) {
      const match = pattern.exec(item.text);
      if (match) return match;
    }
    throw new Error(`UX_SPEC.md has no text matching ${pattern}`);
  }
}
