// The web tests' waits and timings that a busy machine must not fail (test_web_sync failed
// on 1 late frame of 13 while other suites ran, 2026-12-24): wait for the thing itself,
// with room to spare, never a fixed sleep and then a look.
import { spawn } from 'node:child_process';
import { join } from 'node:path';

export const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

// true as soon as pred() is, false after ms
export async function waitUntil(pred, ms, every = 250) {
  const end = Date.now() + ms;
  while (Date.now() < end) { if (await pred()) return true; await sleep(every); }
  return !!(await pred());
}

// tools/serve_web.py over buildDir, answering when this returns
export async function serveBuild(root, buildDir, port) {
  const server = spawn(process.env.PYTHON || (process.platform === 'win32' ? 'python' : 'python3'),
    [join(root, 'tools', 'serve_web.py'), buildDir, String(port)], { stdio: 'ignore' });
  if (!await waitUntil(() => fetch(`http://localhost:${port}/`).then(() => true, () => false), 30000)) {
    server.kill();
    throw new Error(`tools/serve_web.py does not answer on port ${port} after 30 s`);
  }
  return server;
}

// Is the page's thread free? Asks for a frame about every 300 ms for ms; one that takes
// over 1.5 s is missed. A busy machine misses one now and then. A thread held by the sync
// misses them all (held for the whole launch) or half and more (held for each request of
// 2.5 s): over a quarter missed is a held thread.
export async function probeFrames(page, ms) {
  let probes = 0, missed = 0;
  const end = Date.now() + ms;
  while (Date.now() < end) {
    const t0 = Date.now();
    const drew = await Promise.race([
      page.evaluate(() => new Promise((r) => requestAnimationFrame(() => r(true)))).catch(() => false),
      sleep(1500).then(() => false)]);
    probes++;
    if (!drew) missed++;
    await sleep(Math.max(0, 300 - (Date.now() - t0)));
  }
  return { free: missed * 4 <= probes, text: `${probes - missed} of ${probes} frames came` };
}
