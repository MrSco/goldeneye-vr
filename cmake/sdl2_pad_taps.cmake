# A pad's quick taps (SDL 2.32.8; run as SDL2's PATCH_COMMAND in its source folder,
# nothing a second time). The game keeps a tap that begins and ends between two of its
# polls (input.c inputPadTap) where SDL tells it; three places in SDL never did:
#   - Apple: the pad's present state is read once an update. Each button's press is
#     noted as GameController handles it (port/ios/gevr_mfi_taps.h).
#   - Windows, an Xbox pad: its buttons come as messages, all of them, but the triggers
#     from XInput, once an update. gevrRawInputXInputUser says which XInput pad a
#     joystick is, for port/pc/pc_xinput_taps.c to watch them.
#   - Windows, a pad SDL reads itself (DualSense, Switch): the system keeps the last 64
#     reports, a quarter of a second at 250 a second. 512 (its most) is two seconds.
macro(gevr_open path mark)
  set(file "${path}")
  file(READ "${file}" text)
  string(FIND "${text}" "${mark}" at)
  if(at EQUAL -1)
    set(todo TRUE)
  else()
    set(todo FALSE)
  endif()
endmacro()
function(gevr_replace old new)
  string(FIND "${text}" "${old}" at)
  if(at EQUAL -1)
    message(FATAL_ERROR "sdl2_pad_taps: ${file} changed in this SDL (${old}); check the fix still applies")
  endif()
  string(REPLACE "${old}" "${new}" text "${text}")
  set(text "${text}" PARENT_SCOPE)
endfunction()
macro(gevr_close)
  file(WRITE "${file}" "${text}")
  message(STATUS "SDL2: ${file} keeps a pad's quick taps (GEVR fix)")
endmacro()

gevr_open("src/joystick/iphoneos/SDL_mfijoystick.m" "gevr_mfi_taps.h")
if(todo)
  gevr_replace("#ifdef SDL_JOYSTICK_MFI
static Uint8 IOS_MFIJoystickHatStateForDPad(" "#ifdef SDL_JOYSTICK_MFI
#include \"gevr_mfi_taps.h\" /* GEVR: port/ios */

static Uint8 IOS_MFIJoystickHatStateForDPad(")
  gevr_replace("        SDL_JoystickDeviceItem *device = joystick->hwdata;
        GCController *controller = device->controller;
        Uint8 hatstate = SDL_HAT_CENTERED;
        int i;
" "        SDL_JoystickDeviceItem *device = joystick->hwdata;
        GCController *controller = device->controller;
        Uint8 hatstate = SDL_HAT_CENTERED;
        int i;

        gevrMfiUpdate();
")
  gevr_replace("value = (Sint16)([(GCControllerButtonInput *)element value] * 32767);" "value = (Sint16)(gevrMfiValue((GCControllerButtonInput *)element) * 32767);")
  gevr_replace("value = buttons[key].isPressed;" "value = gevrMfiPressed(buttons[key]);")
  gevr_replace("gamepad.leftTrigger.value" "gevrMfiValue(gamepad.leftTrigger)")
  gevr_replace("gamepad.rightTrigger.value" "gevrMfiValue(gamepad.rightTrigger)")
  string(REGEX REPLACE "= (gamepad\\.[A-Za-z]+)\\.isPressed" "= gevrMfiPressed(\\1)" text "${text}")
  string(REGEX REPLACE "if \\(dpad\\.([a-z]+)\\.isPressed\\)" "if (gevrMfiPressed(dpad.\\1))" text "${text}")
  gevr_close()
endif()

gevr_open("src/joystick/windows/SDL_rawinputjoystick.c" "gevrRawInputXInputUser")
if(todo)
  gevr_replace("#endif /* SDL_JOYSTICK_RAWINPUT */

/* vi:" "/* GEVR: which XInput pad a joystick of this driver is, or -1 (not matched to one yet); port/pc/pc_xinput_taps.c */
int gevrRawInputXInputUser(SDL_Joystick *joystick)
{
    int user = -1;
    SDL_LockJoysticks();
#ifdef SDL_JOYSTICK_RAWINPUT_XINPUT
    if (joystick && joystick->driver == &SDL_RAWINPUT_JoystickDriver && joystick->hwdata) {
        RAWINPUT_DeviceContext *ctx = joystick->hwdata;
        if (ctx->xinput_enabled && ctx->xinput_correlated) {
            user = ctx->xinput_slot;
        }
    }
#endif
    SDL_UnlockJoysticks();
    return user;
}

#endif /* SDL_JOYSTICK_RAWINPUT */

/* vi:")
  gevr_close()
endif()

gevr_open("src/hidapi/windows/hid.c" "GEVR")
if(todo)
  gevr_replace("HidD_SetNumInputBuffers(dev->device_handle, 64);" "HidD_SetNumInputBuffers(dev->device_handle, 512); /* GEVR: 64 reports are a quarter of a second */")
  gevr_close()
endif()
