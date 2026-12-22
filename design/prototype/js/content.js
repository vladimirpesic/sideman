// Instrument data, vocabulary and suggestions for the prototype. Everything the specification defines (instrument
// names, track-name keywords, the seed vocabulary of §7.2, phrase tooltips, ghost text, guide pairs) is read from
// UX_SPEC.md; the suggestion cards come from suggestions.json, written from that vocabulary (the template library
// itself is task P5.1).

export const DIMENSIONS = ["sound", "playing", "feel", "style"];

const ICON_FOR_TRACK = { keyboard: "keys" };

function list(cell) {
  return cell
    .split(",")
    .map((part) => part.trim())
    .filter(Boolean);
}

export class Content {
  constructor(spec, suggestions, lexicon) {
    this.spec = spec;
    this.instruments = spec.table("1.1").rows.map(([track, tile, full, part, notes]) => ({
      track,
      tile,
      name: full,
      part,
      notes: notes === "yes",
      icon: ICON_FOR_TRACK[track] ?? track,
    }));
    this.byTrack = new Map(this.instruments.map((instrument) => [instrument.track, instrument]));
    const byName = new Map(this.instruments.map((instrument) => [instrument.name, instrument]));
    const trackFor = (name) => {
      const instrument = byName.get(name);
      if (!instrument) throw new Error(`UX_SPEC.md names an unknown instrument: ${name}`);
      return instrument.track;
    };

    this.keywords = new Map(spec.table("6.6").rows.map(([name, words]) => [trackFor(name), list(words)]));

    this.vocabulary = new Map(
      spec.table("7.2", 0).rows.map(([name, sound, playing, feel, style]) => [
        trackFor(name),
        { sound: list(sound), playing: list(playing), feel: list(feel), style: list(style) },
      ]),
    );

    this.phraseTips = new Map();
    for (const [phrases, tip] of spec.table("7.2", 1).rows) {
      for (const phrase of list(phrases)) this.phraseTips.set(phrase, tip);
    }

    this.ghost = new Map(spec.table("7.3").rows.map(([name, text]) => [trackFor(name), text]));

    this.guidePairs = new Map(
      spec.table("7.5", 1).rows.map(([name, ...pairs]) => [
        trackFor(name),
        pairs.map((pair) => {
          const [vague, specific] = pair.split("→").map((side) => side.trim());
          return { vague, specific };
        }),
      ]),
    );

    this.suggestions = new Map();
    for (const instrument of this.instruments) {
      const set = suggestions[instrument.track];
      if (!Array.isArray(set) || set.length < 4) {
        throw new Error(`suggestions.json needs at least four suggestions for ${instrument.track}`);
      }
      this.suggestions.set(
        instrument.track,
        set.map((suggestion, index) => ({ ...suggestion, id: `${instrument.track}-${index}` })),
      );
    }

    this.lexicon = lexicon;
    this.families = lexicon.families;
  }

  instrument(track) {
    const instrument = this.byTrack.get(track);
    if (!instrument) throw new Error(`Unknown instrument ${track}`);
    return instrument;
  }

  // D18: the instrument whose keyword the track name contains as a whole word, if exactly one instrument matches.
  instrumentForTrackName(name) {
    const words = new Set(
      name
        .toLowerCase()
        .split(/[^a-z0-9]+/)
        .filter(Boolean),
    );
    const matches = [...this.keywords].filter(([, keywords]) => keywords.some((keyword) => words.has(keyword)));
    return matches.length === 1 ? matches[0][0] : null;
  }

  // The phrases of one dimension for an instrument (§7.2), the menu of "+ Sound" and the others.
  phrases(track, dimension) {
    // "+ Shape" (conditional, P5.6) has no seed vocabulary in the specification; the prototype's list is in lexicon.json.
    if (dimension === "shape") return this.lexicon.shape;
    return this.vocabulary.get(track)[dimension];
  }

  // The dimension of a phrase for an instrument: its own vocabulary first, then the general lexicon.
  dimensionOf(track, phrase) {
    const lower = phrase.toLowerCase();
    for (const dimension of DIMENSIONS) {
      if (this.phrases(track, dimension).some((entry) => entry.toLowerCase() === lower)) return dimension;
    }
    for (const dimension of DIMENSIONS) {
      if (this.coverage(track, phrase)[dimension]) return dimension;
    }
    return null;
  }

  // Which dimensions a text covers (the balance dots, §7.1).
  coverage(track, text) {
    const lower = ` ${text.toLowerCase()} `;
    const covered = { sound: false, playing: false, feel: false, style: false };
    const contains = (phrase) => {
      const escaped = phrase.toLowerCase().replace(/[.*+?^${}()|[\]\\]/g, "\\$&");
      return new RegExp(`(?<![\\w-])${escaped}(?![\\w-])`).test(lower);
    };
    for (const dimension of DIMENSIONS) {
      if (this.phrases(track, dimension).some(contains)) covered[dimension] = true;
    }
    for (const dimension of DIMENSIONS) {
      if (covered[dimension]) continue;
      if (this.lexicon.dimensions[dimension].some(contains)) covered[dimension] = true;
    }
    if (!covered.style && /(?<![\w-])(?:19)?\d0s(?![\w-])/.test(lower)) covered.style = true;
    return covered;
  }

  // Chips for a description written as comma-separated phrases (suggestions, guide examples, variations): short
  // phrases whose dimension Sideman recognises. Longer free text stays plain text.
  chipsFor(track, text) {
    return text
      .split(",")
      .map((phrase) => phrase.trim())
      .filter((phrase) => phrase && phrase.split(/\s+/).length <= 5)
      .map((phrase) => ({ phrase, dimension: this.dimensionOf(track, phrase) }))
      .filter((chip) => chip.dimension !== null);
  }

  // Alternatives for a chip: the other phrases of its dimension for the instrument.
  alternatives(track, chip) {
    return this.phrases(track, chip.dimension).filter((phrase) => phrase.toLowerCase() !== chip.phrase.toLowerCase());
  }

  // Suggestions for an instrument; with a caption, ranked by how well each fits the families the caption names.
  rankedSuggestions(track, caption) {
    const set = this.suggestions.get(track);
    if (!caption) return set;
    const scores = this.familyScores(caption);
    return set
      .map((suggestion, index) => ({
        suggestion,
        index,
        score: suggestion.families.reduce((sum, family, rank) => sum + (scores[family] ?? 0) / (rank + 1), 0),
      }))
      .sort((a, b) => b.score - a.score || a.index - b.index)
      .map((entry) => entry.suggestion);
  }

  familyScores(caption) {
    const lower = caption.toLowerCase();
    const scores = {};
    for (const [family, words] of Object.entries(this.families)) {
      scores[family] = words.reduce((sum, word) => {
        const escaped = word.replace(/[.*+?^${}()|[\]\\]/g, "\\$&");
        return sum + (new RegExp(`(?<![\\w-])${escaped}(?![\\w-])`).test(lower) ? 1 : 0);
      }, 0);
    }
    return scores;
  }

  // The first style words of a caption, in the order they appear (the style chip, §6.5).
  styleWords(caption) {
    const lower = caption.toLowerCase();
    const found = [];
    for (const word of this.lexicon.styleWords) {
      const escaped = word.replace(/[.*+?^${}()|[\]\\]/g, "\\$&");
      const match = new RegExp(`(?<![\\w-])${escaped}(?![\\w-])`).exec(lower);
      if (match) found.push({ word, index: match.index });
    }
    return found.sort((a, b) => a.index - b.index).map((entry) => entry.word);
  }
}

export async function loadContent(spec, base) {
  const read = async (name) => {
    const response = await fetch(new URL(name, base));
    if (!response.ok) throw new Error(`Cannot read ${name}: ${response.status}`);
    return response.json();
  };
  const [suggestions, lexicon] = await Promise.all([read("content/suggestions.json"), read("content/lexicon.json")]);
  return new Content(spec, suggestions, lexicon);
}
