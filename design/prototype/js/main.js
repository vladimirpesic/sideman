// Boots the prototype: reads the specification, the design values, the content and the fixtures, then opens the
// first project. Serve the repository root (python3 -m http.server) and open /design/prototype/.

import { Spec } from "./spec.js";
import { loadContent } from "./content.js";
import { Fixtures } from "./audio.js";
import { loadIcons, h } from "./dom.js";
import { App } from "./app.js";
import { Harness } from "./harness.js";

const here = new URL(".", import.meta.url);
const prototype = new URL("../", here);
const design = new URL("../", prototype);
const repository = new URL("../", design);

async function json(url) {
  const response = await fetch(url);
  if (!response.ok) throw new Error(`Cannot read ${url.pathname}: ${response.status}`);
  return response.json();
}

async function boot() {
  const root = document.getElementById("root");
  const [spec, tokens, manifest] = await Promise.all([
    Spec.load(new URL("UX_SPEC.md", design)),
    json(new URL("tokens.json", design)),
    json(new URL("engine/models/manifest.json", repository)),
  ]);
  const fixtures = new Fixtures(new URL("fixtures/", repository));
  const [content] = await Promise.all([loadContent(spec, prototype), fixtures.load(), loadIcons(tokens, design)]);
  let harness = null;
  const app = new App({
    spec, tokens, content, fixtures, manifest,
    harnessLog: (text) => harness?.logAnnouncement(text),
    logHostAction: (text) => harness?.logHostAction(text),
  });
  spec.os = app.state.env.os;
  harness = new Harness(app);
  harness.mount(root);
  await harness.openProject("funk_01", "Bass");
  app.state.setup.tourDone = true;
  app.boot({ filesPresent: true });
  window.sideman = { app, harness };
  await applyParameters(app, harness);
}

// URL parameters for reference screenshots (tools/design/export_reference.py):
//   ?list         writes the states of "Jump to a state" as JSON into the page
//   ?state=LABEL  jumps to that state; &view=window shows only Sideman's window; &theme=light; &size=WxH
// When the state is in place, the body gets data-ready="true".
async function applyParameters(app, harness) {
  const parameters = new URLSearchParams(window.location.search);
  if (parameters.has("list")) {
    document.body.append(h("pre", { id: "states" }, JSON.stringify(harness.scenarioList())));
    document.body.dataset.ready = "true";
    return;
  }
  if (parameters.get("view") === "window") document.body.classList.add("window-only");
  const size = /^(\d+)x(\d+)$/.exec(parameters.get("size") ?? "");
  if (size) harness.setSize(Number(size[1]), Number(size[2]));
  const state = parameters.get("state");
  if (state) await harness.runScenario(state);
  if (parameters.get("theme")) app.state.settings.theme = parameters.get("theme");
  app.update();
  // Let entrance animations (at most 400 ms, design/tokens.json) and audio decoding settle before a screenshot.
  await new Promise((resolve) => setTimeout(resolve, 1500));
  app.render();
  document.body.dataset.ready = "true";
}

boot().catch((error) => {
  console.error(error);
  const root = document.getElementById("root");
  root.replaceChildren(h("div", { class: "h-boot-error" },
    h("h1", {}, "The prototype could not start"),
    h("p", {}, String(error.message ?? error)),
    h("p", {}, "Serve the repository root with python3 -m http.server and open http://localhost:8000/design/prototype/.")));
});
