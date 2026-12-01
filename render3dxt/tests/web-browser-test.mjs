// web-browser-test.mjs - tests/smoke_test.c in a BROWSER, for the GPU
// renderer's WebGL 2 path (node, which runs the other web tests, has no
// WebGL). Built by CMakeLists.txt as render3dxt_smoke_browser.js in an
// Emscripten build folder:
//
//   node tests/web-browser-test.mjs <build-web folder>
//
// Serves the folder on 127.0.0.1, opens a page that runs the test in
// headless Chromium (Playwright; CHROMIUM_PATH names another Chromium or
// Chrome), and prints what the test prints. Chromium draws WebGL with
// SwiftShader when it has no graphics card, so RENDER3DXT_REQUIRE_GPU=1
// (passed into the page) makes "no GPU" a failure. Exits with the test's
// status: 0 only for a run that ended with "smoke: N checks, 0 failed".
import http from "node:http";
import fs from "node:fs";
import path from "node:path";
import { createRequire } from "node:module";

const dir = path.resolve(process.argv[2] || ".");
const script = "render3dxt_smoke_browser.js";
if (!fs.existsSync(path.join(dir, script))) {
  console.error(`web-browser-test: no ${script} in ${dir}`);
  process.exit(2);
}
const require = createRequire(import.meta.url);
let chromium;
for (const name of ["playwright", "playwright-core"]) {
  try { ({ chromium } = require(name)); break; } catch (e) { /* the next */ }
}
if (!chromium) {
  console.error("web-browser-test: Playwright is not installed (npm install playwright-core)");
  process.exit(2);
}

const requireGpu = process.env.RENDER3DXT_REQUIRE_GPU === "1";
const page = `<!doctype html><meta charset="utf-8"><title>render3dxt smoke</title>
<script>
var Module = {
  preRun: [function () { ENV.RENDER3DXT_REQUIRE_GPU = ${requireGpu ? '"1"' : '"0"'}; }],
  print: function (t) { console.log(t); },
  printErr: function (t) { console.log(t); },
  onExit: function (code) { window.__exit = code; }
};
window.addEventListener("error", function (e) { console.log("PAGE ERROR " + e.message); window.__exit = 99; });
</script>
<script src="${script}"></script>`;
const types = { ".js": "text/javascript", ".wasm": "application/wasm", ".html": "text/html" };
const server = http.createServer((req, res) => {
  const name = decodeURIComponent(new URL(req.url, "http://x").pathname).replace(/^\/+/, "");
  if (name === "" || name === "index.html") {
    res.writeHead(200, { "Content-Type": "text/html" });
    res.end(page);
    return;
  }
  const file = path.join(dir, path.basename(name));
  if (!fs.existsSync(file)) { res.writeHead(404); res.end(); return; }
  res.writeHead(200, { "Content-Type": types[path.extname(file)] || "application/octet-stream" });
  fs.createReadStream(file).pipe(res);
});
await new Promise((ok) => server.listen(0, "127.0.0.1", ok));
const url = `http://127.0.0.1:${server.address().port}/`;

const browser = await chromium.launch({
  executablePath: process.env.CHROMIUM_PATH || undefined,
  args: ["--use-angle=swiftshader", "--enable-unsafe-swiftshader", "--ignore-gpu-blocklist"],
});
let last = "", exit = 1;
try {
  const tab = await browser.newPage();
  tab.on("console", (m) => { const t = m.text(); last = t.startsWith("smoke:") ? t : last; console.log(t); });
  await tab.goto(url);
  await tab.waitForFunction(() => window.__exit !== undefined, null, { timeout: 15 * 60 * 1000, polling: 500 });
  exit = await tab.evaluate(() => window.__exit);
} finally {
  await browser.close();
  server.close();
}
const clean = /^smoke: \d+ checks, 0 failed$/.test(last);
console.log(`web-browser-test: exit ${exit}, ${clean ? "clean" : "NOT clean"}`);
process.exit(exit === 0 && clean ? 0 : 1);
