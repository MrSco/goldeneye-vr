// The browser page is the ROM and PLAY (docs/in-game-launcher.md, decision 6).
//
//   node tools/webtest/page_test.mjs <build-web dir> <ROM.z64> [--shots DIR]
//
// Serves the build with COOP/COEP (tools/serve_web.py) and opens it in headless Chrome:
//   a. the page's card has the ROM box and PLAY, nothing else to press: no lobby list,
//      code box, Quick Play, Join or Spectate (the game's Online folder has them);
//   b. ?join=CODE: PLAY says which game, the code cleaned (letters and digits, upper
//      case); before a ROM PLAY can't be pressed; after one, PLAY starts the game and the
//      game joins that code itself ("online: join CODE", the lobby a dead address,
//      asked for that code);
//   c. ?watch=CODE, the ROM kept from b (IndexedDB): PLAY is ready at once and the game
//      watches that code ("online: watch CODE");
//   d. no code: PLAY is just PLAY and the game joins nothing.
//   b, c: once PLAY hands the code over, the address loses ?join= / ?watch= (and keeps
//      the rest): a restart's reload (a match left) is plain PLAY, not the invite again.
//   e. the page's lobby commands, against a fake lobby service here whose first join
//      answers late: join A, leave (a cancel), join B. They run one at a time (B's
//      requests after A's join answered), and only B's JOINED reaches the game, naming
//      B's code: A's late answer would have been taken for B's.
//   e2. a host migration electing this tab: resume|code|ownerToken|maxPlayers|phase|players|name
//      (vr_menus.cpp gevrLobbyGameTick) says CREATED with the handed-over code and token, sends
//      the first heartbeat at once under that token (the count, the phase, the name), and the
//      game's next refresh is a heartbeat too, so the others' rejoins reach this tab. A join
//      asked before it and answered after is dropped (the resume is newer). As pc_lobby.cpp
//      and LobbyClient.java take it; the page had no resume, and the lobby died with the host.
//   f. the FACE page's photo picker (app.js gevrOpenPhotoPicker): asked with no click or
//      key on the page (a pad's A) it opens nothing and says so at once (-2: the game asks
//      for a click), never left waiting; asked just after one, the file chooser opens.
//   g. the game stops (web_host.c GEVR_WEB_TEST_CRASH): abort() and a WebAssembly trap
//      show the stop card ("GoldenEye VR stopped: ...", RELOAD, which reloads the page)
//      and open the log; a game that never draws opens the log by itself 25 s after PLAY
//      (not before), with Copy log (the whole log) and Hide; one that draws (d) does not.
//   h. controllers (made-up browser gamepads, which the game's SDL takes as real): none,
//      "Controller: press any button" and after 5 s "Not showing? Restart your browser";
//      a Corsair headset and an Xbox pad: the picker lists the pad only, and the game
//      takes the pad alone ("Controller ready: ..."); in the game the picker sits beside
//      Fullscreen. Auto takes a second pad too (split screen); picking the Xbox pad lets
//      the other go and passes a new one over ("... connected (not the chosen
//      controller)"); back to Auto takes it. Rumble goes to the pad the game names, and a
//      pad past the game's slots says "Controller seen, not picked up by the game".
//   i. the ROM: "Forget my ROM" takes it out of the browser (a reload finds none); a .zip
//      dropped anywhere on the page (the box lights up) gives the ROM in it: deflated
//      (DecompressionStream, then without it the page's own inflate, the same bytes),
//      stored (a byte-swapped .n64), and a zip with no ROM says so.
//   j. a phone's "Full screen (no browser bar)": Android shows it once the browser offers to
//      install the page and opens that prompt; an iPhone in Safari shows it and its
//      Share > Add to Home Screen steps.
// Every step: no page errors. The friends client's server is a dead address too
// (GEVR_FRIENDS_URL), so its requests fail and throw: a caught C++ exception must not
// end the game (the web build had none: every throw aborted it, a 429 included).
// The engine's lines come from ?debuglog=1. Exit 0 when every step held.
import { mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { crc32, deflateRawSync } from 'node:zlib';
import { createServer as createHttpServer } from 'node:http';
import { createServer } from 'node:net';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import puppeteer from 'puppeteer-core';
import { serveBuild, sleep, waitUntil } from './timing.mjs';

const args = process.argv.slice(2);
const [buildDir, rom] = args.filter((a, i) => !a.startsWith('--') && args[i - 1] !== '--shots');
// GEVR_WEBTEST_SHOTS: the shots' folder when the test runner starts it
const shots = args.includes('--shots') ? args[args.indexOf('--shots') + 1] : process.env.GEVR_WEBTEST_SHOTS || null;
if (!buildDir || !rom) { console.error('usage: page_test.mjs <build-web dir> <ROM.z64> [--shots DIR]'); process.exit(2); }
const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..', '..');
const CHROME = process.env.GEVR_CHROME || (process.platform === 'win32'
  ? 'C:/Program Files/Google/Chrome/Application/chrome.exe' : 'google-chrome');   // Linux: the one on PATH
const DEAD_LOBBY = 'http://127.0.0.1:9/v1/lobbies';
const DEAD_FRIENDS = 'http://127.0.0.1:9/v1';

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

const port = await freePort();
const server = await serveBuild(ROOT, buildDir, port);
const browser = await puppeteer.launch({
  executablePath: CHROME, headless: 'new', protocolTimeout: 900000,   // a slow machine's answer. On Windows on Arm give GEVR_CHROME a native browser (Edge): x64 Chrome, translated, hung here in most runs, Edge in none of 6
 
  args: ['--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--autoplay-policy=no-user-gesture-required',
         '--mute-audio'],   // owner, 2026-12-04: tests make no sound on the desktop
});

// one page: its console lines, a wait on them, a shot
async function open(query, lobby = DEAD_LOBBY, setup = null) {
  const page = await browser.newPage();
  page.setDefaultNavigationTimeout(300000);   // a slow machine
  if (setup) await page.evaluateOnNewDocument(setup);   // before the page's own scripts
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
  await page.goto(`http://localhost:${port}/?debuglog=1&lobby=${lobby}&env=${encodeURIComponent('GEVR_FRIENDS_URL=' + DEAD_FRIENDS)}${query}`, { waitUntil: 'load' });
  const waitLine = async (re, ms) => {
    const end = Date.now() + ms;
    while (Date.now() < end) { if (lines.some((l) => re.test(l))) return true; await sleep(250); }
    return lines.some((l) => re.test(l));
  };
  const shot = async (name) => { if (shots) { mkdirSync(shots, { recursive: true }); await page.screenshot({ path: join(shots, name + '.png') }); } };
  // the module and IndexedDB: the ROM box says what it found
  await page.waitForFunction(() => !/Checking/.test(document.getElementById('rom-status').textContent), { timeout: 60000 });
  return { page, lines, waitLine, shot };
}
const label = (page) => page.$eval('#btn-play', (b) => b.textContent.trim());
const playReady = (page) => page.$eval('#btn-play', (b) => !b.disabled);
const press = async (page) => { await page.click('#btn-play'); };
const errors = (lines) => lines.filter((l) => l.startsWith('PAGEERROR'));

try {
  // a, b
  {
    const { page, lines, waitLine, shot } = await open('&join=ab-c1%3C23');
    // what shows (a phone's Full screen shows on a phone only: j)
    const buttons = await page.$$eval('#overlay button', (bs) => bs.filter((b) => b.offsetParent !== null).map((b) => b.id));
    check(JSON.stringify(buttons) === JSON.stringify(['btn-pick-rom', 'btn-play']),
      'a. the card has the ROM box and PLAY only: ' + buttons.join(', '));
    const gone = await page.evaluate(() => ['lobby-list', 'invite-code', 'btn-quickplay', 'btn-join-code', 'btn-watch-code',
      'btn-refresh-lobbies'].filter((id) => document.getElementById(id)));
    check(gone.length === 0, 'a. no lobby list, code box, Quick Play, Join or Spectate: ' + (gone.join(', ') || 'none'));
    const fields = await page.$$eval('#overlay input:not([type=file])', (is) => is.length);
    check(fields === 0, `a. nothing to type on the page (${fields} fields)`);
    check(await label(page) === 'PLAY: join game ABC123', 'b. PLAY names the link\'s game, cleaned: ' + await label(page));
    await shot('1-join-link');
    check(!await playReady(page), 'b. no ROM yet: PLAY can\'t be pressed');
    await (await page.$('#rom-file-input')).uploadFile(rom);
    await page.waitForFunction(() => !document.getElementById('btn-play').disabled, { timeout: 60000 }).catch(() => {});
    check(await playReady(page), 'b. the ROM in: PLAY is ready');
    await press(page);
    check(await waitLine(/calling main/, 30000), 'b. PLAY starts the game');
    check(await waitLine(/web: queued auto-join code 'ABC123'/, 10000), 'b. the code goes to the game');
    check(await waitLine(/online: join ABC123/, 90000), 'b. the game joins it: ' +
      (lines.find((l) => /online: (join|watch)/.test(l)) || 'no join'));
    check(await waitLine(/127\.0\.0\.1:9\/v1\/lobbies\/ABC123/, 30000), 'b. and asks the lobby service for it');
    check(await waitLine(/127\.0\.0\.1:9\/v1\/players/, 60000), 'b. the friends client tried its server (and failed)');
    await sleep(5000);
    await shot('2-join-in-game');
    check(errors(lines).length === 0, 'b. no page errors: ' + errors(lines).slice(0, 3).join(' | '));
    const search = await page.evaluate(() => location.search);
    check(!/[?&]join=/.test(search) && /[?&]env=/.test(search) && /[?&]debuglog=1/.test(search),
      'b. the link\'s code handed over: the address keeps the rest, not ?join=: ' + search);
    // leaving a match reloads the page (gevr_js_restart_page): PLAY, not the invite again
    await page.reload({ waitUntil: 'load' });
    await page.waitForFunction(() => !/Checking/.test(document.getElementById('rom-status').textContent), { timeout: 60000 });
    check(await label(page) === 'PLAY', 'b. a restart\'s reload: plain PLAY: ' + await label(page));
    await page.close();
  }
  // c
  {
    const { page, lines, waitLine } = await open('&watch=xyz789');
    check(await label(page) === 'PLAY: watch game XYZ789', 'c. PLAY names the game to watch: ' + await label(page));
    check(await playReady(page), 'c. the ROM kept from before: PLAY is ready at once');
    await press(page);
    check(await waitLine(/online: watch XYZ789/, 90000), 'c. the game watches it: ' +
      (lines.find((l) => /online: (join|watch)/.test(l)) || 'no watch'));
    const watchSearch = await page.evaluate(() => location.search);
    check(!/[?&]watch=/.test(watchSearch) && /[?&]env=/.test(watchSearch), 'c. and the address loses ?watch=: ' + watchSearch);
    check(await waitLine(/127\.0\.0\.1:9\/v1\/lobbies\/XYZ789/, 30000), 'c. and asks the lobby service for it');
    await sleep(5000);
    check(errors(lines).length === 0, 'c. no page errors: ' + errors(lines).slice(0, 3).join(' | '));
    await page.close();
  }
  // d
  {
    const { page, lines, waitLine } = await open('');
    check(await label(page) === 'PLAY', 'd. no code: PLAY is just PLAY: ' + await label(page));
    await press(page);
    const playedAt = Date.now();
    check(await waitLine(/calling main/, 30000), 'd. PLAY starts the game');
    check(await waitLine(/menu-pump: after menu=/, 60000), 'd. the game reaches its menus');
    await sleep(5000);
    check(!lines.some((l) => /online: (join|watch) /.test(l) || /queued (auto-join|spectator)/.test(l)),
      'd. and joins nothing');
    check(errors(lines).length === 0, 'd. no page errors: ' + errors(lines).slice(0, 3).join(' | '));
    // g's other half: a game that draws keeps the log shut past the 25 s
    const since = lines.findIndex((l) => /calling main/.test(l));
    await sleep(Math.max(0, 27000 - (Date.now() - playedAt)));
    check(since >= 0 && !await page.$eval('#log-panel', (p) => p.classList.contains('open'))
      && !await page.$eval('#stop-card', (c) => c.classList.contains('on')),
      'g. a game that draws: no log by itself 25 s after PLAY, no stop card');
    await page.close();
  }
  // e
  {
    const seen = [];   // [time, method, path] as each request comes in, and each answer
    const fake = createHttpServer((req, res) => {
      const path = req.url.split('?')[0];
      seen.push([Date.now(), req.method, path]);
      res.setHeader('Access-Control-Allow-Origin', '*');
      res.setHeader('Access-Control-Allow-Headers', 'Content-Type, Authorization');
      res.setHeader('Access-Control-Allow-Methods', 'GET, POST, PUT, DELETE, OPTIONS');
      const reply = (status, body) => { res.writeHead(status, { 'Content-Type': 'application/json' }); res.end(JSON.stringify(body)); seen.push([Date.now(), 'ANSWERED', req.method + ' ' + path]); };
      if (req.method === 'OPTIONS') { res.writeHead(204); res.end(); return; }
      const m = /^\/v1\/lobbies\/([A-Z0-9]+)\/joins$/.exec(path);
      if (req.method === 'POST' && m) setTimeout(() => reply(200, { id: 'join-' + m[1], joinToken: 't' }), m[1] === 'AAAA2222' ? 2000 : 0);
      else if (req.method === 'POST' && /\/turn$/.test(path)) reply(200, {});
      else reply(404, { error: 'no such lobby' });
    });
    const fakePort = await freePort();
    await new Promise((ok) => fake.listen(fakePort, '127.0.0.1', ok));
    try {
      const { page } = await open('', `http://127.0.0.1:${fakePort}/v1/lobbies`);
      const events = await page.evaluate(async () => {
        const got = [];
        window.gevrLobbyEventSeen = (line) => got.push(line);
        window.gevrLobbyCommand('join|aaaa2222|31');
        window.gevrLobbyCommand('leave');
        await window.gevrLobbyCommand('join|BBBB3333|31');
        await new Promise((r) => setTimeout(r, 2500));   // A's answer, had it run beside B
        return got;
      });
      check(JSON.stringify(events) === JSON.stringify(['JOINED|join-BBBB3333|||webrtc|BBBB3333']),
        'e. join A, leave, join B: only B\'s JOINED, naming its code: ' + JSON.stringify(events));
      const answeredA = seen.find((s) => s[1] === 'ANSWERED' && s[2] === 'POST /v1/lobbies/AAAA2222/joins');
      const firstB = seen.find((s) => s[1] !== 'ANSWERED' && s[2].includes('BBBB3333'));
      check(answeredA && firstB && firstB[0] >= answeredA[0],
        'e. one command at a time: B asked after A\'s join answered: ' + JSON.stringify(seen.map((s) => s.slice(1).join(' '))));
      await page.close();
    } finally {
      fake.close();
    }
  }
  // e2
  {
    // Every PUT of the lobby's own state (a heartbeat, the resume's, refresh, phase) names
    // the transport: one without it would leave a migrated lobby listed as the old host's
    const app = readFileSync(join(ROOT, 'port', 'web', 'shell', 'app.js'), 'utf8');
    const statePuts = [...app.matchAll(/lobbyFetch\('PUT', `\/\$\{encodeURIComponent\((?:code|lobbyState\.code)\)\}`, \{([^}]*)/g)];
    check(statePuts.length >= 4 && statePuts.every((m) => /transport: 'webrtc'/.test(m[1])),
      'e2. every lobby state PUT in app.js says transport webrtc: ' + statePuts.length + ' found, '
      + statePuts.filter((m) => !/transport: 'webrtc'/.test(m[1])).length + ' without');
  }
  {
    const seen = [];   // [method, path, authorization, body, status]
    const fake = createHttpServer((req, res) => {
      const path = req.url.split('?')[0];
      let body = '';
      req.on('data', (c) => { body += c; });
      req.on('end', () => {
        res.setHeader('Access-Control-Allow-Origin', '*');
        res.setHeader('Access-Control-Allow-Headers', 'Content-Type, Authorization');
        res.setHeader('Access-Control-Allow-Methods', 'GET, POST, PUT, DELETE, OPTIONS');
        if (req.method === 'OPTIONS') { res.writeHead(204); res.end(); return; }
        const reply = (status, b) => {
          seen.push([req.method, path, req.headers.authorization || '', body, status]);
          res.writeHead(status, { 'Content-Type': 'application/json' });
          res.end(JSON.stringify(b));
        };
        if (req.method === 'POST' && /\/joins$/.test(path)) setTimeout(() => reply(200, { id: 'late-join', joinToken: 't' }), 1500);
        else if (req.method === 'PUT' && path === '/v1/lobbies/MIGR4TE1') {
          // Enforce the lobby service's rule (services/lobbies/src/index.ts): in_progress needs >= 2 players
          const b = JSON.parse(body || '{}');
          if (b.phase === 'in_progress' && Number(b.players) < 2) reply(400, { error: 'An active match needs two players' });
          else reply(200, { ok: true });
        }
        else if (req.method === 'GET' && path === '/v1/lobbies/MIGR4TE1/joins') reply(200, { requests: [] });
        else if (req.method === 'POST' && /\/turn$/.test(path)) reply(200, {});
        else reply(404, { error: 'no such lobby' });   // the socket's ticket: none, polling carries on
      });
    });
    const fakePort = await freePort();
    await new Promise((ok) => fake.listen(fakePort, '127.0.0.1', ok));
    try {
      const { page } = await open('', `http://127.0.0.1:${fakePort}/v1/lobbies`);
      const events = await page.evaluate(async () => {
        const got = [];
        window.gevrLobbyEventSeen = (line) => got.push(line);
        window.gevrLobbyCommand('join|OTHER111|31');   // a join still being answered...
        await window.gevrLobbyCommand('resume|MIGR4TE1|owner-tok|8|in_progress|1|Bond|webrtc');   // ...when this tab is elected mid-match
        await window.gevrLobbyCommand('refresh|1|1|8');
        await window.gevrLobbyCommand('refresh|3|1|8');
        return got;
      });
      check(JSON.stringify(events) === JSON.stringify(['CREATED|MIGR4TE1|owner-tok']),
        'e2. resume: CREATED with the handed-over code and token, the older join\'s answer dropped: ' + JSON.stringify(events));
      const puts = seen.filter((s) => s[0] === 'PUT' && s[1] === '/v1/lobbies/MIGR4TE1');
      const first = puts.length ? JSON.parse(puts[0][3]) : {};
      const second = puts.length >= 2 ? JSON.parse(puts[1][3]) : {};
      const third = puts.length >= 3 ? JSON.parse(puts[2][3]) : {};
      check(puts.length >= 3 && puts.every((s) => s[2] === 'Bearer owner-tok' && s[4] === 200)
        && first.players === 1 && first.phase === 'warmup' && first.maxPlayers === 8 && first.open === true && first.name === 'Bond'
        && second.players === 1 && second.phase === 'warmup'
        && third.players === 3 && third.phase === 'in_progress',
        'e2. resume: mid-match resume alone sends warmup (200), flips to in_progress at 2+ players: '
        + JSON.stringify(puts.map((s) => [s[4], s[3]])));
      // The lobby the old (native) host listed as "both" now lists WebRTC: a native player's
      // rejoin looks the transport up and must not try libjuice on a browser tab
      check(puts.every((s) => JSON.parse(s[3]).transport === 'webrtc'),
        'e2. resume: every heartbeat says the tab speaks WebRTC: ' + puts.map((s) => s[3]).join(' '));
      await page.close();
    } finally {
      fake.close();
    }
  }
  // f
  {
    const { page } = await open('');
    // puppeteer's evaluate counts as a click: the timer runs once that has worn off (5 s)
    const chooserA = page.waitForFileChooser({ timeout: 8500 }).then(() => true, () => false);
    const noClick = await page.evaluate(() => new Promise((r) => setTimeout(() => {
      window.gevrOpenPhotoPicker();
      r(window.gevrPhotoPickState);
    }, 6500)));
    check(noClick === -2, 'f. the photo picker asked with no click: says it could not open: ' + noClick);
    check(!await chooserA, 'f. and opens no chooser');
    const chooserB = page.waitForFileChooser({ timeout: 20000 });
    await page.mouse.click(5, 5);
    const clicked = await page.evaluate(() => { window.gevrOpenPhotoPicker(); return window.gevrPhotoPickState; });
    const chooser = await chooserB.catch(() => null);
    check(clicked === 0 && chooser, `f. asked after a click: the chooser opens (state ${clicked})`);
    if (chooser) await chooser.cancel();
    await page.close();
  }
  // g. the game stops (abort, a trap) or never draws (web_host.c GEVR_WEB_TEST_CRASH)
  for (const how of ['abort', 'trap']) {
    const { page, lines, shot } = await open('&env=' + encodeURIComponent('GEVR_WEB_TEST_CRASH=' + how));
    await press(page);
    const card = await page.waitForFunction(() => document.getElementById('stop-card').classList.contains('on'), { timeout: 90000 }).then(() => true, () => false);
    const msg = await page.$eval('#stop-msg', (m) => m.textContent);
    check(card && /^GoldenEye VR stopped: .+/.test(msg) && (how === 'abort' ? /abort\(\)/.test(msg) : /RuntimeError: unreachable/.test(msg)),
      `g. ${how}: the stop card says the game stopped: ${msg}`);
    check(await page.$eval('#btn-reload', (b) => b.offsetWidth > 0 && b.textContent.trim() === 'RELOAD'), `g. ${how}: with RELOAD`);
    check(await page.$eval('#log-panel', (p) => p.classList.contains('open')) && /\[web\] stopped/.test(await page.$eval('#log-text', (t) => t.textContent)),
      `g. ${how}: and the log opens with it`);
    await shot('g-stopped-' + how);
    if (how === 'abort') {
      await Promise.all([page.waitForNavigation({ waitUntil: 'load' }), page.click('#btn-reload')]);
      await page.waitForFunction(() => !/Checking/.test(document.getElementById('rom-status').textContent), { timeout: 60000 });
      check(!await page.$eval('#stop-card', (c) => c.classList.contains('on')) && await playReady(page), 'g. RELOAD: the page again, PLAY ready');
    }
    // the game's own death is a page error (a trap: "unreachable"); nothing else may be
    check(!errors(lines).some((l) => !/RuntimeError|Aborted|unreachable/.test(l)), `g. ${how}: no other page errors: ` + errors(lines).slice(0, 3).join(' | '));
    await page.close();
  }
  {
    const { page, lines, shot } = await open('&env=' + encodeURIComponent('GEVR_WEB_TEST_CRASH=stall'));
    await browser.defaultBrowserContext().overridePermissions(`http://localhost:${port}`, ['clipboard-read', 'clipboard-write', 'clipboard-sanitized-write']);
    await press(page);
    await sleep(15000);
    check(!await page.$eval('#log-panel', (p) => p.classList.contains('open')), 'g. stalled: the log waits its 25 s');
    const opened = await page.waitForFunction(() => document.getElementById('log-panel').classList.contains('open'), { timeout: 20000 }).then(() => true, () => false);
    const text = await page.$eval('#log-text', (t) => t.textContent);
    check(opened && /no frame drawn 25 s after PLAY/.test(text), 'g. stalled: no frame 25 s after PLAY, the log opens by itself');
    check(!await page.$eval('#stop-card', (c) => c.classList.contains('on')), 'g. stalled: no stop card (the game may yet come)');
    await shot('g-stalled-log');
    await page.click('#log-copy');
    let copied = '';
    await waitUntil(async () => /calling main/.test(copied = await page.evaluate(() => navigator.clipboard.readText()).catch((e) => 'ERR ' + e)), 10000);
    check(/no frame drawn 25 s after PLAY/.test(copied) && /calling main/.test(copied), 'g. Copy log copies the whole log: ' + copied.length + ' characters');
    await page.click('#log-hide');
    check(!await page.$eval('#log-panel', (p) => p.classList.contains('open')), 'g. Hide shuts it');
    check(errors(lines).length === 0, 'g. stalled: no page errors: ' + errors(lines).slice(0, 3).join(' | '));
    await page.close();
  }
  // h. controllers: browser gamepads made up in the page (navigator.getGamepads and the
  // gamepadconnected event, which the game's SDL reads as a real pad's)
  {
    const fakePads = () => {
      window.__pads = [];
      window.__rumbles = [];
      navigator.getGamepads = () => { const l = window.__pads.slice(); while (l.length < 4) l.push(null); return l; };
      window.__connect = (id) => {
        const pad = { id, index: window.__pads.length, connected: true, mapping: 'standard', timestamp: performance.now(),
          axes: [0, 0, 0, 0], buttons: Array.from({ length: 17 }, () => ({ pressed: false, touched: false, value: 0 })),
          vibrationActuator: { playEffect: (t, o) => { window.__rumbles.push([id, o.strongMagnitude]); return Promise.resolve('complete'); } } };
        window.__pads.push(pad);
        const ev = new Event('gamepadconnected');
        ev.gamepad = pad;
        window.dispatchEvent(ev);
      };
    };
    const HEADSET = 'Corsair HS80 RGB Wireless Gaming Headset (Vendor: 1b1c Product: 0a6b)';
    const XBOX = 'Xbox 360 Controller (XInput STANDARD GAMEPAD)';
    const LOGI = 'Logitech Dual Action (STANDARD GAMEPAD Vendor: 046d Product: c216)';
    const BITDO = '8BitDo Pro 2 (STANDARD GAMEPAD Vendor: 2dc8 Product: 6006)';
    const { page, lines, waitLine, shot } = await open('', DEAD_LOBBY, fakePads);
    const ui = () => page.evaluate(() => ({
      text: document.getElementById('pad-text').textContent,
      help: getComputedStyle(document.getElementById('pad-help')).display !== 'none',
      shown: !document.getElementById('pad-select').hidden,
      options: Array.from(document.getElementById('pad-select').options).map((o) => [o.value, o.textContent]),
      note: document.getElementById('pad-note').classList.contains('on') ? document.getElementById('pad-note').textContent : '',
    }));
    await waitUntil(async () => (await ui()).help, 20000);   // after 5 s
    let u = await ui();
    check(u.text === 'Controller: press any button' && !u.shown, 'h. no controller: "Controller: press any button", no picker: ' + JSON.stringify(u));
    check(u.help && /chrome:\/\/restart/.test(await page.$eval('#pad-help', (h) => h.textContent)),
      'h. 5 s with no controller: "Not showing? Restart your browser (chrome://restart)"');
    await page.evaluate((a, b) => { window.__connect(a); window.__connect(b); }, HEADSET, XBOX);
    await waitUntil(async () => { u = await ui(); return u.shown && !u.help; }, 10000);
    check(u.text === 'Controller:' && u.shown && !u.help, 'h. a controller: the picker shows, the help goes: ' + JSON.stringify(u));
    check(JSON.stringify(u.options) === JSON.stringify([['', 'Auto: Xbox 360 Controller'], [XBOX, 'Xbox 360 Controller']]),
      'h. the picker skips the Corsair headset: ' + JSON.stringify(u.options));
    await shot('h-1-card-controller');
    await press(page);
    check(await waitLine(/input: assigned controller/, 60000) && await waitLine(/\[pad\] Controller ready: Xbox 360 Controller$/, 10000),
      'h. PLAY: the game takes the Xbox pad and says "Controller ready: Xbox 360 Controller"');
    await sleep(3000);
    check(!lines.some((l) => /Controller ready: Corsair/.test(l)) && lines.filter((l) => /input: assigned controller/.test(l)).length === 1,
      'h. never the headset (one pad taken)');
    check(await page.evaluate(() => { const s = document.getElementById('pad-select'); return s.parentElement.classList.contains('controls') && s.nextElementSibling && s.nextElementSibling.id === 'btn-fullscreen'; }),
      'h. in the game the picker sits beside Fullscreen');
    await shot('h-2-in-game');
    // Auto: every controller (a couch split screen's second pad)
    await page.evaluate((a) => window.__connect(a), LOGI);
    check(await waitLine(/\[pad\] Controller ready: Logitech Dual Action$/, 10000), 'h. Auto: a second controller joins too');
    // a pick: that one alone; the others go, a new one is passed over
    await page.select('#pad-select', XBOX);
    check(await waitLine(/\[pad\] the game let go of Logitech Dual Action$/, 10000) && !lines.some((l) => /let go of Xbox/.test(l)),
      'h. the Xbox pad picked: the game lets the Logitech go, keeps the Xbox pad');
    await page.evaluate((a) => window.__connect(a), BITDO);
    check(await waitLine(/\[pad\] 8BitDo Pro 2 connected \(not the chosen controller\)$/, 20000),
      'h. a new pad: "8BitDo Pro 2 connected (not the chosen controller)"');
    await shot('h-3-not-chosen');
    await sleep(3500);
    check(!lines.some((l) => /Controller ready: 8BitDo/.test(l)), 'h. and the game leaves it');
    check(await page.evaluate(() => { try { return localStorage.getItem('gevrPad'); } catch (_e) { return null; } }) === XBOX, 'h. the pick is kept in this browser');
    await page.select('#pad-select', '');
    check(await waitLine(/\[pad\] Controller ready: 8BitDo Pro 2$/, 10000), 'h. back to Auto: the game takes the 8BitDo');
    // the game's Rumble Pak: on the pad it names (the game's name: 63 characters at most)
    const rumbled = await page.evaluate((x) => { window.gevrPadRumble(x.slice(0, 63), 0.5, 100); return window.__rumbles; }, LOGI);
    check(rumbled.length === 1 && rumbled[0][0] === LOGI, 'h. rumble goes to the pad the game names: ' + JSON.stringify(rumbled));
    // more pads than the game has slots: one it can't take
    await page.evaluate(() => { for (let i = 1; i <= 4; i++) window.__connect(`Extra Pad ${i} (STANDARD GAMEPAD Vendor: 1234 Product: 000${i})`); });
    check(await waitLine(/\[pad\] Controller seen, not picked up by the game$/, 20000), 'h. a pad the game can\'t take: "Controller seen, not picked up by the game"');
    check(errors(lines).length === 0, 'h. no page errors: ' + errors(lines).slice(0, 3).join(' | '));
    await page.evaluate(() => { try { localStorage.removeItem('gevrPad'); } catch (_e) {} });
    await page.close();
  }
  // i. the ROM: Forget my ROM, a .zip of it (deflated: the browser's DecompressionStream,
  // then the page's own inflate; stored), dropped anywhere on the page
  {
    const romBytes = readFileSync(rom);
    const zipDir = mkdtempSync(join(tmpdir(), 'gevr-zip-'));
    const zipOf = (entries) => {   // local headers, then the central directory and its end
      const locals = [], centrals = [];
      let at = 0;
      for (const { name, data, method } of entries) {
        const packed = method === 8 ? deflateRawSync(data, { level: 6 }) : data;
        const nm = Buffer.from(name);
        const head = Buffer.alloc(30);
        head.writeUInt32LE(0x04034b50, 0); head.writeUInt16LE(20, 4); head.writeUInt16LE(method, 8);
        head.writeUInt32LE(crc32(data), 14); head.writeUInt32LE(packed.length, 18); head.writeUInt32LE(data.length, 22);
        head.writeUInt16LE(nm.length, 26);
        const cen = Buffer.alloc(46);
        cen.writeUInt32LE(0x02014b50, 0); cen.writeUInt16LE(20, 4); cen.writeUInt16LE(20, 6); cen.writeUInt16LE(method, 10);
        cen.writeUInt32LE(crc32(data), 16); cen.writeUInt32LE(packed.length, 20); cen.writeUInt32LE(data.length, 24);
        cen.writeUInt16LE(nm.length, 28); cen.writeUInt32LE(at, 42);
        locals.push(head, nm, packed);
        centrals.push(cen, nm);
        at += 30 + nm.length + packed.length;
      }
      const cd = Buffer.concat(centrals);
      const end = Buffer.alloc(22);
      end.writeUInt32LE(0x06054b50, 0); end.writeUInt16LE(entries.length, 8); end.writeUInt16LE(entries.length, 10);
      end.writeUInt32LE(cd.length, 12); end.writeUInt32LE(at, 16);
      return Buffer.concat([...locals, cd, end]);
    };
    const readme = Buffer.from('GoldenEye 007 (USA)\n'.repeat(4000));
    const zips = {
      deflated: zipOf([{ name: 'readme.txt', data: readme, method: 8 }, { name: 'GoldenEye 007 (USA)/007 - GoldenEye.z64', data: romBytes, method: 8 }]),
      stored: zipOf([{ name: 'GoldenEye 007 (USA).n64', data: (() => { const b = Buffer.from(romBytes); for (let i = 0; i + 3 < b.length; i += 4) b.writeUInt32LE(b.readUInt32BE(i), i); return b; })(), method: 0 }]),
      noRom: zipOf([{ name: 'readme.txt', data: readme, method: 8 }]),
    };
    for (const [k, v] of Object.entries(zips)) writeFileSync(join(zipDir, k + '.zip'), v);
    const { page, lines, shot } = await open('');
    const romState = () => page.evaluate(() => ({
      ready: !document.getElementById('btn-play').disabled,
      forget: !document.getElementById('rom-forget').hidden,
      status: document.getElementById('rom-status').textContent,
      saved: (() => { try { return window.gevrTestFs.stat('/data/ge.z64').size; } catch (_e) { return 0; } })(),
    }));
    let s = await romState();
    // forget and drop write the ROM to IndexedDB: the page logs it when that is done
    const logged = (re) => lines.filter((l) => re.test(l)).length;
    const forget = async () => {
      const before = logged(/\[rom\] forgot the saved ROM/);
      await page.click('#rom-forget');
      await waitUntil(() => logged(/\[rom\] forgot the saved ROM/) > before, 30000);
    };
    check(s.ready && s.forget, 'i. a saved ROM: PLAY, and "Forget my ROM": ' + JSON.stringify(s));
    await shot('i-1-forget-link');
    await forget();
    s = await romState();
    check(!s.ready && !s.forget && !s.saved && /anywhere on the page/.test(s.status), 'i. Forget my ROM: gone, the drop box asks again: ' + JSON.stringify(s));
    await page.reload({ waitUntil: 'load' });
    await page.waitForFunction(() => !/Checking/.test(document.getElementById('rom-status').textContent), { timeout: 60000 });
    s = await romState();
    check(!s.ready && !s.saved, 'i. and gone from this browser (a reload finds none)');
    await shot('i-2-forgotten');
    // a drop anywhere: a file put through a stand-in input, then dropped on the card's title
    const drop = async (file, hideDecompression) => {
      const taken = /\[rom\] (saved \/data\/|zip: )/, before = logged(taken);
      await page.evaluate(() => { const i = document.createElement('input'); i.type = 'file'; i.id = 'zz-file'; i.style.display = 'none'; document.body.appendChild(i); });
      await (await page.$('#zz-file')).uploadFile(file);
      await page.evaluate((hide) => {
        if (hide) window.DecompressionStream = undefined;
        const i = document.getElementById('zz-file');
        const dt = new DataTransfer();
        dt.items.add(i.files[0]);
        const at = document.querySelector('.card h1');
        at.dispatchEvent(new DragEvent('dragenter', { dataTransfer: dt, bubbles: true, cancelable: true }));
        window.__lit = document.getElementById('rom-drop').classList.contains('dragover');
        at.dispatchEvent(new DragEvent('drop', { dataTransfer: dt, bubbles: true, cancelable: true }));
        i.remove();
      }, !!hideDecompression);
      await waitUntil(() => logged(taken) > before, 60000);
      return romState();
    };
    s = await drop(join(zipDir, 'noRom.zip'));
    check(!s.ready && /GoldenEye|N64 ROM|ROM size/i.test(s.status), 'i. a zip with no ROM: said so: ' + s.status);
    s = await drop(join(zipDir, 'deflated.zip'));
    check(await page.evaluate(() => window.__lit), 'i. a file dragged over the page lights the drop box');
    check(s.ready && s.saved === 12582912 && lines.some((l) => /a zip: taking GoldenEye 007 \(USA\)\/007 - GoldenEye\.z64/.test(l)),
      'i. a deflated zip dropped on the card\'s title (not the box): the ROM in it, ready: ' + JSON.stringify(s));
    await shot('i-3-zip-dropped');
    await forget();
    s = await drop(join(zipDir, 'deflated.zip'), true);
    check(s.ready && s.saved === 12582912 && lines.some((l) => /unzipping on the page/.test(l)),
      'i. no DecompressionStream: the page\'s own inflate opens it: ' + JSON.stringify(s));
    const sameRom = await page.evaluate((n) => { const d = window.gevrTestFs.readFile('/data/ge.z64'); let h = 0; for (let i = 0; i < d.length; i += 4093) h = (h * 31 + d[i]) >>> 0; return h + ':' + d.length; });
    let want = 0;
    for (let i = 0; i < romBytes.length; i += 4093) want = (want * 31 + romBytes[i]) >>> 0;
    check(sameRom === want + ':' + romBytes.length, 'i. and the ROM is the same bytes');
    await forget();
    s = await drop(join(zipDir, 'stored.zip'));
    check(s.ready && s.saved === 12582912, 'i. a stored zip of a .n64 (byte-swapped): ready: ' + JSON.stringify(s));
    check(errors(lines).length === 0, 'i. no page errors: ' + errors(lines).slice(0, 3).join(' | '));
    await page.close();
    rmSync(zipDir, { recursive: true, force: true });
  }
  // j. a phone's Full screen: Android's install prompt (a made-up beforeinstallprompt), and
  // an iPhone's Home Screen steps (?touch=1 and an iPhone's user agent)
  {
    const { page, lines } = await open('&touch=1');
    const homeShown = () => page.$eval('#btn-home', (b) => b.offsetParent !== null);
    check(!await homeShown(), 'j. Android before the browser offers to install: no Full screen button');
    await page.evaluate(() => {
      const e = new Event('beforeinstallprompt', { cancelable: true });
      e.prompt = () => { window.__prompted = (window.__prompted || 0) + 1; return Promise.resolve(); };
      e.userChoice = Promise.resolve({ outcome: 'accepted' });
      window.dispatchEvent(e);
    });
    check(await homeShown(), 'j. Android, once it offers: "Full screen (no browser bar)" on the card');
    await page.click('#btn-home');
    await waitUntil(() => lines.some((l) => /\[web\] install: accepted/.test(l)), 10000);
    check(await page.evaluate(() => window.__prompted) === 1 && lines.some((l) => /\[web\] install: accepted/.test(l)),
      'j. which opens the browser\'s install prompt');
    check(errors(lines).length === 0, 'j. Android: no page errors: ' + errors(lines).slice(0, 3).join(' | '));
    await page.close();
  }
  {
    const iphone = () => {
      Object.defineProperty(navigator, 'userAgent', { get: () => 'Mozilla/5.0 (iPhone; CPU iPhone OS 17_5 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/17.5 Mobile/15E148 Safari/604.1' });
    };
    const { page, lines, shot } = await open('&touch=1', DEAD_LOBBY, iphone);
    check(await page.$eval('#btn-home', (b) => b.offsetParent !== null), 'j. iPhone in Safari: "Full screen (no browser bar)" on the card');
    await shot('j-1-iphone-card');
    await page.click('#btn-home');
    const steps = await page.$eval('#how-full', (h) => (h.classList.contains('on') ? h.textContent.replace(/\s+/g, ' ') : ''));
    check(/Share/.test(steps) && /Add to Home Screen/.test(steps) && /Home Screen/.test(steps), 'j. which shows the Share, Add to Home Screen steps: ' + steps.slice(0, 120));
    await shot('j-2-iphone-steps');
    await page.click('#how-close');
    check(!await page.$eval('#how-full', (h) => h.classList.contains('on')), 'j. OK closes them');
    check(errors(lines).length === 0, 'j. iPhone: no page errors: ' + errors(lines).slice(0, 3).join(' | '));
    await page.close();
  }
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
console.log(failed ? `FAIL: ${failed} checks` : 'PASS: the page is the ROM and PLAY; a link\'s code goes to the game');
process.exit(failed ? 1 : 0);
