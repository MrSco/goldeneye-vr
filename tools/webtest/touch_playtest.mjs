// The browser build on a phone, played by touch (docs/in-game-launcher.md, step 2).
//
//   node tools/webtest/touch_playtest.mjs <build-web dir> <ROM.z64> [--wasm64] [--portrait] [--shots DIR]
//
// Serves the build with COOP/COEP (tools/serve_web.py), opens it in headless Chrome as a
// phone held sideways (touch, a coarse pointer, an iPhone's user agent) and, unless
// --wasm64, with ?compat=1: the 32-bit-memory build Safari gets. Then, by touch alone
// after the launcher's Return:
//   - the game's own touch controls show from the start (flat_touch.cpp asks the page);
//   - taps get through the intro to GoldenEye's logo (menu 4);
//   - a finger put down on the logo and lifted once the logo has gone on to the file
//     select by itself chooses nothing there: a tap chooses on its own screen;
//   - taps get through the intro to the file select (menu 5);
//   - a drag over a folder only moves the crosshair: still the file select;
//   - a tap on a folder opens it: the mode select (menu 6);
//   - Multiplayer, Online, Join with a Code and its box by taps: the page's keyboard field
//     takes the focus (app.js gevrKeyboard, the phone's keyboard), and what it types,
//     a Backspace, two letters selected and typed over, and Return included, joins the
//     code the field shows, once (?lobby= a dead address);
//   - PREVIOUS, Practice (Online's fifth row), its START tab: against bots on this machine, into play.
// --portrait: the phone held upright. The page turns the game sideways (app.js fit, style.css):
// the canvas is drawn landscape, and every touch below lands on the turned stage, so the same
// steps play through it; then a notch's safe area (a stand-in on the page's probe) pads the
// stage on its turned side.
// The front end's menu comes from the engine's menu-pump log lines (?debuglog=1).
// Exit 0 when every step held.
import { mkdirSync } from 'node:fs';
import { createServer } from 'node:net';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import puppeteer, { KnownDevices } from 'puppeteer-core';
import { serveBuild, sleep } from './timing.mjs';

const args = process.argv.slice(2);
const [buildDir, rom] = args.filter((a, i) => !a.startsWith('--') && args[i - 1] !== '--shots');
const wasm64 = args.includes('--wasm64');
const portrait = args.includes('--portrait');
// GEVR_WEBTEST_SHOTS: the shots' folder when the test runner starts it
const shots = args.includes('--shots') ? args[args.indexOf('--shots') + 1] : process.env.GEVR_WEBTEST_SHOTS || null;
if (!buildDir || !rom) { console.error('usage: touch_playtest.mjs <build-web dir> <ROM.z64> [--wasm64] [--shots DIR]'); process.exit(2); }
const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..', '..');
const CHROME = process.env.GEVR_CHROME || (process.platform === 'win32'
  ? 'C:/Program Files/Google/Chrome/Application/chrome.exe' : 'google-chrome');   // Linux: the one on PATH
const W = 844, H = 390;   // an iPhone 13 sideways, CSS pixels: the game's stage
// a point on the stage, on the screen: upright, the stage is turned a quarter clockwise
const toScreen = (x, y) => (portrait ? [Math.round(H - y), Math.round(x)] : [Math.round(x), Math.round(y)]);

const freePort = () => new Promise((ok) => { const s = createServer(); s.listen(0, () => { const p = s.address().port; s.close(() => ok(p)); }); });

let failed = 0;
const check = (ok, what) => { console.log((ok ? 'PASS ' : 'FAIL ') + what); if (!ok) failed++; };

const port = await freePort();
const server = await serveBuild(ROOT, buildDir, port);
const browser = await puppeteer.launch({
  executablePath: CHROME, headless: 'new', protocolTimeout: 900000,   // a slow machine's answer. On Windows on Arm give GEVR_CHROME a native browser (Edge): x64 Chrome, translated, hung here in most runs, Edge in none of 6
 
  args: ['--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--autoplay-policy=no-user-gesture-required',
         '--mute-audio'],   // owner, 2026-12-04: tests make no sound on the desktop
});
let menu = -1;
const lines = [];
try {
  const page = await browser.newPage();
  page.setDefaultNavigationTimeout(300000);   // a slow machine
  await page.emulate({ viewport: { width: portrait ? H : W, height: portrait ? W : H, deviceScaleFactor: 1, isMobile: true, hasTouch: true, isLandscape: !portrait },
    userAgent: KnownDevices['iPhone 13 landscape'].userAgent });
  page.on('pageerror', (e) => lines.push('PAGEERROR ' + e.message));
  page.on('console', (m) => {
    const t = m.text();
    lines.push(t);
    const mm = /menu-pump: after menu=(-?\d+)/.exec(t);
    if (mm) menu = +mm[1];
  });
  const shot = async (name) => { if (shots) { mkdirSync(shots, { recursive: true }); await page.screenshot({ path: join(shots, name + '.png') }); } };
  const waitFor = async (pred, ms) => { const end = Date.now() + ms; while (Date.now() < end) { if (pred()) return true; await sleep(250); } return pred(); };
  const tap = (fx, fy) => page.touchscreen.tap(...toScreen(fx * W, fy * H));
  // a spot given as the PC tests give it (thousandths of a 16:9 window, the game's 4:3 picture
  // in its middle, 80 to 560 of 640), on the phone, where the 4:3 picture fills the height
  const PW = H * 4 / 3;
  const gameTap = (fx, fy) => page.touchscreen.tap(...toScreen((W - PW) / 2 + (fx * 640 - 80) / 480 * PW, fy * H));

  await page.goto(`http://localhost:${port}/?debuglog=1&lobby=http://127.0.0.1:9/v1/lobbies${wasm64 ? '' : '&compat=1'}`, { waitUntil: 'load' });
  const script = wasm64 ? 'gevr.js' : 'gevr-compat.js';
  check(await waitFor(() => lines.some((l) => l.includes('[web] loading ' + script)), 20000), 'the page loads ' + script);
  await page.waitForFunction(() => !!document.querySelector('#rom-file-input'), { timeout: 30000 });
  await sleep(3000);   // the module and IndexedDB
  await (await page.$('#rom-file-input')).uploadFile(rom);
  await page.waitForFunction(() => !document.getElementById('btn-play').disabled, { timeout: 60000 });
  const play = await page.$('#btn-play');
  const box = await play.boundingBox();
  await page.touchscreen.tap(box.x + box.width / 2, box.y + box.height / 2);
  check(await waitFor(() => lines.some((l) => /calling main/.test(l)), 30000), 'PLAY starts the game');
  if (portrait) {
    await sleep(3000);
    const g = await page.evaluate(() => {
      const st = document.getElementById('stage').getBoundingClientRect(), cv = document.getElementById('canvas');
      return { stageW: Math.round(st.width), stageH: Math.round(st.height), bufW: cv.width, bufH: cv.height, cssW: cv.clientWidth, cssH: cv.clientHeight };
    });
    check(g.stageW === H && g.stageH === W && g.cssW === W && g.cssH === H && g.bufW > g.bufH,
      'upright: the stage turned sideways, the game drawn landscape: ' + JSON.stringify(g));
    check(lines.some((l) => /upright: the game turned sideways/.test(l)), 'and the log says so');
  }
  await sleep(15000);   // the launcher
  await shot('1-launcher');
  // the launcher's START (it goes once the launcher is in the game: step 5); again if the launcher was not up yet
  let shown = false;
  for (let i = 0; i < 3 && !shown; i++) {
    await page.keyboard.press('Enter');
    shown = await waitFor(() => lines.some((l) => l.includes("touch: a touch screen's browser, controls shown")), 20000);
  }
  check(shown,
    'the touch controls show without a finger first');
  // the intro: a tap anywhere is A, up to GoldenEye's logo (menu 4)
  for (let i = 0; i < 40 && menu !== 4 && menu !== 5; i++) { await tap(0.5, 0.5); await waitFor(() => menu === 4 || menu === 5, 1500); }
  check(menu === 4, `taps reach GoldenEye's logo (menu ${menu})`);
  // A tap chooses on the screen it was made on (flat_touch.cpp flatTouchScreen). The logo goes
  // on to the file select by itself (front.c interface_menu04_goldeneyelogo), and a tap made on
  // it just then put its A (120 ms after the lift) into the file select's first frame, where
  // the cursor starts on folder 1: it opened (this test's upright run, 3 of 3 under load). A
  // finger put down on the logo and lifted once the file select is up chooses nothing there:
  // no A from it (the game logs each tap's A), and still the file select.
  if (menu === 4) {
    const from = lines.length;
    await page.touchscreen.touchStart(...toScreen(0.5 * W, 0.5 * H));
    const toFiles = await waitFor(() => menu === 5, 30000);
    await sleep(400);
    await page.touchscreen.touchEnd();
    await sleep(1500);
    const chose = lines.slice(from).filter((l) => l.includes('touch: a tap chooses'));
    check(toFiles && menu === 5 && !chose.length,
      `a finger put down on the logo and lifted on the file select chooses nothing there (menu ${menu}${chose.length ? ', ' + chose[0] : ''})`);
  }
  for (let i = 0; i < 10 && menu !== 5; i++) { await tap(0.5, 0.5); await sleep(1500); }
  await shot('2-file-select');
  check(menu === 5, 'taps reach the file select');
  // a drag across the first folder: the crosshair follows, nothing is chosen
  await page.touchscreen.touchStart(...toScreen(0.36 * W, 0.85 * H));
  for (let i = 1; i <= 10; i++) { await page.touchscreen.touchMove(...toScreen((0.36 - 0.05 * i / 10) * W, (0.85 - 0.26 * i / 10) * H)); await sleep(40); }
  await page.touchscreen.touchEnd();
  await sleep(2500);
  await shot('3-after-drag');
  check(menu === 5, 'a drag only moves the crosshair (still the file select)');
  // a tap on the first folder opens it
  const tapFrom = lines.length;
  await tap(0.31, 0.59);
  check(await waitFor(() => menu === 6, 30000), 'a tap on a folder opens it (the mode select)');
  check(lines.slice(tapFrom).some((l) => l.includes('touch: a tap chooses (screen 5)')), "and the game logs that tap's A (the logo's check above reads it)");
  await shot('4-folder');
  // the Online folder's code box (port/tests/test_online_folder.py's spots), by taps
  await gameTap(0.490, 0.780);   // Multiplayer
  await sleep(2000);
  await shot('4b-after-multiplayer');
  await gameTap(0.452, 0.724);   // Online Multiplayer (Multiplayer's first page: GE32's three big rows, its second)
  check(await waitFor(() => lines.some((l) => l.includes('online: folder open')), 30000), 'taps open the Online folder');
  await sleep(1000);
  await gameTap(0.300, 0.570);   // Join with a Code (the Online page's fourth row)
  await sleep(1500);
  await gameTap(0.300, 0.388);   // its box
  await page.waitForFunction(() => window.gevrKeyboardShown && window.gevrKeyboardShown(), { timeout: 20000 }).catch(() => {});
  await shot('5-typing');
  check(await page.evaluate(() => window.gevrKeyboardShown && window.gevrKeyboardShown()),
    "the box takes the page's keyboard field (the phone's keyboard)");
  await page.keyboard.type('abcd23456', { delay: 60 });
  await page.keyboard.press('Backspace');
  await sleep(300);
  // a mistyped pair selected and typed over (found in review: the batch of Backspaces and the
  // new text reached the game's box out of order, and it joined another code)
  await page.evaluate(() => document.getElementById('gevr-keyboard').setSelectionRange(2, 4));
  await page.keyboard.type('xy', { delay: 120 });
  await sleep(300);
  await page.keyboard.press('Enter');
  if (process.env.TOUCH_DEBUG) {
    console.log(await page.evaluate(() => JSON.stringify({ v: document.getElementById('gevr-keyboard').value, active: document.activeElement && document.activeElement.id })));
    console.log(lines.slice(-25).join(String.fromCharCode(10)));
  }
  check(await waitFor(() => lines.some((l) => l.includes('online: join ABXY2345')), 30000),
    'what it types, a Backspace, a selection typed over and Return joins the code the field shows: ' +
    (lines.find((l) => l.includes('online: join')) || 'no join'));
  await page.waitForFunction(() => !window.gevrKeyboardShown(), { timeout: 20000 }).catch(() => {});
  check(await page.evaluate(() => !window.gevrKeyboardShown()), 'and the keyboard goes once the box is done');
  // Practice in the browser (platform parity): PREVIOUS (the code's join fails, no lobby
  // service), Practice (the Online page's fifth row), its START tab: bots on this machine, into play
  await sleep(3000);
  await gameTap(0.797, 0.848);   // the folder's PREVIOUS: the Online page
  await sleep(1200);
  await gameTap(0.290, 0.630);   // Practice (test_online_folder.py MAIN['practice'])
  await sleep(1500);
  await shot('6-practice');
  await gameTap(0.810, 0.260);   // the START tab
  const inPlay = await waitFor(() => lines.some((l) => l.includes('round: loaded, into play')), 45000);
  check(inPlay, 'Practice by touch: against bots, into play: ' + (lines.find((l) => l.includes('practice:')) || 'no practice'));
  // the stage loads once: a wait on the page's thread in the loading screen restarted the load
  // over and over, without an error (gevr_loading.cpp fadeTo)
  const from = lines.findIndex((l) => l.includes('practice: start'));
  const loads = lines.slice(from).filter((l) => l.includes('stage: front-load')).length;
  check(loads === 1, `the stage loaded once (${loads} front-loads)`);
  if (!inPlay) {
    console.log([...new Set(lines.slice(from).filter((l) => !/gunpreload|^LOG\|(font|dyn|model|spawn|left buffer|n64 magazine):/.test(l)))]
      .slice(0, 120).join(String.fromCharCode(10)));
  }
  await sleep(4000);
  await shot('7-practice-match');
  if (portrait) {
    // a notch: the screen's top inset (upright) pads the turned stage's left side
    const pad = await page.evaluate(() => {
      document.getElementById('safe-probe').style.padding = '47px 0px 34px 0px';
      window.gevrFit();
      const cs = getComputedStyle(document.getElementById('stage'));
      return [cs.paddingTop, cs.paddingRight, cs.paddingBottom, cs.paddingLeft].join(' ');
    });
    await sleep(1500);
    check(pad === '0px 34px 0px 47px', 'a notch upright: the turned stage keeps clear of it (top inset on its left): ' + pad);
    await shot('8-portrait-notch');
  }
  // the tab's title names the lobby, as GE32's does (flat_window.cpp, web_host.c gevrWebSetTitle)
  const tabTitle = await page.title();
  check(/^GoldenEye VR practice - \d\/\d - [^-]+ - [^-]+( - (warmup|starting in \d+ s))?$/.test(tabTitle), 'the tab names the lobby: ' + tabTitle);
} catch (e) {
  check(false, 'no error: ' + e.message);
} finally {
  await browser.close();
  server.kill();
}
console.log(failed ? `${failed} step(s) failed` : 'all steps passed');
process.exit(failed ? 1 : 0);
