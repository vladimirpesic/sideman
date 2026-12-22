// The description check (§7.4, rules G1–G8), the balance dots' coverage (§7.1), and the prototype's stand-ins for
// Polish and Variations (§6.7). Hint copy, levels and fix labels come from UX_SPEC.md; the word lists come from
// content/lexicon.json (the engine's guidance.json and vocabulary.json replace them in P5.1).

import { DIMENSIONS } from "./content.js";

const RULE_ORDER = ["hint.g1", "hint.g2", "hint.g3", "hint.g3Switch", "hint.g4", "hint.g5Slow", "hint.g5Fast", "hint.g6",
  "hint.g7", "hint.g8"];

function escapeRegExp(text) {
  return text.replace(/[.*+?^${}()|[\]\\]/g, "\\$&");
}

function wordPattern(words, flags = "gi") {
  const alternatives = [...words].sort((a, b) => b.length - a.length).map(escapeRegExp).join("|");
  return new RegExp(`(?<![\\w-])(?:${alternatives})(?![\\w-])`, flags);
}

// Tidies a description after an edit: single spaces, no empty or doubled commas.
export function tidy(text) {
  return text
    .replace(/[ \t]+/g, " ")
    .replace(/\s+,/g, ",")
    .replace(/,(\s*,)+/g, ",")
    .replace(/,(?=\S)/g, ", ")
    .replace(/^\s*,\s*/, "")
    .replace(/\s*,\s*$/, "")
    .trim();
}

export function segments(text) {
  const result = [];
  let start = 0;
  for (const part of text.split(",")) {
    const leading = part.length - part.trimStart().length;
    result.push({ text: part.trim(), start: start + leading, end: start + leading + part.trim().length });
    start += part.length + 1;
  }
  return result.filter((segment) => segment.text.length > 0);
}

function segmentAt(text, index) {
  return segments(text).find((segment) => index >= segment.start && index <= segment.end);
}

function wordCount(text) {
  return text.split(/\s+/).filter(Boolean).length;
}

function removeRange(text, start, end) {
  return tidy(text.slice(0, start) + text.slice(end));
}

function replaceRange(text, start, end, replacement) {
  return tidy(text.slice(0, start) + replacement + text.slice(end));
}

// Removes a matched word or phrase; when little else is left in its comma-separated phrase, removes the phrase.
function removeMatch(text, start, end) {
  const segment = segmentAt(text, start);
  if (segment) {
    const rest = (text.slice(segment.start, start) + text.slice(end, segment.end)).trim();
    if (wordCount(rest) <= 1) return removeRange(text, segment.start, segment.end);
  }
  const before = text.slice(0, start);
  const connector = /(?:\s+(?:with|and|plus|in|at|&))\s*$/i.exec(before);
  if (connector) return removeRange(text, start - connector[0].length, end);
  const following = /^\s+(?:and|with|plus|&)(?=\s)/i.exec(text.slice(end));
  return removeRange(text, start, following ? end + following[0].length : end);
}

export class Guidance {
  constructor(spec, content) {
    this.spec = spec;
    this.content = content;
    const lexicon = content.lexicon;
    this.vocal = wordPattern(lexicon.vocalWords);
    this.slow = wordPattern(lexicon.slowWords);
    this.fast = wordPattern(lexicon.fastWords);
    this.change = wordPattern(lexicon.changeWords, "i");
    this.relations = new RegExp(`(?:${lexicon.relations.map(escapeRegExp).join("|")})\\s+[\\w-]+`, "gi");
    this.negation = new RegExp(`(?<![\\w-])(?:${lexicon.negations.join("|")})\\s+[\\w-]+`, "gi");
    this.nouns = new Map(Object.entries(lexicon.nouns).map(([track, words]) => [track, wordPattern(words)]));
  }

  fixLabels(id, params) {
    const cell = this.spec.entry(id).fixbuttons ?? "none";
    if (cell.trim() === "none") return [];
    return cell
      .split(/,\s*(?=[A-Z])/)
      .map((label) => this.spec.fill(label.replace(/\s*\([^)]*\)\s*$/, "").trim(), params));
  }

  hint(id, params, span, fixes) {
    const entry = this.spec.entry(id);
    const labels = this.fixLabels(id, params);
    return {
      id,
      level: entry.level,
      text: this.spec.text(id, params),
      span,
      fixes: fixes.map((fix, index) => ({ ...fix, label: labels[index] })).filter((fix) => fix.label),
    };
  }

  // Replaces relation phrases and the instrument's own vocabulary with spaces, so they never count as mentions of
  // another instrument (§7.4: relation phrases are recognised first).
  mask(track, text) {
    let masked = text.replace(this.relations, (match) => " ".repeat(match.length));
    const own = DIMENSIONS.flatMap((dimension) => this.content.phrases(track, dimension));
    masked = masked.replace(wordPattern(own), (match) => " ".repeat(match.length));
    return masked;
  }

  // Counts how strongly a text reads like each instrument's part: its nouns and its vocabulary phrases.
  instrumentScores(text, maskedText) {
    const scores = new Map();
    for (const instrument of this.content.instruments) {
      const nouns = [...maskedText.matchAll(this.nouns.get(instrument.track))].length;
      const phrases = DIMENSIONS.flatMap((dimension) => this.content.phrases(instrument.track, dimension))
        .filter((phrase) => phrase.split(" ").length > 1 || this.content.lexicon.nouns[instrument.track].includes(phrase));
      const vocabulary = phrases.length > 0 ? [...text.matchAll(wordPattern(phrases))].length : 0;
      scores.set(instrument.track, nouns + vocabulary);
    }
    return scores;
  }

  check(track, text, { bpm, conditional }) {
    const coverage = this.content.coverage(track, text);
    const hints = [];
    if (text.trim() === "") return { coverage, hints };
    const instrument = this.content.instrument(track);

    // G1: tempo, key or time signature in the text.
    const g1 = [
      /(?<![\w-])\d{2,3}\s?(?:bpm|beats per minute)(?![\w-])/gi,
      /(?<![\w-])(?:in\s+(?:the\s+key\s+of\s+)?)?[A-G](?:#|♯|b|♭)?\s?(?:major|minor|maj|min)(?![\w-])/g,
      /(?<![\w-])(?:in\s+)?(?:2|3|4|5|6|7|9|12)\/(?:2|4|8)(?![\w-])/g,
    ];
    for (const pattern of g1) {
      for (const match of text.matchAll(pattern)) {
        const [start, end] = [match.index, match.index + match[0].length];
        hints.push(this.hint("hint.g1", { match: match[0].replace(/^in\s+/i, "") }, [start, end],
          [{ apply: (current) => removeMatch(current, start, end) }]));
      }
    }

    const masked = this.mask(track, text);

    // G2: vocal or lyric words.
    for (const match of masked.matchAll(this.vocal)) {
      const [start, end] = [match.index, match.index + match[0].length];
      hints.push(this.hint("hint.g2", { match: text.slice(start, end) }, [start, end],
        [{ apply: (current) => removeMatch(current, start, end) }]));
    }

    // G3: another instrument as the subject, or a description that reads like another instrument's part.
    const scores = this.instrumentScores(text, masked);
    const ownScore = scores.get(track);
    let strongest = null;
    for (const [other, score] of scores) {
      if (other === track || score < 2) continue;
      if (!strongest || score > scores.get(strongest)) strongest = other;
    }
    if (strongest && ownScore === 0) {
      const other = this.content.instrument(strongest);
      hints.push(this.hint("hint.g3Switch", { other: other.name.toLowerCase(), Other: other.name }, null,
        [{ switchTo: strongest }]));
    } else {
      for (const other of this.content.instruments) {
        if (other.track === track) continue;
        const match = this.nouns.get(other.track).exec(masked);
        this.nouns.get(other.track).lastIndex = 0;
        if (!match) continue;
        if (other.track === "drums" && /^bass$/i.test(match[0])) continue;
        if (other.track === "bass" && /^\s+drum/i.test(text.slice(match.index + match[0].length))) continue;
        const [start, end] = [match.index, match.index + match[0].length];
        const mention = text.slice(start, end).toLowerCase();
        hints.push(this.hint("hint.g3", { other: mention, instrument: instrument.name.toLowerCase() }, [start, end], [{
          apply: (current) => {
            const segment = segmentAt(current, start);
            return segment ? replaceRange(current, segment.start, segment.end, `locked to the ${mention}`) : current;
          },
        }]));
        break;
      }
    }

    // G4: opposite words together, unless the description describes a change over time.
    if (!this.change.test(text)) {
      for (const [a, b] of this.content.lexicon.opposites) {
        const matchA = wordPattern([a], "i").exec(text);
        const matchB = wordPattern([b], "i").exec(text);
        if (!matchA || !matchB) continue;
        hints.push(this.hint("hint.g4", { a, b }, [matchA.index, matchA.index + a.length], [
          { apply: (current) => this.removeWord(current, b) },
          { apply: (current) => this.removeWord(current, a) },
        ]));
      }
    }

    // G5: slow words at a fast tempo, fast words at a slow tempo.
    const tempoRule = (pattern, id, replacement, applies) => {
      if (!applies) return;
      for (const match of text.matchAll(pattern)) {
        const [start, end] = [match.index, match.index + match[0].length];
        hints.push(this.hint(id, { bpm, match: match[0] }, [start, end], [{
          apply: (current) => {
            const segment = segmentAt(current, start);
            if (segment && wordCount(segment.text) <= 2) return replaceRange(current, segment.start, segment.end, replacement);
            return replaceRange(current, start, end, replacement);
          },
        }]));
      }
    };
    tempoRule(this.slow, "hint.g5Slow", "half-time feel", bpm >= 140);
    tempoRule(this.fast, "hint.g5Fast", "double-time feel", bpm <= 80);

    // G6: fewer than two dimensions covered.
    const covered = DIMENSIONS.filter((dimension) => coverage[dimension]);
    if (covered.length < 2) {
      const missing = DIMENSIONS.find((dimension) => !coverage[dimension]);
      const exampleDimension = ["sound", "playing"].find((dimension) => !coverage[dimension]) ?? missing;
      const example = this.content.phrases(track, exampleDimension)[0];
      hints.push(this.hint("hint.g6", { example }, null, [{ openMenu: missing }]));
    }

    // G7: too many ideas.
    if (segments(text).length > 12 || wordCount(text) > 40) hints.push(this.hint("hint.g7", {}, null, []));

    // G8 (conditional, P5.6): negations.
    if (conditional) {
      const match = this.negation.exec(text);
      this.negation.lastIndex = 0;
      if (match) hints.push(this.hint("hint.g8", {}, [match.index, match.index + match[0].length], []));
    }

    hints.sort((a, b) => {
      const level = (hint) => (hint.level === "warning" ? 0 : 1);
      return level(a) - level(b) || RULE_ORDER.indexOf(a.id) - RULE_ORDER.indexOf(b.id);
    });
    const unique = hints.filter((hint, index) => hints.findIndex((other) => other.id === hint.id) === index);
    return { coverage, hints: unique };
  }

  removeWord(text, word) {
    const match = wordPattern([word], "i").exec(text);
    if (!match) return text;
    return removeMatch(text, match.index, match.index + match[0].length);
  }

  // The prototype's Polish: drops vague words and words Sideman takes from elsewhere, orders the phrases as sound,
  // playing, feel, style, and adds a phrase for each dimension that is missing. The engine's Polish (§6.3) replaces it.
  polish(track, text, bpm) {
    let result = text;
    for (const word of this.content.lexicon.vagueWords) result = this.removeWord(result, word);
    for (const hint of this.check(track, result, { bpm, conditional: false }).hints) {
      if (hint.id === "hint.g1" || hint.id === "hint.g2") result = hint.fixes[0].apply(result);
    }
    let parts = segments(result).map((segment) => segment.text);
    // Name the instrument the way Sideman understands best: "funky bass" becomes "funky fingerstyle electric bass".
    if (!this.content.coverage(track, result).sound) {
      const variant = this.content.phrases(track, "sound").find((phrase) => phrase.includes(" "));
      const noun = this.content.lexicon.nouns[track].find((word) => variant && variant.endsWith(` ${word}`));
      if (noun) {
        const pattern = wordPattern([noun], "i");
        const index = parts.findIndex((part) => pattern.test(part));
        if (index >= 0) parts[index] = parts[index].replace(wordPattern([noun], "i"), variant);
      }
    }
    const unique = parts.filter((part, index) => parts.findIndex((other) => other.toLowerCase() === part.toLowerCase()) === index);
    const order = (part) => {
      const dimension = this.content.dimensionOf(track, part);
      return dimension ? DIMENSIONS.indexOf(dimension) : DIMENSIONS.length;
    };
    const sorted = unique.map((part, index) => ({ part, index })).sort((a, b) => order(a.part) - order(b.part) || a.index - b.index);
    const coverage = this.content.coverage(track, sorted.map((entry) => entry.part).join(", "));
    const additions = DIMENSIONS.filter((dimension) => !coverage[dimension])
      .map((dimension) => ({ part: this.content.phrases(track, dimension)[0], dimension }));
    const merged = sorted.map((entry) => entry.part);
    for (const addition of additions) {
      const position = merged.findIndex((part) => order(part) > DIMENSIONS.indexOf(addition.dimension));
      merged.splice(position < 0 ? merged.length : position, 0, addition.part);
    }
    return tidy(merged.join(", "));
  }

  // Three variations, each changing one or two chips to an alternative (§6.7, D4).
  variations(track, chips) {
    const active = chips.filter((chip) => chip.on);
    if (active.length === 0) return [];
    const result = [];
    for (let v = 0; v < 3; v += 1) {
      const changes = v === 2 && active.length > 1 ? 2 : 1;
      const changed = new Map();
      for (let c = 0; c < changes; c += 1) {
        const chip = active[(v + c * 2) % active.length];
        const alternatives = this.content.alternatives(track, chip);
        if (alternatives.length === 0) continue;
        changed.set(chip.phrase, alternatives[(v + c) % alternatives.length]);
      }
      const phrases = active.map((chip) => ({ phrase: changed.get(chip.phrase) ?? chip.phrase, changed: changed.has(chip.phrase),
        dimension: chip.dimension }));
      result.push({ text: phrases.map((entry) => entry.phrase).join(", "), phrases });
    }
    return result;
  }
}

// Word-level differences between two descriptions, for the polished changes (§6.7).
export function diffWords(before, after) {
  const tokenize = (text) => text.split(/(\s+|,)/).filter((token) => token !== "");
  const a = tokenize(before);
  const b = tokenize(after);
  const table = Array.from({ length: a.length + 1 }, () => new Array(b.length + 1).fill(0));
  for (let i = a.length - 1; i >= 0; i -= 1) {
    for (let j = b.length - 1; j >= 0; j -= 1) {
      table[i][j] = a[i] === b[j] ? table[i + 1][j + 1] + 1 : Math.max(table[i + 1][j], table[i][j + 1]);
    }
  }
  const result = [];
  let i = 0;
  let j = 0;
  const push = (type, text) => {
    const last = result[result.length - 1];
    if (last && last.type === type) last.text += text;
    else result.push({ type, text });
  };
  while (i < a.length && j < b.length) {
    if (a[i] === b[j]) {
      push("same", a[i]);
      i += 1;
      j += 1;
    } else if (table[i + 1][j] >= table[i][j + 1]) {
      push("removed", a[i]);
      i += 1;
    } else {
      push("added", b[j]);
      j += 1;
    }
  }
  while (i < a.length) push("removed", a[i++]);
  while (j < b.length) push("added", b[j++]);
  return result;
}
