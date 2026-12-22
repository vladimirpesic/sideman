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
}

boot().catch((error) => {
  console.error(error);
  const root = document.getElementById("root");
  root.replaceChildren(h("div", { class: "h-boot-error" },
    h("h1", {}, "The prototype could not start"),
    h("p", {}, String(error.message ?? error)),
    h("p", {}, "Serve the repository root with python3 -m http.server and open http://localhost:8000/design/prototype/.")));
});
