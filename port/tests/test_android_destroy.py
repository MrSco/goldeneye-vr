"""Android: closing the app must never wait on a thread that can't finish.

Report ecbc2428 (v0.5.30, the phone APK on a Quest 3S, closed from the
launcher): onDestroy -> nativeDestroy -> audioShutdown -> SDL_CloseAudioDevice
joined SDL's audio thread, which sleeps until OpenSL ES hands back a buffer.
The activity's pause had stopped the player, so it never did: Android killed
the app (destroyTimeout, then an ANR on the next launch's focus change).
Reproduced on a Quest 3 with `am stack remove` on the task; the fix pauses
the audio and lets the process end take the device.

Checks the two halves of the close path in the source: the native side only
pauses audio, and the Java side ends the process right after it (it must not
call SDLActivity's onDestroy, which joins the game thread for good).
"""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def body(text, signature):
    start = text.index(signature)
    brace = text.index("{", start)
    depth, end = 1, brace + 1
    while depth:
        depth += {"{": 1, "}": -1}.get(text[end], 0)
        end += 1
    return text[brace:end]


def code(text):
    """Without comments, so a comment naming a call does not count."""
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def main():
    native = code(body((ROOT / "port/src/main.c").read_text(encoding="utf-8"),
                       "Java_com_gevr_port_MainActivity_nativeDestroy(JNIEnv* env, jobject thiz)"))
    for joins in ("audioShutdown(", "SDL_CloseAudio", "SDL_AudioQuit", "SDL_QuitSubSystem", "SDL_Quit("):
        assert joins not in native, f"nativeDestroy calls {joins}: it joins SDL's audio thread, which a paused OpenSL player never wakes"
    assert "audioPause();" in native, "nativeDestroy should leave the audio paused"
    assert "vrSettingsFlush();" in native, "nativeDestroy should still save the settings"

    java = (ROOT / "android/app/src/main/java/com/gevr/port/MainActivity.java").read_text(encoding="utf-8")
    destroy = code(body(java, "protected void onDestroy()"))
    assert "nativeDestroy();" in destroy and "killProcess" in destroy
    assert destroy.index("nativeDestroy();") < destroy.index("killProcess"), "the process ends after the native close"
    assert "super.onDestroy()" not in destroy, "SDLActivity.onDestroy waits on the game thread, which never returns"
    print("Android close path: audio paused, not closed; the process ends after the native close")


if __name__ == "__main__":
    main()
