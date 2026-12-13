"""Exercise the Windows microphone worker with a deliberately blocked device open."""
from pathlib import Path
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
source = (root / 'port/src/net/net_voice.c').read_text(encoding='utf-8')
start = source.index('enum { MIC_IDLE,')
worker = source[start:source.index('#endif', start)]
fixture = r'''
#include <atomic>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <thread>
#define SDLCALL
#define SDL_AUDIO_ALLOW_FREQUENCY_CHANGE 1
using SDL_atomic_t = std::atomic<int>;
using SDL_AudioDeviceID = unsigned;
using SDL_Thread = std::thread;
using SDL_sem = std::atomic<int>;
SDL_sem *SDL_CreateSemaphore(int initial) { static SDL_sem signal(initial); return &signal; }
void SDL_SemPost(SDL_sem *signal) { assert(signal->fetch_add(1) == 0); }
void SDL_SemWait(SDL_sem *signal) { while (!signal->exchange(0)) std::this_thread::yield(); }
struct SDL_AudioSpec { int freq; };
int SDL_AtomicGet(SDL_atomic_t *value) { return value->load(); }
void SDL_AtomicSet(SDL_atomic_t *value, int next) { value->store(next); }
bool SDL_AtomicCAS(SDL_atomic_t *value, int old, int next) { return value->compare_exchange_strong(old, next); }
static SDL_Thread worker;
static bool failThread;
static int attempts, closed;
static unsigned capture, result;
static uint32_t capture_retry_at;
static std::atomic<bool> releaseOpen(false);
static std::atomic<bool> releaseClose(true);
static std::thread::id opener;
static thread_local const char *error;
uint32_t SDL_GetTicks() { return 100; }
const char *SDL_GetError() { return error; }
void SDL_SetError(const char *, const char *message) { error = message; }
#define SDL_strlcpy strncpy
SDL_Thread *SDL_CreateThread(int (*run)(void *), const char *, void *arg) {
    if (failThread) return nullptr;
    ++attempts;
    worker = std::thread(run, arg);
    return &worker;
}
void SDL_DetachThread(SDL_Thread *) {}
unsigned SDL_OpenAudioDevice(const char *, int, SDL_AudioSpec *want, SDL_AudioSpec *have, int) {
    opener = std::this_thread::get_id();
    while (!releaseOpen.load()) std::this_thread::yield();
    assert(want->freq == 16000);
    have->freq = 48000;
    error = "missing endpoint";
    return result;
}
void SDL_CloseAudioDevice(unsigned device) {
    assert(device == 42 && opener == std::this_thread::get_id());
    while (!releaseClose.load()) std::this_thread::yield();
    ++closed;
}
''' + worker + r'''
int main() {
    SDL_AudioSpec want{16000}, have{};
    result = 42;
    for (int tick = 0; tick < 10000; ++tick) assert(!voicePollOpen(&want, &have));
    assert(attempts == 1 && !capture);
    voiceRequestClose();
    voiceRequestClose();
    assert(!voicePollOpen(&want, &have) && attempts == 1);
    releaseOpen = true;
    worker.join();
    assert(closed == 1 && !capture);
    assert(!voicePollOpen(&want, &have));
    while (mic_open.state != MIC_READY) std::this_thread::yield();
    voiceRequestClose();
    worker.join();
    assert(closed == 2 && !capture);
    result = 0;
    assert(!voicePollOpen(&want, &have));
    while (!voicePollOpen(&want, &have)) std::this_thread::yield();
    worker.join();
    assert(!capture);
    assert(!strcmp(error, "missing endpoint"));
    for (unsigned delay : {2000, 4000, 8000, 16000, 30000, 30000}) {
        voiceScheduleRetry();
        assert(capture_retry_at == 100 + delay);
    }
    failThread = true;
    assert(voicePollOpen(&want, &have) && !capture);
    failThread = false;
    result = 42;
    assert(!voicePollOpen(&want, &have));
    while (!voicePollOpen(&want, &have)) std::this_thread::yield();
    assert(capture == 42 && have.freq == 48000);
    releaseClose = false;
    voiceRequestClose();
    assert(!capture && !voicePollOpen(&want, &have));
    releaseClose = true;
    worker.join();
    assert(closed == 3 && mic_open.state == MIC_IDLE);
}
'''

compiler = shutil.which('g++') or shutil.which('clang++')
if not compiler:
    print('SKIP: needs g++ or clang++')
    raise SystemExit(0)
with tempfile.TemporaryDirectory() as temp:
    exe = Path(temp) / 'voice_open.exe'
    subprocess.run([compiler, '-std=c++17', '-pthread', '-x', 'c++', '-', '-o', str(exe)],
                   input=fixture, text=True, check=True)
    subprocess.run([str(exe)], timeout=10, check=True)
print('PASS: blocked microphone, single flight, cancellation, backoff and recovery')
