// The "How to describe a part" guide (§7.5): a slide-over for the selected instrument, with the tiles as a switcher.

import { h, icon, append } from "../dom.js";
import { DIMENSIONS } from "../content.js";

export function openGuide(app, opener) {
  const spec = app.spec;
  if (!app.state.describe.instrument) {
    app.state.describe.instrument = app.content.instruments[0].track;
  }
  app.slideOver.open("guide", spec.text("ui.guide.title"), (body) => build(app, body), opener);
}

function build(app, body) {
  const spec = app.spec;
  const track = app.state.describe.instrument;
  const instrument = app.content.instrument(track);
  const switcher = h("div", { class: "guide-tiles", role: "radiogroup", "aria-label": "Instrument" },
    app.content.instruments.map((entry) => {
      const tile = h("button", { type: "button", role: "radio", class: `mini-tile${entry.track === track ? " selected" : ""}`,
        "aria-checked": String(entry.track === track) }, icon(entry.icon));
      app.tooltips.bind(tile, "tip.describe.instrument", { Instrument: entry.name });
      tile.addEventListener("click", () => {
        app.chooseInstrument(entry.track);
        app.slideOver.rebuild();
      });
      return tile;
    }));
  const lines = DIMENSIONS.map((dimension) => {
    const examples = app.content.phrases(track, dimension).slice(0, 3).map((phrase) => `“${phrase}”`).join(", ");
    return h("li", { class: `guide-line dim-${dimension}` }, h("span", { class: "dot lit" }), spec.text(`ui.guide.${dimension}Line`, { examples }));
  });
  const list = (ids) => h("ul", { class: "guide-list" }, ids.map((id) => h("li", {}, spec.text(id))));
  const pairs = app.content.guidePairs.get(track).map((pair) => {
    const specific = h("button", { type: "button", class: "guide-specific" }, pair.specific);
    app.tooltips.bind(specific, "tip.guide.example");
    specific.addEventListener("click", () => {
      app.loadText(pair.specific);
      app.update();
    });
    return h("div", { class: "guide-pair" }, h("s", { class: "guide-vague" }, pair.vague), h("span", { class: "guide-arrow", "aria-hidden": "true" }, "→"), specific);
  });
  append(body,
    h("div", { class: "guide-instrument" }, instrument.name),
    switcher,
    h("p", { class: "guide-intro" }, spec.text("ui.guide.intro")),
    h("ul", { class: "guide-dimensions" }, lines),
    h("h3", { class: "section-heading" }, spec.text("ui.guide.worksWell")),
    list(["ui.guide.works1", "ui.guide.works2", "ui.guide.works3", "ui.guide.works4"]),
    h("h3", { class: "section-heading" }, spec.text("ui.guide.avoid")),
    list(["ui.guide.avoid1", "ui.guide.avoid2", "ui.guide.avoid3", "ui.guide.avoid4"]),
    h("h3", { class: "section-heading" }, spec.text("ui.guide.examples")),
    pairs,
    h("p", { class: "guide-footer secondary" }, spec.text("ui.guide.footer")));
}
