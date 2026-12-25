// The cross-platform sync (Google Drive) in the browser game (docs/in-game-launcher.md, step 7).
//
//   node tools/webtest/sync_test.mjs <build-web dir> <ROM.z64> <fake Google URL> [--shots DIR]
//
// port/tests/test_web_sync.py runs it beside a stand-in for Google on 127.0.0.1
// (fake_google.py, CORS added as Google's), which already knows the refresh tokens
// rt-web-a and rt-web-b. Two browser contexts are two browsers, each with its own
// IndexedDB:
//   a. device A, signed in (its .gevr-sync/google.txt) with PlayerName=Web Agent A:
//      PLAY, and the launch syncs on its own thread ("sync: launch: ... (web)"), the
//      page's thread never sending HTTP; its record and its ROM go up (the ROM in
//      4 MiB pieces, the session's address from X-GUploader-UploadID, as Google hides
//      Location from a page);
//   b. device B, signed in, no name of its own: PLAY, and A's name is in its
//      goldeneye-vr.ini when the game starts;
//   c. B's page loaded again: the name was kept (IndexedDB).
//   d. device C, Drive slow (each request waits 2.5 s): while the launch syncs, the page's
//      thread keeps running (the frame loop starts at once: main.c runs the rest of the
//      start once the sync is done). The launch's budget (8 s, gevr_sync.cpp
//      launchBudgetMs) gives up on a Drive that slow: the game starts with C's own
//      settings, nothing written over;
//   e. C's page loaded again with Drive quick: that launch syncs, and the sync's files
//      are in place before the game reads them (A's name in C's goldeneye-vr.ini).
// The engine's lines come from ?debuglog=1. Exit 0 when every step held.
import { mkdirSync, writeFileSync } from 'node:fs';
import { createServer } from 'node:net';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import puppeteer from 'puppeteer-core';
import { probeFrames, serveBuild, sleep, waitUntil } from './timing.mjs';

const args = process.argv.slice(2);
const [buildDir, rom, fake] = args.filter((a, i) => !a.startsWith('--') && args[i - 1] !== '--shots');
const shots = args.includes('--shots') ? args[args.indexOf('--shots') + 1] : null;
if (!buildDir || !rom || !fake) { console.error('usage: sync_test.mjs <build-web dir> <ROM.z64> <fake Google URL> [--shots DIR]'); process.exit(2); }
const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..', '..');
const CHROME = process.env.GEVR_CHROME || (process.platform === 'win32'
  ? 'C:/Program Files/Google/Chrome/Application/chrome.exe' : 'google-chrome');   // Linux: the one on PATH
const ROM_SIZE = 12582912;

const freePort = () => new Promise((ok) => { const s = createServer(); s.listen(0, () => { const p = s.address().port; s.close(() => ok(p)); }); });

let failed = 0;
// a failed check prints the open page's last engine lines (what led up to it)
let lastLines = null;
const pages = [];
// every frame's chatter, and the icons a local page has none of
const NOISE = /menubg: |audio queue: |menu-pump: |frame \d+ presented|status of 404|Manifest fetch/;
const check = (ok, what) => {
  console.log((ok ? 'PASS ' : 'FAIL ') + what);
  if (!ok) {
    failed++;
    if (lastLines) console.log(lastLines.filter((l) => !NOISE.test(l)).slice(-40).map((l) => '    | ' + l.slice(0, 220)).join(String.fromCharCode(10)));
  }
};

const env = { GEVR_GOOGLE_CLIENT_ID: 'test-client', GEVR_GOOGLE_CLIENT_SECRET: 'test-secret',
              GEVR_GOOGLE_OAUTH_URL: fake, GEVR_GOOGLE_API_URL: fake,
              GEVR_FRIENDS_URL: 'http://127.0.0.1:9/v1' };   // not the real service
const query = '?debuglog=1&lobby=http://127.0.0.1:9/v1/lobbies' +
  Object.entries(env).map(([k, v]) => '&env=' + encodeURIComponent(k + '=' + v)).join('');

const port = await freePort();
const server = await serveBuild(ROOT, buildDir, port);
const browser = await puppeteer.launch({
  executablePath: CHROME, headless: 'new', protocolTimeout: 900000,   // a slow machine's answer. On Windows on Arm give GEVR_CHROME a native browser (Edge): x64 Chrome, translated, hung here in most runs, Edge in none of 6
 
  args: ['--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--autoplay-policy=no-user-gesture-required',
         '--mute-audio'],   // owner, 2026-12-04: tests make no sound on the desktop
});

const fakeState = async () => (await fetch(fake + '/__state')).json();

// one browser's page: its lines, the files it holds
async function open(ctx) {
  const page = await ctx.newPage();
  page.setDefaultNavigationTimeout(300000);   // a slow machine
  await page.setViewport({ width: 1280, height: 800 });
  const lines = [];
  page.on('pageerror', (e) => lines.push('PAGEERROR ' + e.message));
  page.on('console', (m) => lines.push(m.text()));
  // a failed load names its address (the console's line does not)
  page.on('response', (r) => { if (r.status() >= 400) lines.push(`HTTP ${r.status()} ${r.url()}`); });
  page.on('requestfailed', (r) => lines.push(`REQUESTFAILED ${r.url()} ${(r.failure() || {}).errorText || ''}`));
  lastLines = lines;
  // GEVR_WEBTEST_DUMP=<folder>: each page's console in a file there, at the end
  pages.push(lines);
  await page.goto(`http://localhost:${port}/${query}`, { waitUntil: 'load' });
  await page.waitForFunction(() => !!window.gevrTestFs, { timeout: 60000 });
  const line = (re) => lines.find((l) => re.test(l));
  const waitLine = (re, ms) => waitUntil(() => !!line(re), ms);
  const read = (path) => page.evaluate((p) => { try { return window.gevrTestFs.readFile(p, { encoding: 'utf8' }); } catch (_e) { return null; } }, path);
  const shot = async (name) => { if (shots) { mkdirSync(shots, { recursive: true }); await page.screenshot({ path: join(shots, name + '.png') }); } };
  return { page, lines, line, waitLine, read, shot };
}

// a browser signed in to the fake (its refresh token), its own settings, the ROM, PLAY
async function device(ctx, refresh, ini, waitPlay = true) {
  const d = await open(ctx);
  await d.page.evaluate((rt, text) => {
    const FS = window.gevrTestFs;
    try { FS.mkdir('/data/.gevr-sync'); } catch (_e) {}
    FS.writeFile('/data/.gevr-sync/google.txt', `refresh=${rt}\nemail=bond@example.com\n`);
    if (text) FS.writeFile('/data/goldeneye-vr.ini', text);
  }, refresh, ini);
  await (await d.page.$('#rom-file-input')).uploadFile(rom);
  await d.page.waitForFunction(() => !document.getElementById('btn-play').disabled, { timeout: 60000 }).catch(() => {});
  // the click's handler runs main: with waitPlay false, not waited on (a blocked page thread)
  const play = d.page.click('#btn-play');
  if (waitPlay) await play;
  else play.catch(() => {});
  return d;
}
const noPageHttp = (d) => !d.line(/HTTP on the page's thread/);
const errors = (d) => d.lines.filter((l) => l.startsWith('PAGEERROR'));

try {
  // a
  const ctxA = await browser.createBrowserContext();
  const a = await device(ctxA, 'rt-web-a', '[VR]\nPlayerName=Web Agent A\n');
  check(await a.waitLine(/sync: launch: .*\(web\)/, 60000), 'a. the launch syncs, as a browser: ' + (a.line(/sync: /) || 'no sync line'));
  check(await a.waitLine(/sync: .*other devices, \d+ settings and/, 30000), 'a. it finishes: ' + (a.line(/other devices, \d+ settings/) || 'no summary'));
  check(await waitUntil(async () => (await fakeState()).files.some((f) => f.role === 'record' && /Web Agent A/.test(f.text || '')), 30000),
    "a. A's record on Drive has its name");
  const romUp = await waitUntil(async () => (await fakeState()).files.some((f) => f.size === ROM_SIZE), 240000);
  const st = await fakeState();
  check(romUp, `a. A's ROM went up whole (${st.pieces} pieces; files: ` +
    st.files.map((f) => `${f.role}:${f.size}`).join(', ') + ')');
  check(st.uploadIds > 0, `a. its session's address came from X-GUploader-UploadID (${st.uploadIds} pieces by it)`);
  check(noPageHttp(a), "a. no HTTP on the page's thread");
  check(errors(a).length === 0, 'a. no page errors: ' + errors(a).slice(0, 3).join(' | '));
  await a.shot('a-device');
  await ctxA.close();

  // b
  const ctxB = await browser.createBrowserContext();
  const b = await device(ctxB, 'rt-web-b', '');
  check(await b.waitLine(/sync: .*from your other devices/, 60000), 'b. B takes settings from A: ' +
    (b.line(/sync: .*other devices/) || b.line(/sync: /) || 'no sync line'));
  check(await b.waitLine(/menu-pump: after menu=/, 60000), 'b. the game starts');
  const iniB = await b.read('/data/goldeneye-vr.ini');
  check(/PlayerName=Web Agent A/.test(iniB || ''), "b. A's name is B's: " + ((iniB || '').match(/PlayerName=.*/) || ['none'])[0]);
  check(noPageHttp(b), "b. no HTTP on the page's thread");
  check(errors(b).length === 0, 'b. no page errors: ' + errors(b).slice(0, 3).join(' | '));
  await sleep(25000);   // app.js stores /data in IndexedDB every 15 s while the game runs
  await b.page.close();

  // c
  const c = await open(ctxB);
  const iniC = await c.read('/data/goldeneye-vr.ini');
  check(/PlayerName=Web Agent A/.test(iniC || ''), "c. loaded again, B kept A's name: " + ((iniC || '').match(/PlayerName=.*/) || ['none'])[0]);
  await ctxB.close();

  // d
  await fetch(fake + '/__slow?ms=2500');
  const ctxD = await browser.createBrowserContext();
  const d = await device(ctxD, 'rt-web-c', '', false);
  // from main's start, where the sync held the thread, and over before the launch's 8 s are
  await d.waitLine(/calling main/, 60000);
  const frames = await probeFrames(d.page, 5000);
  const synced = d.line(/sync: (could not|.*other devices)/);
  check(!synced, 'd. the probes ran while the slow launch synced: ' + (synced || 'still syncing'));
  check(frames.free, `d. the page's thread ran while Drive was slow: ${frames.text}`);
  check(await d.waitLine(/sync: could not reach the store/, 60000), 'd. the slow launch gives up at its budget: ' +
    (d.line(/sync: could not|sync: .*other devices/) || d.line(/sync: /) || 'no sync line'));
  await fetch(fake + '/__slow?ms=0');
  check(await d.waitLine(/menu-pump: after menu=/, 90000), 'd. the game starts after it');
  await sleep(3000);
  const iniD = await d.read('/data/goldeneye-vr.ini');
  check(!/PlayerName=Web Agent A/.test(iniD || ''), "d. that launch changed nothing (C's own name): " +
    ((iniD || '').match(/PlayerName=.*/) || ['none'])[0]);
  check(errors(d).length === 0, 'd. no page errors: ' + errors(d).slice(0, 3).join(' | '));
  await d.page.close();
  // the probe itself: a page held as the sync would hold it, one 2.5 s request after another, is caught
  const held = await ctxD.newPage();
  const idle = await probeFrames(held, 2000);
  await held.evaluate(() => {
    const until = performance.now() + 9000;
    const request = () => {
      const t = performance.now() + 2500;
      while (performance.now() < t) {}
      if (performance.now() < until) setTimeout(request, 0);
    };
    setTimeout(request, 0);
  });
  const busy = await probeFrames(held, 6000);
  check(idle.free && !busy.free, `d. a page's thread held for each request is caught: idle ${idle.text}, held ${busy.text}`);
  await held.close();

  // e
  const e = await device(ctxD, 'rt-web-c', '');
  check(await e.waitLine(/sync: .*from your other devices/, 120000), 'e. the next launch syncs: ' +
    (e.line(/sync: .*other devices/) || e.line(/sync: /) || 'no sync line'));
  check(await e.waitLine(/menu-pump: after menu=/, 90000), 'e. the game starts after it');
  await sleep(3000);
  const iniE = await e.read('/data/goldeneye-vr.ini');
  check(/PlayerName=Web Agent A/.test(iniE || ''), "e. the sync's settings were read, not written over: " +
    ((iniE || '').match(/PlayerName=.*/) || ['none'])[0]);
  check(errors(e).length === 0, 'e. no page errors: ' + errors(e).slice(0, 3).join(' | '));
  await ctxD.close();
} catch (e) {
  check(false, 'the run: ' + (e && e.stack || e));
} finally {
  await browser.close();
  server.kill();
  if (process.env.GEVR_WEBTEST_DUMP) {
    mkdirSync(process.env.GEVR_WEBTEST_DUMP, { recursive: true });
    pages.forEach((ls, i) => writeFileSync(join(process.env.GEVR_WEBTEST_DUMP, `page-${i + 1}.log`), ls.join(String.fromCharCode(10))));
  }
}
console.log(failed ? `FAIL: ${failed} checks` : 'PASS: the browser game syncs through Google Drive');
process.exit(failed ? 1 : 0);
