# SDL 2.32.8 (and SDL2's head, 2.32.10): WASAPI_CaptureFromDevice keeps its capture
# stream pointer from before its loop, and the loop's RecoverWasapiIfLost may free
# that stream and make a new one (a lost or changed microphone: another program
# opening it, a headset plugged in, the default device switched). The leftover
# frames then go into the freed stream: the game's voice-chat capture thread
# crashed in SDL_WriteToDataQueue (RtlAcquireSRWLockExclusive) on Windows,
# 2026-12-01, with the browser game open on the same PC. Write to the device's
# current stream instead. Run as SDL2's PATCH_COMMAND in its source folder; it
# changes nothing a second time.
set(file "src/audio/wasapi/SDL_wasapi.c")
file(READ "${file}" text)
set(old "if (SDL_AudioStreamPut(stream, ptr, leftover) == -1) {")
set(new "if (SDL_AudioStreamPut(this->hidden->capturestream, ptr, leftover) == -1) { /* GEVR: the stream may have been remade by RecoverWasapiIfLost */")
string(FIND "${text}" "${new}" done)
if(done EQUAL -1)
  string(FIND "${text}" "${old}" at)
  if(at EQUAL -1)
    message(FATAL_ERROR "sdl2_wasapi_capture_fix: the capture loop changed in this SDL; check the fix still applies")
  endif()
  string(REPLACE "${old}" "${new}" text "${text}")
  file(WRITE "${file}" "${text}")
  message(STATUS "SDL2: WASAPI capture writes to the current capture stream (GEVR fix)")
endif()
