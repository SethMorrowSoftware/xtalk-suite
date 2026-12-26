// web-browser-test.mjs - the browser half of mqttxt's tests in a web page.
//
//   node tests/web-browser-test.mjs URL [--seconds N] [--trust SPKI,...]
//
// tools/run-engine-tests.py --web starts this: it has the brokers running
// and serves OXT-Beyond's Stack Player with the test stack on 127.0.0.1;
// URL is the player's page with ?stack= naming that stack. This file opens
// the page in headless Chromium (Playwright; CHROMIUM_PATH names another
// Chromium or Chrome) and prints every line the page writes to its
// console, until the stack's last line ("MQTTXT SUMMARY passed failed") or
// until the time is up. The runner reads the lines; this file judges
// nothing but whether the run came to its end.
//
// --trust lists public keys (base64 SHA-256 of the SubjectPublicKeyInfo)
// whose certificates Chromium is to accept: the test broker's own, made
// for the run, so that wss:// to it works while a certificate from any
// other authority is still refused. Chromium honours that list only with
// a profile folder of its own, which is made here and removed afterwards.
//
// Exit status: 0 the summary line was printed, 3 the time ran out, 2 the
// browser could not be started.
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { createRequire } from "node:module";

const args = process.argv.slice(2);
const url = args[0];
let seconds = 600;
let trust = "";
for (let i = 1; i < args.length; i++) {
  if (args[i] === "--seconds") seconds = Number(args[++i]);
  else if (args[i] === "--trust") trust = args[++i];
}
if (!url || !/^http:\/\/127\.0\.0\.1:\d+\//.test(url) || !(seconds > 0)) {
  console.error("usage: node web-browser-test.mjs http://127.0.0.1:PORT/... [--seconds N] [--trust SPKI,...]");
  process.exit(2);
}

const require = createRequire(import.meta.url);
let chromium;
for (const name of ["playwright", "playwright-core"]) {
  try { ({ chromium } = require(name)); break; } catch (e) { /* the next */ }
}
if (!chromium) {
  console.error("web-browser-test: Playwright is not installed (npm install playwright)");
  process.exit(2);
}

const profile = fs.mkdtempSync(path.join(os.tmpdir(), "mqttxt-chromium-"));
const flags = [];
if (trust) flags.push("--ignore-certificate-errors-spki-list=" + trust);
let context;
try {
  context = await chromium.launchPersistentContext(profile, {
    executablePath: process.env.CHROMIUM_PATH || undefined,
    args: flags,
  });
} catch (e) {
  console.error("web-browser-test: Chromium did not start: " + String(e && e.message || e).split("\n")[0]);
  fs.rmSync(profile, { recursive: true, force: true });
  process.exit(2);
}

let done = false;
let finish;
const finished = new Promise((ok) => { finish = ok; });
try {
  const tab = context.pages()[0] || await context.newPage();
  tab.on("console", (m) => {
    const text = m.text();
    console.log(text);
    if (/^MQTTXT SUMMARY \d+ \d+$/.test(text)) { done = true; finish(); }
  });
  tab.on("pageerror", (e) => console.log("PAGE ERROR " + String(e && e.message || e)));
  // answer and ask show as the page's dialogs: each is answered with its
  // default, so that a stray one cannot hold the run
  tab.on("dialog", (d) => { console.log("PAGE DIALOG " + d.message()); d.accept().catch(() => {}); });
  tab.on("crash", () => { console.log("PAGE CRASHED"); finish(); });
  await tab.goto(url);
  await Promise.race([finished, new Promise((ok) => setTimeout(ok, seconds * 1000))]);
} catch (e) {
  console.log("PAGE ERROR " + String(e && e.message || e).split("\n")[0]);
} finally {
  await context.close().catch(() => {});
  fs.rmSync(profile, { recursive: true, force: true });
}
console.log(done ? "web-browser-test: the run came to its end" : `web-browser-test: no summary line within ${seconds} s`);
process.exit(done ? 0 : 3);
