#ifndef XR_USE_GRAPHICS_API_OPENGL_ES
#define XR_USE_GRAPHICS_API_OPENGL_ES
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif


#include <chrono>
#include <openxr/openxr.h>

#include <cstring>
#include <vector>
#include <array>
#include <cstdio>
#include <cstdarg>
#include <cmath>

#include "gevr_control.h"
#include "vr_input.h"
#include "vr_log.h"
#include "vr_openxr.h"
#include "gevr_recoil.h"
#include "gevr_vrpad.h"


#ifdef ANDROID
#include <openxr/openxr_platform.h>
#include <android/log.h>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  "GoldenEye-VR", __VA_ARGS__)
#else
#define LOGI(...) printf(__VA_ARGS__)
#endif

/* Perfect Dark's constants.h; GoldenEye has no equivalent header. */



extern int weaponnum;
extern bool VR_FUNC_SECONDARY;
extern int vr_button_R_grip;
extern int vr_button_L_grip;
extern int VrMotionThrowing;
extern int VrPerWeaponRecoil;   // vr_settings_defaults.c: launcher "Per-gun recoil"
bool WepCanZoom = false;
bool VrWeaponRecoil = true;
extern "C" bool VrTwoHandsGun(int weaponnum);
int gripPressed = false;
int VrLeftHandedMode = 0;
int VrSwapJoysticks = 0;
int VrAimSteady = 2;
int VrShowStats = 0;
unsigned long long VrCheatMask = 0;
int VrGunSizeCheat = 0;
int VrUnlockAll = 0;
int VrGunFitArmed = 0;         /* launcher "Gun fit...": fit the gun in the next level (port/src/input.c) */
bool sQuatIdleInit_reset[2] = {false, false};

// ===== VR CODE EXTENSION WITH FULL CONTROLLER SUPPORT =====

XrSpaceVelocity gCachedVelocity[2] = {};
XrSpaceLocation spaceLocation;
float vr_ctrl_velocity[2][3]; // [ctrlIndex][x,y,z]
bool gIsValveIndex = false;

// --- Gesture frame, located against playSpace ---
// The pose above is located against viewSpace, which is what weapon placement
// wants. Its velocity is not usable for gestures: a velocity relative to a
// moving VIEW space needs the runtime to track that space's own velocity, and
// runtimes that don't just hand back the room-fixed tracking velocity instead.
// Asking for playSpace explicitly is unambiguous on every runtime, so all swing
// gestures use these and apply the play -> world transform themselves.
static XrPosef gCtrlPosePlay[2] = {};
static XrSpaceVelocity gCachedVelocityPlay[2] = {};
float vr_ctrl_quat_play[2][4];     // {w,x,y,z}, raw OpenXR basis, play space
float vr_ctrl_velocity_play[2][3]; // m/s,       raw OpenXR basis, play space

// ===== MANUAL RELOADING =========================

float gVrReloadPullLocalX = 0.0f;
float gVrReloadPullLocalY = 0.0f;
float gVrReloadPullLocalZ = 0.0f;

static bool  sReloadPrevCaptured = false;
static float sReloadRelPrevX = 0.0f;
static float sReloadRelPrevY = 0.0f;
static float sReloadRelPrevZ = 0.0f;

// Inverse of a quaternion (w,x,y,z) — for a unit quaternion, this is the conjugate
/*static void QuatInverse(const float q[4], float out[4]) {
    out[0] =  q[0];   // w
    out[1] = -q[1];   // -x
    out[2] = -q[2];   // -y
    out[3] = -q[3];   // -z
}*/

// ============================================================
// SMOOTHING POSITION + ROTATION — Both controllers
// ============================================================

#define CTRL_SMOOTH_ALPHA_POS       1.00f   // Position with grip 1.0f = none
#define CTRL_SMOOTH_ALPHA_ROT_GRIP  0.10f   // Rotation with grip (strong)
#define CTRL_SMOOTH_ALPHA_ROT_IDLE  0.50f   // Rotation without grip (very light)


static float  sSmoothedPos[2][3]  = {{0,0,0},{0,0,0}};
static float  sSmoothedQuat[2][4] = {{0,0,0,1},{0,0,0,1}};
static bool   sSmoothedInit[2]    = {false, false};
static bool   sLastPoseGood[2]    = {false, false};
static float  sLastRawPos[2][3]   = {{0,0,0},{0,0,0}};
static int    sRejectStreak[2]    = {0, 0};
static float  sRejectPos[2][3]    = {{0,0,0},{0,0,0}};
//==================================================

XrActionSet gActionSet = XR_NULL_HANDLE;

// === BASIC ACTIONS ===
XrAction gPoseAction = XR_NULL_HANDLE;           // Controller positions (existing)
XrAction gSelectAction = XR_NULL_HANDLE;         // Main button (trigger/select)
XrAction gGripAction = XR_NULL_HANDLE;           // Grip/Squeeze
XrAction gMenuAction = XR_NULL_HANDLE;           // Menu button
XrAction gButtonAAction = XR_NULL_HANDLE;        // A button (right hand)
XrAction gButtonBAction = XR_NULL_HANDLE;        // B button (right hand)
XrAction gButtonXAction = XR_NULL_HANDLE;        // X button (left hand)
XrAction gButtonYAction = XR_NULL_HANDLE;        // Y button (left hand)
XrAction gThumbstickAction = XR_NULL_HANDLE;     // 2D joystick
XrAction gThumbstickClickAction = XR_NULL_HANDLE;// Joystick click
XrAction gTrackpadAction = XR_NULL_HANDLE;       // 2D trackpad
XrAction gTrackpadClickAction = XR_NULL_HANDLE;  // Trackpad click
XrAction gTrackpadTouchAction = XR_NULL_HANDLE;  // Trackpad touch
XrAction gTriggerValueAction = XR_NULL_HANDLE;   // Analog trigger value
XrAction gGripValueAction = XR_NULL_HANDLE;      // Analog grip value
XrAction gHapticAction = XR_NULL_HANDLE;         // Haptic vibration

XrAction gGripForceAction = XR_NULL_HANDLE; // Physical force (Valve Index only)

XrSpace gControllerSpace[2] = {XR_NULL_HANDLE, XR_NULL_HANDLE}; // Left/Right controller spaces

// Controller positions and orientations
float gCtrlPos[2][3] = { {0,0,0}, {0,0,0} };
float gCtrlQuat[2][4] = { {0,0,0,1}, {0,0,0,1} };
float gCtrlQuatRaw[2][4] = {{0,0,0,1}, {0,0,0,1}};

ControllerInputState gControllerStates[2]; // [0] = left, [1] = right
XrPath gHandPaths[2] = { XR_NULL_PATH, XR_NULL_PATH };

// === HELPER FUNCTIONS ===
XrResult vr_string_to_path(XrInstance instance, const char* path_string, XrPath* path) {
    return xrStringToPath(instance, path_string, path);
}


// === CREATION OF ACTIONS AND INTERACTION PROFILES ===
XrResult create_vr_controllers_complete() {
    vr_log("[VR_CTRL] Complete initialization of VR controllers");

    // 1. Subaction paths (left/right)
    XrPath subactionPaths[2] = {XR_NULL_PATH, XR_NULL_PATH};
    XR_TRY(vr_string_to_path(g_vrState.instance, "/user/hand/left", &subactionPaths[0]));
    XR_TRY(vr_string_to_path(g_vrState.instance, "/user/hand/right", &subactionPaths[1]));

    gHandPaths[0] = subactionPaths[0];
    gHandPaths[1] = subactionPaths[1];

    // 2. Create the ActionSet
    XrActionSetCreateInfo actionSetInfo{XR_TYPE_ACTION_SET_CREATE_INFO};
    std::strncpy(actionSetInfo.actionSetName, "vr_game_actions", sizeof(actionSetInfo.actionSetName) - 1);
    std::strncpy(actionSetInfo.localizedActionSetName, "VR Game Actions", sizeof(actionSetInfo.localizedActionSetName) - 1);
    actionSetInfo.priority = 0;
    XR_TRY(xrCreateActionSet(g_vrState.instance, &actionSetInfo, &gActionSet));

    // === HELPER TO CREATE ACTIONS ===
    auto CreateAction = [&](XrAction& action, const char* name, const char* localized_name,
                            XrActionType type, bool use_subactions = true) -> XrResult {
        XrActionCreateInfo actionInfo{XR_TYPE_ACTION_CREATE_INFO};
        std::strncpy(actionInfo.actionName, name, sizeof(actionInfo.actionName) - 1);
        std::strncpy(actionInfo.localizedActionName, localized_name, sizeof(actionInfo.localizedActionName) - 1);
        actionInfo.actionType = type;

        if (use_subactions) {
            actionInfo.countSubactionPaths = 2;
            actionInfo.subactionPaths = subactionPaths;
        } else {
            actionInfo.countSubactionPaths = 0;
            actionInfo.subactionPaths = nullptr;
        }

        return xrCreateAction(gActionSet, &actionInfo, &action);
    };

    // 3. Create all actions
    XR_TRY(CreateAction(gPoseAction, "controller_pose", "Controller Pose", XR_ACTION_TYPE_POSE_INPUT));
    XR_TRY(CreateAction(gSelectAction, "select_button", "Select Button", XR_ACTION_TYPE_BOOLEAN_INPUT));
    XR_TRY(CreateAction(gGripAction, "grip_button", "Grip Button", XR_ACTION_TYPE_BOOLEAN_INPUT));
    XR_TRY(CreateAction(gMenuAction, "menu_button", "Menu Button", XR_ACTION_TYPE_BOOLEAN_INPUT));
    XR_TRY(CreateAction(gButtonAAction, "button_a", "Button A", XR_ACTION_TYPE_BOOLEAN_INPUT));
    XR_TRY(CreateAction(gButtonBAction, "button_b", "Button B", XR_ACTION_TYPE_BOOLEAN_INPUT));
    XR_TRY(CreateAction(gButtonXAction, "button_x", "Button X", XR_ACTION_TYPE_BOOLEAN_INPUT));
    XR_TRY(CreateAction(gButtonYAction, "button_y", "Button Y", XR_ACTION_TYPE_BOOLEAN_INPUT));
    XR_TRY(CreateAction(gThumbstickAction, "thumbstick", "Thumbstick", XR_ACTION_TYPE_VECTOR2F_INPUT));
    XR_TRY(CreateAction(gThumbstickClickAction, "thumbstick_click", "Thumbstick Click", XR_ACTION_TYPE_BOOLEAN_INPUT));
    XR_TRY(CreateAction(gTrackpadAction, "trackpad", "Trackpad", XR_ACTION_TYPE_VECTOR2F_INPUT));
    XR_TRY(CreateAction(gTrackpadClickAction, "trackpad_click", "Trackpad Click", XR_ACTION_TYPE_BOOLEAN_INPUT));
    XR_TRY(CreateAction(gTrackpadTouchAction, "trackpad_touch", "Trackpad Touch", XR_ACTION_TYPE_BOOLEAN_INPUT));
    XR_TRY(CreateAction(gTriggerValueAction, "trigger_value", "Trigger Value", XR_ACTION_TYPE_FLOAT_INPUT));
    XR_TRY(CreateAction(gGripValueAction, "grip_value", "Grip Value", XR_ACTION_TYPE_FLOAT_INPUT));
    XR_TRY(CreateAction(gHapticAction, "haptic_output", "Haptic Feedback", XR_ACTION_TYPE_VIBRATION_OUTPUT));

    XR_TRY(CreateAction(gGripForceAction, "grip_force", "Grip Force", XR_ACTION_TYPE_FLOAT_INPUT));

    // === MULTIPLE INTERACTION PROFILES ===

    // Helper to suggest bindings
    auto SuggestBindings = [&](const char* profile_path,
                               const std::vector<std::pair<XrAction, const char*>>& bindings) -> XrResult {
        XrPath profilePath = XR_NULL_PATH;
        XrResult r = vr_string_to_path(g_vrState.instance, profile_path, &profilePath);
        if (XR_FAILED(r)) {
            vr_log("[VR_CTRL] Profile %s path failed, skipping", profile_path);
            return XR_SUCCESS;
        }

        std::vector<XrActionSuggestedBinding> suggestedBindings;
        for (const auto& binding : bindings) {
            XrPath bindingPath = XR_NULL_PATH;
            r = vr_string_to_path(g_vrState.instance, binding.second, &bindingPath);
            if (XR_FAILED(r)) continue;
            suggestedBindings.push_back({binding.first, bindingPath});
        }

        XrInteractionProfileSuggestedBinding suggested{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
        suggested.interactionProfile = profilePath;
        suggested.suggestedBindings = suggestedBindings.data();
        suggested.countSuggestedBindings = static_cast<uint32_t>(suggestedBindings.size());

        XrResult result = xrSuggestInteractionProfileBindings(g_vrState.instance, &suggested);
        vr_log("[VR_CTRL] Profile %s -> %s", profile_path, (result == XR_SUCCESS) ? "OK" : "FAILED");
        return XR_SUCCESS;
    };

    // 4. KHR SIMPLE CONTROLLER PROFILE (fallback)
    SuggestBindings("/interaction_profiles/khr/simple_controller", {
            {gPoseAction, "/user/hand/left/input/grip/pose"},
            {gPoseAction, "/user/hand/right/input/grip/pose"},
            {gSelectAction, "/user/hand/left/input/select/click"},
            {gSelectAction, "/user/hand/right/input/select/click"},
            {gMenuAction, "/user/hand/left/input/menu/click"},
            {gMenuAction, "/user/hand/right/input/menu/click"},
            {gHapticAction, "/user/hand/left/output/haptic"},
            {gHapticAction, "/user/hand/right/output/haptic"}
    });

    // 5. OCULUS TOUCH CONTROLLER PROFILE
    SuggestBindings("/interaction_profiles/oculus/touch_controller", {
            // Poses
            {gPoseAction, "/user/hand/left/input/grip/pose"},
            {gPoseAction, "/user/hand/right/input/grip/pose"},

            // Main buttons
            {gSelectAction, "/user/hand/left/input/trigger/value"},
            {gSelectAction, "/user/hand/right/input/trigger/value"},
            {gTriggerValueAction, "/user/hand/left/input/trigger/value"},
            {gTriggerValueAction, "/user/hand/right/input/trigger/value"},

            // Grip
            {gGripAction, "/user/hand/left/input/squeeze/value"},
            {gGripAction, "/user/hand/right/input/squeeze/value"},
            {gGripValueAction, "/user/hand/left/input/squeeze/value"},
            {gGripValueAction, "/user/hand/right/input/squeeze/value"},

            // A/B/X/Y buttons
            {gButtonXAction, "/user/hand/left/input/x/click"},
            {gButtonYAction, "/user/hand/left/input/y/click"},
            {gButtonAAction, "/user/hand/right/input/a/click"},
            {gButtonBAction, "/user/hand/right/input/b/click"},

            // Menu
            {gMenuAction, "/user/hand/left/input/menu/click"},

            // Thumbstick
            {gThumbstickAction, "/user/hand/left/input/thumbstick"},
            {gThumbstickAction, "/user/hand/right/input/thumbstick"},
            {gThumbstickClickAction, "/user/hand/left/input/thumbstick/click"},
            {gThumbstickClickAction, "/user/hand/right/input/thumbstick/click"},

            // Haptic
            {gHapticAction, "/user/hand/left/output/haptic"},
            {gHapticAction, "/user/hand/right/output/haptic"}
    });

    // 6. VALVE INDEX CONTROLLER PROFILE
    SuggestBindings("/interaction_profiles/valve/index_controller", {
            // Poses
            {gPoseAction, "/user/hand/left/input/grip/pose"},
            {gPoseAction, "/user/hand/right/input/grip/pose"},

            // Trigger / Grip
            {gSelectAction, "/user/hand/left/input/trigger/click"},
            {gSelectAction, "/user/hand/right/input/trigger/click"},
            {gTriggerValueAction, "/user/hand/left/input/trigger/value"},
            {gTriggerValueAction, "/user/hand/right/input/trigger/value"},
//            {gGripAction, "/user/hand/left/input/squeeze/value"}, // removed to use gGripValueAction
//            {gGripAction, "/user/hand/right/input/squeeze/value"}, // removed to use gGripValueAction
            {gGripValueAction, "/user/hand/left/input/squeeze/value"},
            {gGripValueAction, "/user/hand/right/input/squeeze/value"},

            // A/B buttons
            {gButtonAAction, "/user/hand/left/input/a/click"},
            {gButtonAAction, "/user/hand/right/input/a/click"},
            {gButtonBAction, "/user/hand/left/input/b/click"},
            {gButtonBAction, "/user/hand/right/input/b/click"},

            // Thumbstick
            {gThumbstickAction, "/user/hand/left/input/thumbstick"},
            {gThumbstickAction, "/user/hand/right/input/thumbstick"},
            {gThumbstickClickAction, "/user/hand/left/input/thumbstick/click"},
            {gThumbstickClickAction, "/user/hand/right/input/thumbstick/click"},

            // Trackpad
            {gTrackpadAction, "/user/hand/left/input/trackpad"},
            {gTrackpadAction, "/user/hand/right/input/trackpad"},
            // The Index profile has no trackpad/click, only trackpad/force (a press;
            // the runtime thresholds it for a boolean action), and one path it lacks
            // can fail the whole suggestion on a strict runtime.
            {gTrackpadClickAction, "/user/hand/left/input/trackpad/force"},
            {gTrackpadClickAction, "/user/hand/right/input/trackpad/force"},
            // Menu (START, the watch): the Index has no menu button for the app (its
            // system button opens the SteamVR dashboard), so a press on the left
            // trackpad is it, as the Touch's left Menu. SteamVR's binding page can move it.
            {gMenuAction, "/user/hand/left/input/trackpad/force"},
            {gTrackpadTouchAction, "/user/hand/left/input/trackpad/touch"},
            {gTrackpadTouchAction, "/user/hand/right/input/trackpad/touch"},

            // Haptic
            {gHapticAction, "/user/hand/left/output/haptic"},
            {gHapticAction, "/user/hand/right/output/haptic"},

            {gGripForceAction, "/user/hand/left/input/squeeze/force"},
            {gGripForceAction, "/user/hand/right/input/squeeze/force"}
    });

    // 7. HTC VIVE CONTROLLER PROFILE
    SuggestBindings("/interaction_profiles/htc/vive_controller", {
            // Poses
            {gPoseAction, "/user/hand/left/input/grip/pose"},
            {gPoseAction, "/user/hand/right/input/grip/pose"},

            // Buttons
            {gSelectAction, "/user/hand/left/input/trigger/click"},
            {gSelectAction, "/user/hand/right/input/trigger/click"},
            {gTriggerValueAction, "/user/hand/left/input/trigger/value"},
            {gTriggerValueAction, "/user/hand/right/input/trigger/value"},
            {gGripAction, "/user/hand/left/input/squeeze/click"},
            {gGripAction, "/user/hand/right/input/squeeze/click"},
            {gMenuAction, "/user/hand/left/input/menu/click"},
            {gMenuAction, "/user/hand/right/input/menu/click"},

            // Trackpad
            {gTrackpadAction, "/user/hand/left/input/trackpad"},
            {gTrackpadAction, "/user/hand/right/input/trackpad"},
            {gTrackpadClickAction, "/user/hand/left/input/trackpad/click"},
            {gTrackpadClickAction, "/user/hand/right/input/trackpad/click"},
            {gTrackpadTouchAction, "/user/hand/left/input/trackpad/touch"},
            {gTrackpadTouchAction, "/user/hand/right/input/trackpad/touch"},

            // Haptic
            {gHapticAction, "/user/hand/left/output/haptic"},
            {gHapticAction, "/user/hand/right/output/haptic"}
    });

    // 8. HP REVERB G2 / WMR PROFILE
    SuggestBindings("/interaction_profiles/hp/mixed_reality_controller", {
            // Poses
            {gPoseAction, "/user/hand/left/input/grip/pose"},
            {gPoseAction, "/user/hand/right/input/grip/pose"},

            // Triggers / grip
            {gTriggerValueAction, "/user/hand/left/input/trigger/value"},
            {gTriggerValueAction, "/user/hand/right/input/trigger/value"},
            {gGripValueAction, "/user/hand/left/input/squeeze/value"},
            {gGripValueAction, "/user/hand/right/input/squeeze/value"},

            // A/B/X/Y buttons
            {gButtonXAction, "/user/hand/left/input/x/click"},
            {gButtonYAction, "/user/hand/left/input/y/click"},
            {gButtonAAction, "/user/hand/right/input/a/click"},
            {gButtonBAction, "/user/hand/right/input/b/click"},

            // Menu
            {gMenuAction, "/user/hand/left/input/menu/click"},
            {gMenuAction, "/user/hand/right/input/menu/click"},

            // Thumbstick
            {gThumbstickAction, "/user/hand/left/input/thumbstick"},
            {gThumbstickAction, "/user/hand/right/input/thumbstick"},
            {gThumbstickClickAction, "/user/hand/left/input/thumbstick/click"},
            {gThumbstickClickAction, "/user/hand/right/input/thumbstick/click"},

            // Haptic
            {gHapticAction, "/user/hand/left/output/haptic"},
            {gHapticAction, "/user/hand/right/output/haptic"}
    });

    // 9. MICROSOFT MOTION CONTROLLER PROFILE (WMR)
    SuggestBindings("/interaction_profiles/microsoft/motion_controller", {
            // Poses
            {gPoseAction, "/user/hand/left/input/grip/pose"},
            {gPoseAction, "/user/hand/right/input/grip/pose"},

            // Buttons
            {gTriggerValueAction, "/user/hand/left/input/trigger/value"},
            {gTriggerValueAction, "/user/hand/right/input/trigger/value"},
            {gGripAction, "/user/hand/left/input/squeeze/click"},
            {gGripAction, "/user/hand/right/input/squeeze/click"},
            {gMenuAction, "/user/hand/left/input/menu/click"},
            {gMenuAction, "/user/hand/right/input/menu/click"},

            // Thumbstick
            {gThumbstickAction, "/user/hand/left/input/thumbstick"},
            {gThumbstickAction, "/user/hand/right/input/thumbstick"},
            {gThumbstickClickAction, "/user/hand/left/input/thumbstick/click"},
            {gThumbstickClickAction, "/user/hand/right/input/thumbstick/click"},

            // Trackpad
            {gTrackpadAction, "/user/hand/left/input/trackpad"},
            {gTrackpadAction, "/user/hand/right/input/trackpad"},
            {gTrackpadClickAction, "/user/hand/left/input/trackpad/click"},
            {gTrackpadClickAction, "/user/hand/right/input/trackpad/click"},
            {gTrackpadTouchAction, "/user/hand/left/input/trackpad/touch"},
            {gTrackpadTouchAction, "/user/hand/right/input/trackpad/touch"},

            // Haptic
            {gHapticAction, "/user/hand/left/output/haptic"},
            {gHapticAction, "/user/hand/right/output/haptic"}
    });


    SuggestBindings("/interaction_profiles/meta/touch_controller_plus", {
            {gPoseAction, "/user/hand/left/input/grip/pose"},
            {gPoseAction, "/user/hand/right/input/grip/pose"},
            {gTriggerValueAction, "/user/hand/left/input/trigger/value"},
            {gTriggerValueAction, "/user/hand/right/input/trigger/value"},
            {gGripValueAction, "/user/hand/left/input/squeeze/value"},
            {gGripValueAction, "/user/hand/right/input/squeeze/value"},
            {gButtonAAction, "/user/hand/right/input/a/click"},
            {gButtonBAction, "/user/hand/right/input/b/click"},
            {gButtonXAction, "/user/hand/left/input/x/click"},
            {gButtonYAction, "/user/hand/left/input/y/click"},
            {gThumbstickAction, "/user/hand/left/input/thumbstick"},
            {gThumbstickAction, "/user/hand/right/input/thumbstick"},
            {gThumbstickClickAction, "/user/hand/left/input/thumbstick/click"},
            {gThumbstickClickAction, "/user/hand/right/input/thumbstick/click"},
            {gHapticAction, "/user/hand/left/output/haptic"},
            {gHapticAction, "/user/hand/right/output/haptic"},
    });


    // 9.5. SONY PLAYSTATION VR2 CONTROLLER PROFILE
    SuggestBindings("/interaction_profiles/sony/playstation_vr2_controller", {
            // Poses
            {gPoseAction, "/user/hand/left/input/grip/pose"},
            {gPoseAction, "/user/hand/right/input/grip/pose"},

            // Triggers / Grip
            {gSelectAction, "/user/hand/left/input/trigger/value"},
            {gSelectAction, "/user/hand/right/input/trigger/value"},
            {gTriggerValueAction, "/user/hand/left/input/trigger/value"},
            {gTriggerValueAction, "/user/hand/right/input/trigger/value"},
            {gGripAction, "/user/hand/left/input/squeeze/value"},
            {gGripAction, "/user/hand/right/input/squeeze/value"},
            {gGripValueAction, "/user/hand/left/input/squeeze/value"},
            {gGripValueAction, "/user/hand/right/input/squeeze/value"},

            // Main buttons (SteamVR generally maps Square/Cross to X/A and Triangle/Circle to Y/B)
            {gButtonXAction, "/user/hand/left/input/x/click"},
            {gButtonYAction, "/user/hand/left/input/y/click"},
            {gButtonAAction, "/user/hand/right/input/a/click"},
            {gButtonBAction, "/user/hand/right/input/b/click"},

            // Menu
            {gMenuAction, "/user/hand/left/input/menu/click"},
            {gMenuAction, "/user/hand/right/input/menu/click"},

            // Joysticks
            {gThumbstickAction, "/user/hand/left/input/thumbstick"},
            {gThumbstickAction, "/user/hand/right/input/thumbstick"},
            {gThumbstickClickAction, "/user/hand/left/input/thumbstick/click"},
            {gThumbstickClickAction, "/user/hand/right/input/thumbstick/click"},

            // Haptic feedback
            {gHapticAction, "/user/hand/left/output/haptic"},
            {gHapticAction, "/user/hand/right/output/haptic"}
    });

    // 10. Attach the ActionSet to the session (REQUIRED before xrBeginSession)
    XrSessionActionSetsAttachInfo attachInfo{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
    attachInfo.countActionSets = 1;
    attachInfo.actionSets = &gActionSet;
    XR_TRY(xrAttachSessionActionSets(g_vrState.session, &attachInfo));

    // 11. Create ActionSpaces for controller poses
    XrActionSpaceCreateInfo spaceInfo{XR_TYPE_ACTION_SPACE_CREATE_INFO};
    spaceInfo.poseInActionSpace.orientation = { 0, 0, 0, 1 };
    spaceInfo.poseInActionSpace.position = {0, 0, 0};
    spaceInfo.action = gPoseAction;

    spaceInfo.subactionPath = subactionPaths[0]; // left
    XR_TRY(xrCreateActionSpace(g_vrState.session, &spaceInfo, &gControllerSpace[0]));

    spaceInfo.subactionPath = subactionPaths[1]; // right
    XR_TRY(xrCreateActionSpace(g_vrState.session, &spaceInfo, &gControllerSpace[1]));

    // 12. Initialize state structures
    for (int i = 0; i < 2; i++) {
        auto& state = gControllerStates[i];
        state.pose = {XR_TYPE_ACTION_STATE_POSE};
        state.select = {XR_TYPE_ACTION_STATE_BOOLEAN};
        state.grip_value = {XR_TYPE_ACTION_STATE_FLOAT};
        state.menu = {XR_TYPE_ACTION_STATE_BOOLEAN};
        state.button_a = {XR_TYPE_ACTION_STATE_BOOLEAN};
        state.button_b = {XR_TYPE_ACTION_STATE_BOOLEAN};
        state.button_x = {XR_TYPE_ACTION_STATE_BOOLEAN};
        state.button_y = {XR_TYPE_ACTION_STATE_BOOLEAN};
        state.thumbstick = {XR_TYPE_ACTION_STATE_VECTOR2F};
        state.thumbstick_click = {XR_TYPE_ACTION_STATE_BOOLEAN};
        state.trackpad = {XR_TYPE_ACTION_STATE_VECTOR2F};
        state.trackpad_click = {XR_TYPE_ACTION_STATE_BOOLEAN};
        state.trackpad_touch = {XR_TYPE_ACTION_STATE_BOOLEAN};
        state.trigger_value = {XR_TYPE_ACTION_STATE_FLOAT};
        state.grip_click = {XR_TYPE_ACTION_STATE_BOOLEAN};

        if (gIsValveIndex){
            state.grip_force = {XR_TYPE_ACTION_STATE_FLOAT};
        }
        state.is_active = false;
        state.is_tracked = false;
    }

    vr_log("[VR_CTRL] Complete initialization completed successfully");
    return XR_SUCCESS;
}

/*
 * A game pad in the headset (a player's suggestion, 2026-11-20): player 1's
 * pad (input.c inputPadVrState) answers as a Touch pair, as the Vision Pro
 * build's does (port/visionos/vos_input.mm, which answers it in its OpenXR
 * runtime instead): the left stick, trigger and shoulder, X and Y as the left
 * controller; the right ones, A and B as the right; Start or Back as the menu
 * button; the d-pad as the left stick. Each is added to what the controllers
 * say themselves (a button held on either, a stick or trigger pushed further),
 * so the launcher, the game and its panels take a pad as they take Touch: the
 * virtual screen's play (PlayMode 0) as the flat game. In stereo the gun
 * still points where a controller does.
 */
static void gevrPadAsTouch(void)
{
#ifndef GEVR_VISIONOS
    float sticks[4], triggers[2];
    unsigned int buttons = 0;
    static bool said;
    if (!inputPadVrState(sticks, triggers, &buttons)) {
        said = false;
        return;
    }
    if (!said) {
        said = true;
        vr_log("[VR_INPUT] a game pad answers as a Touch pair");
    }
    auto press = [](XrActionStateBoolean& st, bool on) {
        if (!st.isActive) {
            st.isActive = XR_TRUE;
            st.currentState = XR_FALSE;
        }
        if (on) st.currentState = XR_TRUE;
    };
    auto pull = [](XrActionStateFloat& st, float v) {
        if (!st.isActive || v > st.currentState) st.currentState = v;
        st.isActive = XR_TRUE;
    };
    auto push = [](XrActionStateVector2f& st, float x, float y) {
        const float mine = x * x + y * y;
        const float theirs = st.currentState.x * st.currentState.x + st.currentState.y * st.currentState.y;
        if (!st.isActive || mine > theirs) st.currentState = XrVector2f{ x, y };
        st.isActive = XR_TRUE;
    };
    for (int h = 0; h < 2; h++) {
        ControllerInputState& st = gControllerStates[h];
        const bool shoulder = (buttons & (h ? INPUT_VRPAD_RB : INPUT_VRPAD_LB)) != 0;
        push(st.thumbstick, sticks[h * 2], sticks[h * 2 + 1]);
        pull(st.trigger_value, triggers[h]);
        press(st.select, triggers[h] > 0.5f);
        pull(st.grip_value, shoulder ? 1.0f : 0.0f);
        press(st.grip_click, shoulder);
        press(st.thumbstick_click, (buttons & (h ? INPUT_VRPAD_RS : INPUT_VRPAD_LS)) != 0);
    }
    press(gControllerStates[0].button_x, (buttons & INPUT_VRPAD_X) != 0);
    press(gControllerStates[0].button_y, (buttons & INPUT_VRPAD_Y) != 0);
    press(gControllerStates[0].menu, (buttons & (INPUT_VRPAD_START | INPUT_VRPAD_BACK)) != 0);
    press(gControllerStates[1].button_a, (buttons & INPUT_VRPAD_A) != 0);
    press(gControllerStates[1].button_b, (buttons & INPUT_VRPAD_B) != 0);
#endif
}

/*
 * The player's hands on the controllers: a button, trigger or grip pressed, a
 * stick pushed, or a tracked controller moved further than a resting one
 * drifts (5 cm, or turned 10 degrees, since it last counted). The file
 * select's attract timeout starts again (front.c gevrMenuActivity); the laser
 * on the screen counts too (vr_openxr.cpp vr_pointer_update). The head's pose
 * never counts, nor a controller lying still or untracked: a headset left on a
 * desk still reaches the cartridge's attract loop after 30 seconds.
 */
extern "C" void gevrMenuActivity(void);
static void gevrVrActivity(void)
{
    static bool held[2], anchored[2];
    static XrPosef anchor[2];
    bool active = false;

    for (int hand = 0; hand < 2; hand++) {
        const ControllerInputState &s = gControllerStates[hand];
        const XrActionStateBoolean *const buttons[] = { &s.select, &s.menu, &s.button_a, &s.button_b, &s.button_x,
                                                        &s.button_y, &s.thumbstick_click, &s.trackpad_click, &s.grip_click };
        bool down = s.trigger_value.currentState > 0.5f || s.grip_value.currentState > 0.5f
                 || fabsf(s.thumbstick.currentState.x) > 0.5f || fabsf(s.thumbstick.currentState.y) > 0.5f;
        for (const XrActionStateBoolean *b : buttons) down = down || b->currentState;
        if (down && !held[hand]) active = true;   // a press, not a hold: a weight on a grip is no player
        held[hand] = down;

        if (!s.is_tracked) {
            anchored[hand] = false;   // found again: from where it is now, not a move
            continue;
        }
        const XrPosef &p = gCtrlPosePlay[hand];
        if (!anchored[hand]) {
            anchor[hand] = p;
            anchored[hand] = true;
            continue;
        }
        const float dx = p.position.x - anchor[hand].position.x, dy = p.position.y - anchor[hand].position.y,
                    dz = p.position.z - anchor[hand].position.z;
        const XrQuaternionf &a = anchor[hand].orientation, &q = p.orientation;
        const float dot = fabsf(a.x * q.x + a.y * q.y + a.z * q.z + a.w * q.w);
        if (dx * dx + dy * dy + dz * dz > 0.05f * 0.05f || dot < 0.9962f) {   // cos(10 deg / 2)
            active = true;
            anchor[hand] = p;
        }
    }
    if (active) gevrMenuActivity();
}

// === INPUT READING FUNCTION (called every frame) ===
XrResult update_vr_controllers(XrTime predicted_time) {
    // 1. Sync the ActionSet
    XrActiveActionSet activeActionSet{};
    activeActionSet.actionSet = gActionSet;
    activeActionSet.subactionPath = XR_NULL_PATH;

    XrActionsSyncInfo syncInfo{XR_TYPE_ACTIONS_SYNC_INFO};
    syncInfo.countActiveActionSets = 1;
    syncInfo.activeActionSets = &activeActionSet;
    XR_TRY(xrSyncActions(g_vrState.session, &syncInfo));

    // 2. Helper to read action states
    auto GetActionState = [&](XrAction action, XrPath subactionPath, auto& state) -> XrResult {
        XrActionStateGetInfo getInfo{XR_TYPE_ACTION_STATE_GET_INFO};
        getInfo.action = action;
        getInfo.subactionPath = subactionPath;

        if constexpr (std::is_same_v<std::decay_t<decltype(state)>, XrActionStateBoolean>) {
            return xrGetActionStateBoolean(g_vrState.session, &getInfo, &state);
        } else if constexpr (std::is_same_v<std::decay_t<decltype(state)>, XrActionStateFloat>) {
            return xrGetActionStateFloat(g_vrState.session, &getInfo, &state);
        } else if constexpr (std::is_same_v<std::decay_t<decltype(state)>, XrActionStateVector2f>) {
            return xrGetActionStateVector2f(g_vrState.session, &getInfo, &state);
        } else if constexpr (std::is_same_v<std::decay_t<decltype(state)>, XrActionStatePose>) {
            return xrGetActionStatePose(g_vrState.session, &getInfo, &state);
        }
        return XR_ERROR_RUNTIME_FAILURE;
    };

    // 3. Read states for each controller
    for (int hand = 0; hand < 2; hand++) {
        auto& state = gControllerStates[hand];
        XrPath handPath = gHandPaths[hand];

        // Pose: validity permits rendering; tracking bits describe confidence.
        state.is_active = false;
        state.is_tracked = false;
        XR_TRY(GetActionState(gPoseAction, handPath, state.pose));
        XrSpaceLocationFlags viewFlags = 0;
        {
            XrSpaceVelocity velocity = { XR_TYPE_SPACE_VELOCITY };
            XrSpaceLocation loc = { XR_TYPE_SPACE_LOCATION };
            loc.next = &velocity;

            XrResult res = xrLocateSpace(gControllerSpace[hand], g_vrState.viewSpace, predicted_time, &loc);

            const XrSpaceLocationFlags f = loc.locationFlags;
            viewFlags = f;
            const bool poseValid = XR_SUCCEEDED(res) && state.pose.isActive &&
                    (f & XR_SPACE_LOCATION_POSITION_VALID_BIT) &&
                    (f & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT);
            const bool fullyTracked = poseValid &&
                    (f & XR_SPACE_LOCATION_POSITION_TRACKED_BIT) &&
                    (f & XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT);

            state.is_tracked = fullyTracked;
            if (poseValid) {
                // OpenXR may keep a valid inferred pose while a controller is
                // occluded by the other hand. Discarding it freezes the gun.
                state.controller_pose = loc.pose;
                spaceLocation = loc;
                state.is_active = true;
            }
            // Do not start a motion throw/melee from inferred velocity.
            gCachedVelocity[hand] = fullyTracked ? velocity : XrSpaceVelocity{ XR_TYPE_SPACE_VELOCITY };
        }

        // Same controller, located against playSpace: the gesture frame.
        {
            XrSpaceVelocity velocity = { XR_TYPE_SPACE_VELOCITY };
            XrSpaceLocation loc = { XR_TYPE_SPACE_LOCATION };
            loc.next = &velocity;

            XrResult res = xrLocateSpace(gControllerSpace[hand], g_vrState.playSpace, predicted_time, &loc);

            const XrSpaceLocationFlags f = loc.locationFlags;
            const bool poseValid = XR_SUCCEEDED(res) && state.pose.isActive &&
                    (f & XR_SPACE_LOCATION_POSITION_VALID_BIT) &&
                    (f & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT);
            const bool fullyTracked = poseValid &&
                    (f & XR_SPACE_LOCATION_POSITION_TRACKED_BIT) &&
                    (f & XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT);

            if (poseValid) gCtrlPosePlay[hand] = loc.pose;
            state.is_tracked = state.is_tracked && fullyTracked;
            gCachedVelocityPlay[hand] = fullyTracked ? velocity : XrSpaceVelocity{ XR_TYPE_SPACE_VELOCITY };

            // Log changes only: correlate visible freezes with usable vs tracked
            // runtime output, without enabling continuous aim logging.
            static int quality[2] = { -1, -1 };
            const int now = state.is_tracked ? 2 : state.is_active ? 1 : 0;
            if (now != quality[hand]) {
                vr_log("[VR_TRACK] physical hand %d %s, view flags 0x%llx play flags 0x%llx", hand,
                       now == 2 ? "tracked" : now == 1 ? "valid inferred" : "invalid; retaining last pose",
                       (unsigned long long)viewFlags, (unsigned long long)f);
                quality[hand] = now;
            }
        }

        // Actions bool
        XR_TRY(GetActionState(gSelectAction, handPath, state.select));
        XR_TRY(GetActionState(gMenuAction, handPath, state.menu));
        XR_TRY(GetActionState(gButtonAAction, handPath, state.button_a));
        XR_TRY(GetActionState(gButtonBAction, handPath, state.button_b));
        XR_TRY(GetActionState(gButtonXAction, handPath, state.button_x));
        XR_TRY(GetActionState(gButtonYAction, handPath, state.button_y));
        XR_TRY(GetActionState(gThumbstickClickAction, handPath, state.thumbstick_click));
        XR_TRY(GetActionState(gTrackpadClickAction, handPath, state.trackpad_click));
        XR_TRY(GetActionState(gTrackpadTouchAction, handPath, state.trackpad_touch));
        XR_TRY(GetActionState(gGripAction, handPath, state.grip_click));

        // Actions float
        XR_TRY(GetActionState(gTriggerValueAction, handPath, state.trigger_value));
        XR_TRY(GetActionState(gGripValueAction, handPath, state.grip_value));

        // Actions 2D
        XR_TRY(GetActionState(gThumbstickAction, handPath, state.thumbstick));
        XR_TRY(GetActionState(gTrackpadAction, handPath, state.trackpad));

        if (gIsValveIndex) {
            XR_TRY(GetActionState(gGripForceAction, handPath, state.grip_force));
        }
    }

    gevrPadAsTouch();
    gevrVrActivity();
    return XR_SUCCESS;
}



// the gevr_fakegrip.txt probe (vr_fake_grip below): pinned hands, grips held
static bool s_fakeGripHave[2], s_fakeGripPress[2];

#ifdef __ANDROID__
// The gevr_vrpress.txt probe: a controller's buttons pressed from a file, so a headset lying on
// the desk can be played by a script. A line each: hand (0 off, 1 gun), button (get_button_state's
// name), when it goes down and for how long, in ms from the file's reading. Looked for twice a
// second and taken away once read.
struct VrFakePress { int hand; char button[20]; long long from, to; };
static VrFakePress s_fakePresses[32];
static int s_fakePressCount;
static bool vr_fake_press(int hand, const char *button)
{
    using namespace std::chrono;
    static long long next;
    const long long now = duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
    if (now >= next) {
        static const char *path = "/sdcard/Android/data/com.gevr.port/files/gevr_vrpress.txt";
        next = now + 500;
        if (FILE *f = gevrControlOpen(path, "r")) {
            char line[128];
            s_fakePressCount = 0;
            while (s_fakePressCount < 32 && fgets(line, sizeof(line), f)) {
                VrFakePress p;
                long from, held;
                if (sscanf(line, "%d %19s %ld %ld", &p.hand, p.button, &from, &held) != 4) continue;
                p.from = now + from;
                p.to = p.from + held;
                s_fakePresses[s_fakePressCount++] = p;
            }
            fclose(f);
            remove(path);
            __android_log_print(ANDROID_LOG_INFO, "GoldenEye-VR", "vrpress: %d presses", s_fakePressCount);
        }
    }
    for (int i = 0; i < s_fakePressCount; i++) {
        const VrFakePress &p = s_fakePresses[i];
        if (p.hand == hand && now >= p.from && now < p.to && strcmp(p.button, button) == 0) return true;
    }
    return false;
}
#endif

// Get a button state
extern "C" bool get_button_state(int hand_index, const char* button_name) {
    if (hand_index < 0 || hand_index > 1) return false;

    //vr_log("[VR_INPUT] get_button_state called: main=%d, button=%s", hand_index, button_name);

    if (hand_index < 0 || hand_index > 1) {
        vr_log("[VR_INPUT] Invalid hand index: %d", hand_index);
        return false;
    }

#ifdef __ANDROID__
    if (vr_fake_press(hand_index, button_name)) return true;
#endif

    // GoldenEye: on Quest the right controller's menu button is the system
    // (Meta) button and never reaches the app, so the game's menu / START is
    // always the left controller's, whichever hand holds the gun. Asked for
    // as hand 0 (port/src/input.c), as before left-handed mode existed.
    if (strcmp(button_name, "menu") == 0) {
        return hand_index == 0 ? gControllerStates[0].menu.currentState : false;
    }

    // Issue #6: a stick's click goes with the stick (get_2d_input), so with
    // SwapJoysticks a left-handed player moves and crouches on the left stick.
    if ((VrSwapJoysticks != 0) && strcmp(button_name, "thumbstick_click") == 0) {
        const int stick = ((VrSwapJoysticks != 0) != (VrLeftHandedMode != 0)) ? 1 - hand_index : hand_index;
        return gControllerStates[stick].thumbstick_click.currentState;
    }

#ifdef __ANDROID__
    // the probe: a pinned hand's grip held from the file (the tests splice this function)
    if (s_fakeGripHave[hand_index] && s_fakeGripPress[hand_index] && strcmp(button_name, "grip") == 0) {
        return true;
    }
#endif

    if (VrLeftHandedMode){
        hand_index = 1 - hand_index;
    }

    const auto& state = gControllerStates[hand_index];

    // vr_log("[VR_INPUT] Controller state: %d: isActive=%d", hand_index, state.is_active);

    if (strcmp(button_name, "trigger") == 0) {
        // vr_log("[VR_INPUT] Trigger state: %d", state.select.currentState);
        return state.select.currentState;
    }

    if (strcmp(button_name, "trigger") == 0) return state.select.currentState;

    if (strcmp(button_name, "grip") == 0) {
        if (gIsValveIndex) {
            static bool gripLatched[2] = {false, false};
            float force = state.grip_force.isActive ? state.grip_force.currentState : state.grip_value.currentState;

            if (gripLatched[hand_index]) {
                if (force < 0.65f) gripLatched[hand_index] = false;
            } else {
                if (force >= 0.85f) gripLatched[hand_index] = true;
            }
            return gripLatched[hand_index];
        }

        if (state.grip_click.isActive && state.grip_click.currentState)
            return true;
        if (state.grip_value.isActive && state.grip_value.currentState >= 0.5f)
            return true;
        return false;
    }

    if (!VrLeftHandedMode) {
        if (strcmp(button_name, "menu") == 0) return state.menu.currentState;
        if (strcmp(button_name, "a") == 0) return state.button_a.currentState;
        if (strcmp(button_name, "b") == 0) return state.button_b.currentState;
        if (strcmp(button_name, "x") == 0) return state.button_x.currentState;
        if (strcmp(button_name, "y") == 0) return state.button_y.currentState;
        if (strcmp(button_name, "thumbstick_click") == 0) return state.thumbstick_click.currentState;
        if (strcmp(button_name, "trackpad_click") == 0) return state.trackpad_click.currentState;
        if (strcmp(button_name, "trackpad_touch") == 0) return state.trackpad_touch.currentState;
    }else{
        if (strcmp(button_name, "menu") == 0) return state.menu.currentState;
        // inverted... hacky fix
        if (strcmp(button_name, "a") == 0) return state.button_x.currentState;
        if (strcmp(button_name, "b") == 0) return state.button_y.currentState;
        if (strcmp(button_name, "x") == 0) return state.button_a.currentState;
        if (strcmp(button_name, "y") == 0) return state.button_b.currentState;
        if (strcmp(button_name, "thumbstick_click") == 0) return state.thumbstick_click.currentState;
        if (strcmp(button_name, "trackpad_click") == 0) return state.trackpad_click.currentState;
        if (strcmp(button_name, "trackpad_touch") == 0) return state.trackpad_touch.currentState;
    }
    return false;
}



extern "C" float get_analog_value(int hand_index, const char* input_name) {
    if (hand_index < 0 || hand_index > 1) return 0.0f;

    if (VrLeftHandedMode){
        hand_index = 1 - hand_index;
    }

    const auto& state = gControllerStates[hand_index];

    if (strcmp(input_name, "trigger") == 0) return state.trigger_value.currentState;
    if (strcmp(input_name, "grip") == 0) {
        if (gIsValveIndex && state.grip_force.isActive)
            return state.grip_force.currentState;
        return state.grip_value.currentState;
    }
    return 0.0f;
}


extern "C" bool get_2d_input(int hand_index, const char* input_name, XrVector2f* value) {
    if (hand_index < 0 || hand_index > 1 || !value) return false;

    // GoldenEye: left-handed mode moves with the right stick and turns with
    // the left, as the off hand moves the player; SwapJoysticks inverts that.
    if ((VrSwapJoysticks != 0) != (VrLeftHandedMode != 0)) {
        hand_index = 1 - hand_index;
    }

    const auto& state = gControllerStates[hand_index];

    if (strcmp(input_name, "thumbstick") == 0 && state.thumbstick.isActive) {
        *value = state.thumbstick.currentState;
        return true;
    }
    if (strcmp(input_name, "trackpad") == 0 && state.trackpad.isActive) {
        *value = state.trackpad.currentState;
        return true;
    }

    return false;
}

// === HAPTIC VIBRATION ===
XrResult trigger_haptic_vibration(int hand_index, float amplitude, float duration, float frequency) {
    if (hand_index < 0 || hand_index > 1) return XR_ERROR_VALIDATION_FAILURE;

    if (VrLeftHandedMode){
        hand_index = 1 - hand_index;
    }

    XrHapticVibration vibration{XR_TYPE_HAPTIC_VIBRATION};
    vibration.amplitude = std::min(1.0f, std::max(0.0f, amplitude)); // Clamp 0-1
    vibration.duration = (duration < 0) ? XR_MIN_HAPTIC_DURATION : static_cast<XrDuration>(duration * 1000000000LL); // Convert to nanoseconds
    vibration.frequency = frequency;

    XrHapticActionInfo hapticInfo{XR_TYPE_HAPTIC_ACTION_INFO};
    hapticInfo.action = gHapticAction;
    hapticInfo.subactionPath = gHandPaths[hand_index];

    XrResult result = xrApplyHapticFeedback(g_vrState.session, &hapticInfo, (XrHapticBaseHeader*)&vibration);
    if (result != XR_SUCCESS) {
        vr_log("[VR_HAPTIC] Hand vibration error %d: %d", hand_index, result);
    }

    return result;
}

XrResult stop_haptic_vibration(int hand_index) {
    if (hand_index < 0 || hand_index > 1) return XR_ERROR_VALIDATION_FAILURE;

    XrHapticActionInfo hapticInfo{XR_TYPE_HAPTIC_ACTION_INFO};
    hapticInfo.action = gHapticAction;
    hapticInfo.subactionPath = gHandPaths[hand_index];

    return xrStopHapticFeedback(g_vrState.session, &hapticInfo);
}


extern "C" {
XrResult trigger_haptic_vibration_c(int hand_index, float amplitude, float duration) {
    return trigger_haptic_vibration(hand_index, amplitude, duration);
}

XrResult trigger_haptic_vibration_freq_c(int hand_index, float amplitude, float duration, float frequency) {
    return trigger_haptic_vibration(hand_index, amplitude, duration, frequency);
}

/* True once the OpenXR session and its haptic action exist (screen mode too). */
int vr_haptics_ready(void) {
    return g_vrState.session != XR_NULL_HANDLE && gHapticAction != XR_NULL_HANDLE;
}

XrResult stop_haptic_vibration_c(int hand_index) {
    return stop_haptic_vibration(hand_index);
}
}


// === DEBUG AND MONITORING FUNCTIONS ===
/*
void log_controller_states() {
    for (int i = 0; i < 2; i++) {
        const auto& state = gControllerStates[i];
        const char* hand_name = (i == 0) ? "LEFT" : "RIGHT";

        if (!state.is_active) {
           // vr_log("[VR_DEBUG] %s controller: INACTIVE", hand_name);
            continue;
        }

        vr_log("[VR_DEBUG] %s controller:", hand_name);
        vr_log("  Position: %.3f, %.3f, %.3f",
               state.controller_pose.position.x,
               state.controller_pose.position.y,
               state.controller_pose.position.z);
        vr_log("  Trigger: %.3f | Grip: %.3f",
               state.trigger_value.currentState,
               state.grip_value.currentState);
        vr_log("  Thumbstick: %.3f, %.3f (click: %d)",
               state.thumbstick.currentState.x,
               state.thumbstick.currentState.y,
               state.thumbstick_click.currentState);
        vr_log("  Buttons: A=%d B=%d X=%d Y=%d Menu=%d",
               state.button_a.currentState,
               state.button_b.currentState,
               state.button_x.currentState,
               state.button_y.currentState,
               state.menu.currentState);
    }
}
*/


// The controllers' interaction profile, for the watch's Controls page
// (src/game/gevr_touch.c: which Touch controllers to draw).
static char gTouchProfile[256];

extern "C" const char *gevrTouchProfileName(void)
{
    return gTouchProfile;
}

bool detect_headset_profile() {
    char profileStr[256] = {};
    uint32_t outLen = 0;
    bool profileFound = false;

    for (int h = 0; h < 2; h++) {
        const char* handName = (h == 0) ? "LEFT" : "RIGHT";
        XrInteractionProfileState profileState{XR_TYPE_INTERACTION_PROFILE_STATE};
        XrResult res = xrGetCurrentInteractionProfile(
                g_vrState.session, gHandPaths[h], &profileState);

        if (XR_FAILED(res) || profileState.interactionProfile == XR_NULL_PATH) {
            vr_log("[VR_CTRL] %s hand: no profile yet (res=%d)", handName, (int)res);
            continue;
        }

        outLen = 0;
        xrPathToString(g_vrState.instance, profileState.interactionProfile,
                       sizeof(profileStr), &outLen, profileStr);
        vr_log("[VR_CTRL] %s hand profile selected is: %s", handName, profileStr);
        profileFound = true;
    }

    if (!profileFound) {
        vr_log("[VR_CTRL] No interaction profile active yet. Will retry.");
        gIsValveIndex = false;
        return false; // Indique que la détection a échoué
    }

    gIsValveIndex = (strstr(profileStr, "valve/index_controller") != nullptr);
    vr_log("[VR_CTRL] IsValveIndex: %d", (int)gIsValveIndex);
    snprintf(gTouchProfile, sizeof(gTouchProfile), "%s", profileStr);
    return true; // Succès
}


//====== LEFT HAND OFFSETS AND ROTATIONS (Manual reloading) ===============================

// Helper : rotate a vector by a quaternion (w,x,y,z)
static void RotVecByQuat(float vx, float vy, float vz,
                         const float q[4],
                         float &ox, float &oy, float &oz)
{
    float qw = q[0], qx = q[1], qy = q[2], qz = q[3];
    float tx = 2.0f * (qy * vz - qz * vy);
    float ty = 2.0f * (qz * vx - qx * vz);
    float tz = 2.0f * (qx * vy - qy * vx);
    ox = vx + qw * tx + qy * tz - qz * ty;
    oy = vy + qw * ty + qz * tx - qx * tz;
    oz = vz + qw * tz + qx * ty - qy * tx;
}


// Helper: applies a pure axis rotation to the quaternion of controller i
// axis: 0=X, 1=Y, 2=Z
// angle: in radians (positive/negative for direction)
void applyCtrlRotation(int i, int axis, float angle) {
    float half = angle * 0.5f;
    float s = sinf(half);
    float c = cosf(half);

    float rotQuat[4] = { c, 0.0f, 0.0f, 0.0f };
    rotQuat[1 + axis] = s; // x=index1, y=index2, z=index3

    float qw = gCtrlQuat[i][0], qx = gCtrlQuat[i][1],
            qy = gCtrlQuat[i][2], qz = gCtrlQuat[i][3];
    float rw = rotQuat[0], rx = rotQuat[1],
            ry = rotQuat[2], rz = rotQuat[3];

    gCtrlQuat[i][0] = qw*rw - qx*rx - qy*ry - qz*rz;
    gCtrlQuat[i][1] = qw*rx + qx*rw + qy*rz - qz*ry;
    gCtrlQuat[i][2] = qw*ry - qx*rz + qy*rw + qz*rx;
    gCtrlQuat[i][3] = qw*rz + qx*ry - qy*rx + qz*rw;
}



// Update the local pull FOR MANUAL RELOADING
void vrUpdateReloadPull(void) {
    if (!sLastPoseGood[0] || !sLastPoseGood[1]) {
        sReloadPrevCaptured = false;
        return;
    }

    float rx = gCtrlPos[0][0] - gCtrlPos[1][0];
    float ry = gCtrlPos[0][1] - gCtrlPos[1][1];
    float rz = gCtrlPos[0][2] - gCtrlPos[1][2];


    if (!sReloadPrevCaptured) {
        sReloadRelPrevX = rx; sReloadRelPrevY = ry; sReloadRelPrevZ = rz;
        sReloadPrevCaptured = true;
        return;
    }

    float dx = rx - sReloadRelPrevX;
    float dy = ry - sReloadRelPrevY;
    float dz = rz - sReloadRelPrevZ;
    sReloadRelPrevX = rx; sReloadRelPrevY = ry; sReloadRelPrevZ = rz;

    const auto& rightPose = gControllerStates[1].controller_pose.orientation;
    float qInv[4] = { rightPose.w, -rightPose.x, -rightPose.y, -rightPose.z };

    float ldx, ldy, ldz;
    RotVecByQuat(dx, dy, dz, qInv, ldx, ldy, ldz);

    // Accumulate on the 3 local axes
    gVrReloadPullLocalX += ldx;
    gVrReloadPullLocalY -= ldz;
    gVrReloadPullLocalZ -= ldy;

}

// SLERP between two quaternions [w,x,y,z], t in [0,1]
void QuatSlerp(const float a[4], const float b[4], float t, float out[4])
{
    float dot = a[0]*b[0] + a[1]*b[1] + a[2]*b[2] + a[3]*b[3];

    float bFlip[4] = {b[0], b[1], b[2], b[3]};
    if (dot < 0.0f) {
        bFlip[0] = -b[0]; bFlip[1] = -b[1];
        bFlip[2] = -b[2]; bFlip[3] = -b[3];
        dot = -dot;
    }

    if (dot > 0.9995f) {
        for (int i = 0; i < 4; i++)
            out[i] = a[i] + t * (bFlip[i] - a[i]);

        float len = sqrtf(out[0]*out[0] + out[1]*out[1] + out[2]*out[2] + out[3]*out[3]);
        if (len > 0.0f) { out[0]/=len; out[1]/=len; out[2]/=len; out[3]/=len; }
        return;
    }

    float theta0 = (float)acos((double)dot);   // not the game's acosf (math_asinfacosf.c)
    float theta  = theta0 * t;
    float sinT0  = sinf(theta0);
    float sinT   = sinf(theta);

    float s0 = cosf(theta) - dot * sinT / sinT0;
    float s1 = sinT / sinT0;

    for (int i = 0; i < 4; i++)
        out[i] = s0 * a[i] + s1 * bFlip[i];
}



// ==========================================================
// WEAPON RECOIL PROFILES (100% on OpenXR side, no engine dependency)
// ==========================================================
struct WeaponRecoilProfile {
    float kickPitch;      // vertical amplitude (rad)
    float kickYaw;        // lateral amplitude (rad)
    float kickPush;       // translation recoil, backward (m)
    float springStiff;    // spring return
    float springDamp;     // damping
};


static WeaponRecoilProfile GetRecoilProfileForWeapon(int wnum)
{
    bool isTwoHandsGrip = VrTwoHandsGun(weaponnum) && get_button_state(0, "grip");

    switch (wnum) {
#if 0 /* PERFECT DARK WEAPON TABLE - NOT YET PORTED TO GOLDENEYE
 *
 * Every case below names a Perfect Dark weapon (WEAPON_FALCON2, WEAPON_MAULER,
 * WEAPON_FARSIGHT, ...). GoldenEye has a different weapon set, so none of these
 * identifiers exist here and the table cannot simply be renamed - deciding which
 * GoldenEye gun gets which recoil profile is tuning work, not a mechanical port.
 *
 * The tuning is kept rather than deleted so that work starts from it. Until then
 * every weapon falls through to the generic profile at the bottom of the switch.
 */
        // --- PISTOLS (one hand only, no two-handed grip) ---
        case WEAPON_FALCON2:
        case WEAPON_FALCON2_SILENCER:
        case WEAPON_FALCON2_SCOPE:
        case WEAPON_MAGSEC4:
        case WEAPON_PP9I:
        case WEAPON_CC13:
            return { 0.025f, 0.010f, -0.60f, 75.0f, 50.0f };

        case WEAPON_DY357MAGNUM:
        case WEAPON_DY357LX:
            return { 0.090f, 0.020f, -1.20f, 60.0f, 15.0f };

            // --- MAULER (no YAW, dry and very powerful translation recoil) ---
        case WEAPON_MAULER:
            if(VR_FUNC_SECONDARY){
                return { 0.020f, 0.000f, -2.20f, 160.0f, 12.0f };
            }else{
                return { 0.015f, 0.000f, -1.50f, 85.0f, 28.0f };
            }

            // --- CLASSIC LIGHT MACHINE GUNS (push significantly reinforced) ---
        case WEAPON_ZZT:
        case WEAPON_DMC:
        case WEAPON_RCP45:
        case WEAPON_KF7SPECIAL:
        case WEAPON_AR53:
                return { 0.003f, 0.004f, -0.500f, 130.0f, 18.0f };

            // --- CYCLONE / KL01313 (no lateral YAW recoil, reinforced push) ---
        case WEAPON_CYCLONE:
        case WEAPON_KL01313:
            if (isTwoHandsGrip) {
                return { 0.004f, 0.000f, -0.180f, 140.0f, 20.0f };
            } else {
                return { 0.012f, 0.000f, -0.500f, 110.0f, 15.0f };
            }

            // --- CMP150 (separated, reinforced push, no YAW) ---
        case WEAPON_CMP150:
                return { 0.006f, 0.000f, -0.400f, 120.0f, 16.0f };

        case WEAPON_RCP120:
            if(VR_FUNC_SECONDARY){
                return { 0.0f, 0.0f, 0.0f, 100.0f, 10.0f };
            }
            else if (isTwoHandsGrip) {
                return { 0.001f, 0.001f, -0.150f, 140.0f, 20.0f };
            } else {
                return { 0.030f, 0.015f, -1.000f, 95.0f, 13.0f };
            }

        case WEAPON_AR34:
        case WEAPON_K7AVENGER:
            if (isTwoHandsGrip) {
                return { 0.001f, 0.001f, -0.150f, 140.0f, 20.0f };
            } else {
                return { 0.030f, 0.015f, -1.000f, 95.0f, 13.0f };
            }

        case WEAPON_SUPERDRAGON:
            if(VR_FUNC_SECONDARY && !isTwoHandsGrip){
                return { 0.140f, 0.020f, -7.000f, 33.0f, 6.0f };
            }else if (isTwoHandsGrip) {
                return { 0.003f, 0.001f, -0.150f, 140.0f, 20.0f };
            } else {
                return { 0.030f, 0.015f, -1.000f, 95.0f, 13.0f };
            }

        case WEAPON_DRAGON:
        case WEAPON_LAPTOPGUN:
        case WEAPON_CALLISTO:
            if (isTwoHandsGrip) {
                return { 0.002f, 0.001f, -0.150f, 140.0f, 20.0f };
            } else {
                return { 0.030f, 0.015f, -1.000f, 95.0f, 13.0f };
            }

            // --- SHOTGUN (HUGE backward recoil) ---
        case WEAPON_SHOTGUN:
            if (isTwoHandsGrip) {
                return { 0.045f, 0.005f, -3.500f, 75.0f, 13.0f };
            } else {
                return { 0.140f, 0.020f, -7.000f, 33.0f, 6.0f };
            }

            // --- PRECISION WEAPONS (HUGE backward recoil) ---
        case WEAPON_SNIPERRIFLE:
        case WEAPON_FARSIGHT:
            if (isTwoHandsGrip) {
                return { 0.01f, 0.01f, -0.150f, 100.0f, 15.0f };
            } else {
                return { 0.140f, 0.020f, -7.000f, 33.0f, 6.0f };
            }

            // --- CROSSBOW (silent single shot, moderate push) ---
        case WEAPON_CROSSBOW:
            return { 0.015f, 0.005f, -0.15f, 90.0f, 25.0f };

            // --- DEVASTATOR / ROCKET LAUNCHER / SLAYER (HUGE backward recoil) ---
        case WEAPON_DEVASTATOR:
        case WEAPON_ROCKETLAUNCHER:
        case WEAPON_SLAYER:
            if (isTwoHandsGrip) {
                return { 0.050f, 0.0f, -5.000f, 35.0f, 5.5f };
            } else {
                return { 0.190f, 0.180f, -7.000f, 25.0f, 3.0f };
            }

            // --- REAPER (backward recoil heavily reinforced in both modes) ---
        case WEAPON_REAPER:
            if(VR_FUNC_SECONDARY && isTwoHandsGrip){
                return { 0.0040f, 0.050f, -0.0, 20.0f, 30.0f };
            }else if(VR_FUNC_SECONDARY && !isTwoHandsGrip){
                return { 0.010f, 0.180f, -0.0f, 20.0f, 20.0f };
            }else if (isTwoHandsGrip) {
                return { 0.0040f, 0.014f, -0.500f, 178.0f, 30.0f };
            } else {
                return { 0.010f, 0.060f, -0.900f, 150.0f, 20.0f };
            }

            // --- ALIEN / ENERGY WEAPONS ---
        case WEAPON_PHOENIX:
            if(VR_FUNC_SECONDARY){
                return { 0.040f, 0.050f, -7.000f, 33.0f, 6.0f };
            }else{
                return { 0.020f, 0.005f, -0.40f, 120.0f, 40.0f };
            }

            // --- SPECIAL WEAPONS AND TOOLS ---
        case WEAPON_TRANQUILIZER:
        case WEAPON_PSYCHOSISGUN:
            return { 0.010f, 0.005f, -0.15f, 100.0f, 60.0f };

        case WEAPON_LASER:
            return { 0.002f, 0.002f, -0.05f, 180.0f, 90.0f };

        case WEAPON_COMBATKNIFE:
        case WEAPON_UNARMED:
        case WEAPON_GRENADE:
        case WEAPON_TIMEDMINE:
        case WEAPON_PROXIMITYMINE:
        case WEAPON_REMOTEMINE:
        case WEAPON_NBOMB:
            return { 0.0f, 0.0f, 0.0f, 100.0f, 10.0f };

#endif /* Perfect Dark weapon table */
        default:
            return { 0.010f, 0.0f, -0.15f, 50.0f, 9.0f }; // generic fallback
    }



}


/*
 * GoldenEye's guns on Perfect Dark VR's profiles above (launcher "Per-gun
 * recoil", VrPerWeaponRecoil), by the nearest PD gun (gevr_recoil.h; the
 * game side names the class and its share, port/src/input.c gevrRecoilFor).
 * Knives, throwables and gadgets do not kick. PD's own two-handed profiles
 * (rifle, shotgun, sniper, launcher) gave way to one rule for every gun,
 * GEVR_RECOIL_TWOHAND_SHARE in vrRecoilKick (user: the pistols and SMGs
 * ignored the hold).
 */
static WeaponRecoilProfile GetRecoilProfileForGEClass(int cls)
{
    switch (cls) {
        case GEVR_RECOIL_PISTOL:
            return { 0.025f, 0.010f, -0.60f, 75.0f, 50.0f };
        case GEVR_RECOIL_MAGNUM:
            return { 0.090f, 0.020f, -1.20f, 60.0f, 15.0f };
        case GEVR_RECOIL_SMG:
            return { 0.003f, 0.004f, -0.500f, 130.0f, 18.0f };
        case GEVR_RECOIL_RIFLE:
            return { 0.030f, 0.015f, -1.000f, 95.0f, 13.0f };
        case GEVR_RECOIL_SHOTGUN:
            return { 0.140f, 0.020f, -7.000f, 33.0f, 6.0f };
        case GEVR_RECOIL_SNIPER:
            return { 0.140f, 0.020f, -7.000f, 33.0f, 6.0f };
        case GEVR_RECOIL_LAUNCHER:
            return { 0.190f, 0.180f, -7.000f, 25.0f, 3.0f };
        case GEVR_RECOIL_LASER:
            return { 0.002f, 0.002f, -0.05f, 180.0f, 90.0f };
        case GEVR_RECOIL_TASER:
            return { 0.010f, 0.005f, -0.15f, 100.0f, 60.0f };
        default:
            return { 0.0f, 0.0f, 0.0f, 100.0f, 10.0f };
    }
}

static float sRecoilQuat[2][4]  = { {1,0,0,0}, {1,0,0,0} };
static float sRecoilVelPitch[2] = { 0.0f, 0.0f };
static float sRecoilVelYaw[2]   = { 0.0f, 0.0f };
static float sRecoilPosOffset[2][3] = { {0,0,0}, {0,0,0} };
static float sRecoilVelPush[2]  = { 0.0f, 0.0f };
/* the spring each hand settles with: its last shot's gun (vrRecoilKick) */
static WeaponRecoilProfile sRecoilProfile[2] = { { 0.010f, 0.0f, -0.15f, 50.0f, 9.0f },
                                                 { 0.010f, 0.0f, -0.15f, 50.0f, 9.0f } };

static float RecoilRandf()
{
    return (float)rand() / (float)RAND_MAX; // 0..1, purely local, no engine dependency
}

static void RecoilFireImpulse(int handIndex, const WeaponRecoilProfile& p)
{
    float randSide = (RecoilRandf() - 0.5f) * 2.0f; // -1..1

    sRecoilVelPitch[handIndex] += -p.kickPitch * p.springStiff;
    sRecoilVelYaw[handIndex]   +=  p.kickYaw   * randSide * p.springStiff;
    sRecoilVelPush[handIndex]  += -p.kickPush  * p.springStiff;
}

extern "C" void vrRecoilNotifyShotFired(int handnum)
{
    if (handnum != 0 && handnum != 1) return;

    // handnum comes from the game: HANDRIGHT=0, HANDLEFT=1
    // gControllerStates/gCtrlQuat follow the OpenXR convention: 0=left, 1=right
    // => the index must be inverted here
    int ctrlIndex = 1 - handnum;

    WeaponRecoilProfile profile = GetRecoilProfileForWeapon(weaponnum);
    RecoilFireImpulse(ctrlIndex, profile);
}

/*
 * GoldenEye: a shot from the local player's gun (port/src/input.c
 * gevrRumbleGunfire), gunhand GUNRIGHT 0 or GUNLEFT 1; the logical controller
 * is the other way round, as vrRecoilNotifyShotFired has it. The kick shows
 * through the grip poses the game reads (gevrRecoilGripPose).
 */
extern "C" int gevrStereoTwoHandGun(void);
extern "C" int gevrStereoTwoHandGrip(void);   // bondview2.c: issue #35's hold
// Held with both hands, every gun keeps only this share of its kick: next to
// none, as in the original game (user).
#define GEVR_RECOIL_TWOHAND_SHARE 0.1f
extern "C" void vrRecoilKick(int gunhand, int recoilClass, float strength)
{
    if (!VrPerWeaponRecoil || (gunhand != 0 && gunhand != 1)) return;
    const int ctrl = 1 - gunhand;
    WeaponRecoilProfile p = GetRecoilProfileForGEClass(recoilClass);
    // the gun's own share of its class's kick (port/src/input.c gevrRecoilFor),
    // and the two-handed hold's
    if (gunhand == gevrStereoTwoHandGun() && gevrStereoTwoHandGrip() != 0) {
        strength *= GEVR_RECOIL_TWOHAND_SHARE;
    }
    p.kickPitch *= strength;
    p.kickYaw *= strength;
    p.kickPush *= strength;
    sRecoilProfile[ctrl] = p;
    RecoilFireImpulse(ctrl, p);
}

/*
 * The spring's offset on a grip pose the game reads (gevrVrGripPoseCamera,
 * gevrVrGripPoseSteady): pos in metres, quat x y z w, view space. In the
 * grip's own frame the barrel is -Y, up is -Z and back +Y (bondview2.c
 * gevrGripAxesRaw), so the muzzle lifts about +X, swings about Z, and the
 * push (PD's centimetres) goes along +Y.
 */
static void gevrRecoilGripPose(int hand, float pos[3], float quat[4])
{
    if (!VrPerWeaponRecoil || hand < 0 || hand > 1) return;
    const float lift = -2.0f * sRecoilQuat[hand][1];   // PD kicks its pitch negative: muzzle up
    const float swing = 2.0f * sRecoilQuat[hand][2];
    const float push = sRecoilPosOffset[hand][2] / 100.0f;
    if (fabsf(lift) < 1e-5f && fabsf(swing) < 1e-5f && fabsf(push) < 1e-6f) return;

    // q * rot(+X, lift) * rot(Z, swing), Hamilton products in x y z w
    const float sx = sinf(lift * 0.5f), cx = cosf(lift * 0.5f);
    const float sz = sinf(swing * 0.5f), cz = cosf(swing * 0.5f);
    const float lx = sx * cz, ly = -sx * sz, lz = cx * sz, lw = cx * cz;   // rot(X) * rot(Z)
    const float qx = quat[0], qy = quat[1], qz = quat[2], qw = quat[3];
    float nx = qw * lx + qx * lw + qy * lz - qz * ly;
    float ny = qw * ly - qx * lz + qy * lw + qz * lx;
    float nz = qw * lz + qx * ly - qy * lx + qz * lw;
    float nw = qw * lw - qx * lx - qy * ly - qz * lz;
    const float len = sqrtf(nx * nx + ny * ny + nz * nz + nw * nw);
    if (len > 1e-6f) { nx /= len; ny /= len; nz /= len; nw /= len; }

    // the grip's +Y in view space: column 1 of q's rotation
    const float bx = 2.0f * (qx * qy - qw * qz);
    const float by = 1.0f - 2.0f * (qx * qx + qz * qz);
    const float bz = 2.0f * (qy * qz + qw * qx);
    pos[0] += bx * push;
    pos[1] += by * push;
    pos[2] += bz * push;
    quat[0] = nx; quat[1] = ny; quat[2] = nz; quat[3] = nw;
}

static void RecoilUpdate(int handIndex, float dt, const WeaponRecoilProfile& p)
{
    // --- Rotation (pitch/yaw) ---
    float curPitch = 2.0f * sRecoilQuat[handIndex][1];
    float curYaw   = 2.0f * sRecoilQuat[handIndex][2];

    float accPitch = -p.springStiff * curPitch - p.springDamp * sRecoilVelPitch[handIndex];
    float accYaw   = -p.springStiff * curYaw   - p.springDamp * sRecoilVelYaw[handIndex];

    sRecoilVelPitch[handIndex] += accPitch * dt;
    sRecoilVelYaw[handIndex]   += accYaw   * dt;

    float newPitch = curPitch + sRecoilVelPitch[handIndex] * dt;
    float newYaw   = curYaw   + sRecoilVelYaw[handIndex]   * dt;

    float hp = newPitch * 0.5f, hy = newYaw * 0.5f;
    float qX[4] = { cosf(hp), sinf(hp), 0.0f, 0.0f };
    float qY[4] = { cosf(hy), 0.0f, sinf(hy), 0.0f };

    float w1=qY[0], x1=qY[1], y1=qY[2], z1=qY[3];
    float w2=qX[0], x2=qX[1], y2=qX[2], z2=qX[3];

    sRecoilQuat[handIndex][0] = w1*w2 - x1*x2 - y1*y2 - z1*z2;
    sRecoilQuat[handIndex][1] = w1*x2 + x1*w2 + y1*z2 - z1*y2;
    sRecoilQuat[handIndex][2] = w1*y2 - x1*z2 + y1*w2 + z1*x2;
    sRecoilQuat[handIndex][3] = w1*z2 + x1*y2 - y1*x2 + z1*w2;

    // --- Translation (backward push, local Z axis) ---
    float curPush = sRecoilPosOffset[handIndex][2];
    float accPush = -p.springStiff * curPush - p.springDamp * sRecoilVelPush[handIndex];
    sRecoilVelPush[handIndex] += accPush * dt;
    sRecoilPosOffset[handIndex][2] = curPush + sRecoilVelPush[handIndex] * dt;
}


static void RecoilApplyToControllerPose(int handIndex, float outQuat[4], float outPos[3])
{
    float w1=outQuat[0], x1=outQuat[1], y1=outQuat[2], z1=outQuat[3];
    float w2=sRecoilQuat[handIndex][0], x2=sRecoilQuat[handIndex][1];
    float y2=sRecoilQuat[handIndex][2], z2=sRecoilQuat[handIndex][3];

    outQuat[0] = w1*w2 - x1*x2 - y1*y2 - z1*z2;
    outQuat[1] = w1*x2 + x1*w2 + y1*z2 - z1*y2;
    outQuat[2] = w1*y2 - x1*z2 + y1*w2 + z1*x2;
    outQuat[3] = w1*z2 + x1*y2 - y1*x2 + z1*w2;

    // Apply translation recoil in the controller's local space
    float lx = sRecoilPosOffset[handIndex][0];
    float ly = sRecoilPosOffset[handIndex][1];
    float lz = sRecoilPosOffset[handIndex][2];

    float rx, ry, rz;
    RotVecByQuat(lx, ly, lz, outQuat, rx, ry, rz); // already available in your file

    outPos[0] += rx;
    outPos[1] += ry;
    outPos[2] += rz;
}


extern XrQuaternionf YawToQuaternion(float angleDegrees);
extern XrVector3f RotateVectorY(XrVector3f v, float angleDegrees);
extern XrQuaternionf MultiplyQuaternions(XrQuaternionf q1, XrQuaternionf q2);
extern float g_yawOffsetDegrees;



void controller_pose() {

    static bool profileDetected = false;
    if (!profileDetected) {
        // Wait for the controllers to become active and physically tracked
        if (gControllerStates[0].is_active && gControllerStates[1].is_active) {
            // profileDetected is only set to true if a valid profile is returned
            profileDetected = detect_headset_profile();
        }
    }

    for (int i = 0; i < 2; i++) {
        // --- INVERSION LOGIC HERE ---
        // If left-handed mode is ON:
        // i=0 (logical Left Hand) will read sourceIndex=1 (physical Right Controller)
        // i=1 (logical Right Hand) will read sourceIndex=0 (physical Left Controller)
        int sourceIndex = VrLeftHandedMode ? (1 - i) : i;

        const auto& state = gControllerStates[sourceIndex]; // On utilise sourceIndex
        const char *handname = (i == 0) ? "LEFT" : "RIGHT";

        auto HoldLastWeaponPose = [&]() {
            vr_ctrl_velocity[i][0] = 0.0f;
            vr_ctrl_velocity[i][1] = 0.0f;
            vr_ctrl_velocity[i][2] = 0.0f;
            vr_ctrl_velocity_play[i][0] = 0.0f;
            vr_ctrl_velocity_play[i][1] = 0.0f;
            vr_ctrl_velocity_play[i][2] = 0.0f;
        };

        if (!state.is_active) {
            HoldLastWeaponPose();
            // Actual tracking loss reported by the runtime:
            // allow re-anchoring on the next valid pose.
            sLastPoseGood[i] = false;
            sRejectStreak[i] = 0;
            continue;
        }

        // --- Gesture frame: publish the play-space pose/velocity verbatim ---
        // Deliberately none of the conditioning applied below. Gesture maths
        // needs the rotation and the velocity to live in the same basis, and
        // the mirror/offset/recoil that the weapon pose needs would break that.
        vr_ctrl_quat_play[i][0] = gCtrlPosePlay[sourceIndex].orientation.w;
        vr_ctrl_quat_play[i][1] = gCtrlPosePlay[sourceIndex].orientation.x;
        vr_ctrl_quat_play[i][2] = gCtrlPosePlay[sourceIndex].orientation.y;
        vr_ctrl_quat_play[i][3] = gCtrlPosePlay[sourceIndex].orientation.z;

        if (gCachedVelocityPlay[sourceIndex].velocityFlags & XR_SPACE_VELOCITY_LINEAR_VALID_BIT) {
            vr_ctrl_velocity_play[i][0] = gCachedVelocityPlay[sourceIndex].linearVelocity.x;
            vr_ctrl_velocity_play[i][1] = gCachedVelocityPlay[sourceIndex].linearVelocity.y;
            vr_ctrl_velocity_play[i][2] = gCachedVelocityPlay[sourceIndex].linearVelocity.z;
        } else {
            vr_ctrl_velocity_play[i][0] = 0.0f;
            vr_ctrl_velocity_play[i][1] = 0.0f;
            vr_ctrl_velocity_play[i][2] = 0.0f;
        }

// --- Raw OpenXR position ---
        float rawX = state.controller_pose.position.x * 100.0f;
        float rawY = state.controller_pose.position.y * 100.0f;
        float rawZ = state.controller_pose.position.z * 100.0f;

        // --- Raw OpenXR quaternion ---
        float rawQuat[4] = {
                state.controller_pose.orientation.w,
                -state.controller_pose.orientation.x,
                state.controller_pose.orientation.y,
                -state.controller_pose.orientation.z
        };

        // --- FIX: Strict validation of raw data ---
        bool isDataValid = true;

        // 1. Reject corrupted positions (NaN)
        if (std::isnan(rawX) || std::isnan(rawY) || std::isnan(rawZ)) {
            isDataValid = false;
        }

        // 2. Reject empty or corrupted quaternions
        float quatLengthSq = rawQuat[0]*rawQuat[0] + rawQuat[1]*rawQuat[1] +
                             rawQuat[2]*rawQuat[2] + rawQuat[3]*rawQuat[3];

        if (quatLengthSq < 0.01f || std::isnan(quatLengthSq)) {
            isDataValid = false;
        }

        // 3. Identity pose in view-space = weapon stuck to the headset (SteamVR / PSVR2 out of view)
        {
            float posLenSq = rawX*rawX + rawY*rawY + rawZ*rawZ;
            if (posLenSq < 3.0f * 3.0f) {
                isDataValid = false;
            }
        }

        // 4. Impossible jump in 1 frame (PSVR2 IMU "flies away" while remaining TRACKED)
        //    Only if we already had a good pose: accept it when tracking is reacquired.
        if (isDataValid && sLastPoseGood[i]) {
            float dx = rawX - sLastRawPos[i][0];
            float dy = rawY - sLastRawPos[i][1];
            float dz = rawZ - sLastRawPos[i][2];
            if (dx*dx + dy*dy + dz*dz > 50.0f * 50.0f) {
                isDataValid = false;
            }
        }

        if (!isDataValid) {
            // If the same "suspicious" position persists for several consecutive frames,
            // accept it as the new reference. Handles:
            //  - PSVR2 IMU drift that eventually stabilizes,
            //  - actual repositioning after tracking loss,
            // while rejecting an isolated one-frame spike.
            float ddx = rawX - sRejectPos[i][0];
            float ddy = rawY - sRejectPos[i][1];
            float ddz = rawZ - sRejectPos[i][2];
            if (sRejectStreak[i] > 0 && (ddx*ddx + ddy*ddy + ddz*ddz) < 4.0f * 4.0f) {
                sRejectStreak[i]++;
            } else {
                sRejectStreak[i] = 1;
                sRejectPos[i][0] = rawX;
                sRejectPos[i][1] = rawY;
                sRejectPos[i][2] = rawZ;
            }

            if (sRejectStreak[i] < 15) {   // ~170 ms à 90 Hz
                HoldLastWeaponPose();
                continue;
            }
        }

        sLastPoseGood[i] = true;
        sLastRawPos[i][0] = rawX;
        sLastRawPos[i][1] = rawY;
        sLastRawPos[i][2] = rawZ;
        sRejectStreak[i] = 0;

        // Save the raw version, before any SLERP, for uses
        // that must follow the controller with no delay (e.g. left-hand HUD layer)
        gCtrlQuatRaw[i][0] = rawQuat[0];
        gCtrlQuatRaw[i][1] = rawQuat[1];
        gCtrlQuatRaw[i][2] = rawQuat[2];
        gCtrlQuatRaw[i][3] = rawQuat[3];

        // --- Determine whether grip is pressed for THIS controller ---
        gripPressed = (sourceIndex == 1) ? (vr_button_R_grip != 0) : (vr_button_L_grip != 0);
        /* The scoped-weapon list below is Perfect Dark's (Sniper Rifle, Laptop
         * Gun, FarSight, ...). Not used for GoldenEye: steadying a zoomed
         * headset view was tried for the sniper (issue #40) and was worse -
         * a scope in the lens replaces the headset zoom. */
        WepCanZoom = false;
#if 0 /* Perfect Dark scoped weapons - not yet ported to GoldenEye */
        WepCanZoom = weaponnum == WEAPON_SNIPERRIFLE
                     || weaponnum == WEAPON_MAGSEC4
                     || weaponnum == WEAPON_LAPTOPGUN
                     || weaponnum == WEAPON_FARSIGHT
                     || weaponnum == WEAPON_DRAGON
                     || weaponnum == WEAPON_SUPERDRAGON
                     || weaponnum == WEAPON_K7AVENGER
                     || weaponnum == WEAPON_AR34
                     || weaponnum == WEAPON_FALCON2_SCOPE;
#endif /* Perfect Dark scoped weapons */


        if (gripPressed && WepCanZoom) {
            // --- Initialization on the first frame with grip ---
            if (!sSmoothedInit[i]) {
                sSmoothedPos[i][0]  = rawX;
                sSmoothedPos[i][1]  = rawY;
                sSmoothedPos[i][2]  = rawZ;
                sSmoothedQuat[i][0] = rawQuat[0];
                sSmoothedQuat[i][1] = rawQuat[1];
                sSmoothedQuat[i][2] = rawQuat[2];
                sSmoothedQuat[i][3] = rawQuat[3];
                sSmoothedInit[i]    = true;
            }

            // --- POSITION smoothing (EMA filter) ---
            sSmoothedPos[i][0] = CTRL_SMOOTH_ALPHA_POS * rawX + (1.0f - CTRL_SMOOTH_ALPHA_POS) * sSmoothedPos[i][0];
            sSmoothedPos[i][1] = CTRL_SMOOTH_ALPHA_POS * rawY + (1.0f - CTRL_SMOOTH_ALPHA_POS) * sSmoothedPos[i][1];
            sSmoothedPos[i][2] = CTRL_SMOOTH_ALPHA_POS * rawZ + (1.0f - CTRL_SMOOTH_ALPHA_POS) * sSmoothedPos[i][2];

            gCtrlPos[i][0] = sSmoothedPos[i][0];
            gCtrlPos[i][1] = sSmoothedPos[i][1];
            gCtrlPos[i][2] = sSmoothedPos[i][2];

            // --- ROTATION smoothing (SLERP) ---
            float slerpResult[4];
            QuatSlerp(sSmoothedQuat[i], rawQuat, CTRL_SMOOTH_ALPHA_ROT_GRIP, slerpResult);
            sSmoothedQuat[i][0] = slerpResult[0];
            sSmoothedQuat[i][1] = slerpResult[1];
            sSmoothedQuat[i][2] = slerpResult[2];
            sSmoothedQuat[i][3] = slerpResult[3];

            gCtrlQuat[i][0] = sSmoothedQuat[i][0];
            gCtrlQuat[i][1] = sSmoothedQuat[i][1];
            gCtrlQuat[i][2] = sSmoothedQuat[i][2];
            gCtrlQuat[i][3] = sSmoothedQuat[i][3];

        } else {
            // --- Grip released: raw position, but slightly smoothed rotation ---
            sSmoothedInit[i] = false;

            // Position: raw, no lag
            gCtrlPos[i][0] = rawX;
            gCtrlPos[i][1] = rawY;
            gCtrlPos[i][2] = rawZ;

            // Rotation: light permanent SLERP (high-frequency anti-jitter)
            // Initialize the quaternion buffer if necessary

            if (!sQuatIdleInit_reset[i]) {
                sSmoothedQuat[i][0] = rawQuat[0];
                sSmoothedQuat[i][1] = rawQuat[1];
                sSmoothedQuat[i][2] = rawQuat[2];
                sSmoothedQuat[i][3] = rawQuat[3];
                sQuatIdleInit_reset[i] = true;
            }

            float slerpResult[4];
            QuatSlerp(sSmoothedQuat[i], rawQuat, CTRL_SMOOTH_ALPHA_ROT_IDLE, slerpResult);
            sSmoothedQuat[i][0] = slerpResult[0];
            sSmoothedQuat[i][1] = slerpResult[1];
            sSmoothedQuat[i][2] = slerpResult[2];
            sSmoothedQuat[i][3] = slerpResult[3];

            gCtrlQuat[i][0] = sSmoothedQuat[i][0];
            gCtrlQuat[i][1] = sSmoothedQuat[i][1];
            gCtrlQuat[i][2] = sSmoothedQuat[i][2];
            gCtrlQuat[i][3] = sSmoothedQuat[i][3];
        }

        // --- Rotation OFFSET (1.0 rad around X) --- identical to the original
        float offsetAngle = 1.5708f;
        float halfAngle   = offsetAngle * 0.5f;
        float sinHalf     = sinf(halfAngle);
        float cosHalf     = cosf(halfAngle);
        float offsetQuat[4] = {cosHalf, sinHalf, 0.0f, 0.0f};

        float w1=gCtrlQuat[i][0], x1=gCtrlQuat[i][1], y1=gCtrlQuat[i][2], z1=gCtrlQuat[i][3];
        float w2=offsetQuat[0],   x2=offsetQuat[1],   y2=offsetQuat[2],   z2=offsetQuat[3];
        gCtrlQuat[i][0] = w1*w2 - x1*x2 - y1*y2 - z1*z2;
        gCtrlQuat[i][1] = w1*x2 + x1*w2 + y1*z2 - z1*y2;
        gCtrlQuat[i][2] = w1*y2 - x1*z2 + y1*w2 + z1*x2;
        gCtrlQuat[i][3] = w1*z2 + x1*y2 - y1*x2 + z1*w2;


// Apply the same 90° X offset to the raw version
// to stay consistent with gCtrlQuat; otherwise the unsmoothed HUD
// ends up incorrectly oriented relative to the rest (weapon, recoil, etc.)
        float rw1 = gCtrlQuatRaw[i][0], rx1 = gCtrlQuatRaw[i][1], ry1 = gCtrlQuatRaw[i][2], rz1 = gCtrlQuatRaw[i][3];
        gCtrlQuatRaw[i][0] = rw1*w2 - rx1*x2 - ry1*y2 - rz1*z2;
        gCtrlQuatRaw[i][1] = rw1*x2 + rx1*w2 + ry1*z2 - rz1*y2;
        gCtrlQuatRaw[i][2] = rw1*y2 - rx1*z2 + ry1*w2 + rz1*x2;
        gCtrlQuatRaw[i][3] = rw1*z2 + rx1*y2 - ry1*x2 + rz1*w2;


        // VR Recoil
        if (VrWeaponRecoil) {
            static float sRecoilLastTime = 0.0f;
            float dt = 1.0f / 90.0f; // approx VR frametime, or retrieve via XrTime delta if available
            RecoilUpdate(i, dt, VrPerWeaponRecoil ? sRecoilProfile[i] : GetRecoilProfileForWeapon(weaponnum));
            RecoilApplyToControllerPose(i, gCtrlQuat[i], gCtrlPos[i]);
        }



        // --- Velocities ---
        if (gCachedVelocity[sourceIndex].velocityFlags & XR_SPACE_VELOCITY_LINEAR_VALID_BIT) {
            vr_ctrl_velocity[i][0] = gCachedVelocity[sourceIndex].linearVelocity.x;
            vr_ctrl_velocity[i][1] = gCachedVelocity[sourceIndex].linearVelocity.y;
            vr_ctrl_velocity[i][2] = gCachedVelocity[sourceIndex].linearVelocity.z;
        } else {
            vr_ctrl_velocity[i][0] = 0.0f;
            vr_ctrl_velocity[i][1] = 0.0f;
            vr_ctrl_velocity[i][2] = 0.0f;
        }


    }

    vrUpdateReloadPull();
}


// Active Menu selecton pointer
extern float vr_pointer_scale = 0.45f;
extern float vr_pointer_pitch_deg = -15.0f;
extern float vr_pointer_smoothing = 0.6f;


static float s_last_proj_x = 0.0f;
static float s_last_proj_y = 0.0f;
static float s_center_x = 0.0f;
static float s_center_y = 0.0f;


extern "C" bool vr_get_menu_pointer_coords(float *out_x, float *out_y, bool is_first_frame) {
    int handIndex = VrLeftHandedMode ? 0 : 1;

    if (!gControllerStates[handIndex].is_active) return false;

    float pitch_rad = vr_pointer_pitch_deg * (3.1415926535f / 180.0f);
    float base_x = 0.0f;
    float base_y = sinf(pitch_rad);
    float base_z = -cosf(pitch_rad);

    float fwdX, fwdY, fwdZ;
    RotVecByQuat(base_x, base_y, base_z, gCtrlQuatRaw[handIndex], fwdX, fwdY, fwdZ);

    if (fwdZ >= 0.0f) return false;

    float proj_x = fwdX / -fwdZ;
    float proj_y = fwdY / -fwdZ;


    if (is_first_frame) {
        s_center_x = proj_x;
        s_center_y = proj_y;

        s_last_proj_x = proj_x;
        s_last_proj_y = proj_y;
    } else {
        proj_x = s_last_proj_x + (1.0f - vr_pointer_smoothing) * (proj_x - s_last_proj_x);
        proj_y = s_last_proj_y + (1.0f - vr_pointer_smoothing) * (proj_y - s_last_proj_y);
        s_last_proj_x = proj_x;
        s_last_proj_y = proj_y;
    }

    float rel_x = proj_x - s_center_x;
    float rel_y = proj_y - s_center_y;

    const float scale = 127.0f / vr_pointer_scale;

    *out_x = rel_x * scale;
    *out_y = rel_y * scale;

    return true;
}







/*
// === USAGE EXAMPLE ===
void example_vr_input_usage() {

    XrPosef leftPose, rightPose;
    if (get_controller_pose(0, &leftPose)) {
        // Use the left controller pose
        vr_log("Left controller at: %.2f %.2f %.2f",
               leftPose.position.x, leftPose.position.y, leftPose.position.z);
    }

    // Detect button press
    if (get_button_state(1, "a")) {
        vr_log("Right-hand A button pressed!");
        trigger_haptic_vibration(1, 0.5f, 0.1f); // Light vibration
    }

    // Read analog values
    float rightTrigger = get_analog_value(1, "trigger");
    if (rightTrigger > 0.5f) {
        vr_log("Right trigger at %.2f%%", rightTrigger * 100);
    }

    // Read the joystick
    XrVector2f thumbstick;
    if (get_2d_input(0, "thumbstick", &thumbstick)) {
        if (fabsf(thumbstick.x) > 0.1f || fabsf(thumbstick.y) > 0.1f) {
            vr_log("Left joystick: %.2f, %.2f", thumbstick.x, thumbstick.y);
        }
    }
}
*/


// ============================================================================
// GoldenEye: raise the left wrist and look down at it, as if reading a watch,
// to open the game's watch (port/src/input.c presses START after a short hold).
// Every one of these must hold together - the first version fired on the arm
// or the head alone:
//  - the head is pitched down at least ~20 degrees (play space, gRawHeadQ);
//  - the left controller is raised: no more than 45 cm below the eyes (a
//    hanging arm sits ~70 cm below), within 50 cm of them;
//  - it is in front of the eyes, inside ~32 degrees of the view direction;
//  - the back of the wrist faces the eyes: for a left hand round the grip the
//    palm is the controller's +X side, the back of the hand its -X side.
// The controller pose is located in view space (update_vr_controllers).
// Returns 1 while the pose holds. Nothing here is from Perfect Dark VR; GEVR PC
// lists a forearm watch as wanted but not built (NOTE-ARM-WATCH-PAUSE-PANEL).
// ============================================================================
/*
 * GoldenEye: the stereo code asks for hands by role - 0 the off hand (watch,
 * left arm), 1 the gun hand - as Perfect Dark VR's get_button_state and
 * gCtrl* poses do. LeftHandedMode (issue #6) swaps which physical controller
 * plays each role; these functions read gControllerStates / gCtrlPosePlay /
 * the camera snapshot, which are indexed by physical controller.
 */
static inline int gevrPhysHand(int hand) { return VrLeftHandedMode ? 1 - hand : hand; }

/*
 * The watch's Controls page (src/game/gevr_touch.c) moves each drawn
 * controller as the one in that hand: by physical controller (0 left, 1
 * right), whatever role it plays. buttons: bit 0 the lower face button (X on
 * the left, A on the right), 1 the upper (Y, B), 2 Menu (the left one's; the
 * right one's is Meta's), 3 the stick's click. Returns whether it is tracked.
 */
extern "C" int gevrTouchPadState(int phys, float *trigger, float *grip, float *stickx, float *sticky, int *buttons)
{
    *trigger = *grip = *stickx = *sticky = 0.0f;
    *buttons = 0;
    if (phys < 0 || phys > 1) {
        return 0;
    }
    const ControllerInputState& st = gControllerStates[phys];
    *trigger = st.trigger_value.isActive ? st.trigger_value.currentState : (st.select.currentState ? 1.0f : 0.0f);
    *grip = st.grip_value.isActive ? st.grip_value.currentState : (st.grip_click.currentState ? 1.0f : 0.0f);
    if (st.thumbstick.isActive) {
        *stickx = st.thumbstick.currentState.x;
        *sticky = st.thumbstick.currentState.y;
    }
    int b = 0;
    if (phys == 0 ? st.button_x.currentState : st.button_a.currentState) b |= 1;
    if (phys == 0 ? st.button_y.currentState : st.button_b.currentState) b |= 2;
    if (phys == 0 && st.menu.currentState) b |= 4;
    if (st.thumbstick_click.currentState) b |= 8;
    *buttons = b;
    return st.is_active ? 1 : 0;
}

extern "C" int gevrWatchFaceGripNormal(float out[3]);   // bondview2.c: GE-X's held watch face

/*
 * Talk in a headset (Options > Voice, Talk: push to talk or toggle; net_voice.c): a
 * hand held at the mouth, as a radio is. Every button, stick, trigger and grip of the
 * Touch pair has its job in play; the mouth has none. which (VrTalkGesture): 0 the off
 * hand, 1 the gun hand, 2 either, 3 none. The zone, in the head's own axes (the grip
 * poses are head space: +X right, +Y up, -Z ahead): 10 cm round a point 10 cm under the
 * eyes and 7 cm ahead; held there 0.15 s it talks, until the hand is 13 cm out.
 */
extern "C" int gevrVrTalkGesture(int which)
{
    static bool on[2];
    static std::chrono::steady_clock::time_point since[2];
    static bool inside[2];
    const auto now = std::chrono::steady_clock::now();
    int talking = 0;
    for (int role = 0; role < 2; role++) {
        const ControllerInputState& st = gControllerStates[gevrPhysHand(role)];
        const bool wanted = (which == 2 || which == role) && st.is_active;
        const XrVector3f& p = st.controller_pose.position;
        const float dx = p.x, dy = p.y + 0.10f, dz = p.z + 0.07f;
        const float d = sqrtf(dx * dx + dy * dy + dz * dz);
        const bool in = wanted && d < (on[role] ? 0.13f : 0.10f);
        if (in && !inside[role]) since[role] = now;
        inside[role] = in;
        const bool was = on[role];
        on[role] = in && (was || now - since[role] >= std::chrono::milliseconds(150));
        if (on[role] != was) vr_log("[VR_TALK] %s hand %s the mouth (%.2f m)", role ? "gun" : "off", on[role] ? "at" : "away from", d);
        if (on[role]) talking = 1;
    }
    return talking;
}

extern "C" int gevrVrWatchGesture(void)
{
    const ControllerInputState& st = gControllerStates[gevrPhysHand(0)];
    if (!st.is_active) {
        return 0;
    }

    const XrPosef& pose = st.controller_pose;
    const float px = pose.position.x, py = pose.position.y, pz = pose.position.z;
    const float dist = sqrtf(px * px + py * py + pz * pz);
    if (dist < 0.08f || dist > 0.50f) {
        return 0;
    }

    // Head pitch and the controller's height relative to the eyes, play space.
    const XrQuaternionf& h = gRawHeadQ;
    const float lookY = -(2.0f * (h.y * h.z - h.w * h.x));            // view -Z, y component
    const float relY = 2.0f * (h.x * h.y + h.w * h.z) * px
                     + (1.0f - 2.0f * (h.x * h.x + h.z * h.z)) * py
                     + 2.0f * (h.y * h.z - h.w * h.x) * pz;          // (R p).y

    const float ahead = -pz / dist;          // cos of the angle from the view direction

    // The grip's -X axis in view space: q * (-1,0,0) * q^-1. The back of a
    // right hand (left-handed mode: the watch on the right wrist) is +X.
    const float qx = pose.orientation.x, qy = pose.orientation.y, qz = pose.orientation.z, qw = pose.orientation.w;
    // With GE-X's off hand drawn, out of its watch face instead, wherever that is
    // (user: the remote mine's detonator in the palm), in the grip's own axes.
    const float side = VrLeftHandedMode ? 1.0f : -1.0f;
    float local[3] = { side, 0.0f, 0.0f };
    gevrWatchFaceGripNormal(local);
    // q * v * q^-1: v + 2w (q x v) + 2 q x (q x v)
    const float cx = qy * local[2] - qz * local[1];
    const float cy = qz * local[0] - qx * local[2];
    const float cz = qx * local[1] - qy * local[0];
    const float ax = local[0] + 2.0f * (qw * cx + qy * cz - qz * cy);
    const float ay = local[1] + 2.0f * (qw * cy + qz * cx - qx * cz);
    const float az = local[2] + 2.0f * (qw * cz + qx * cy - qy * cx);
    const float facing = (ax * -px + ay * -py + az * -pz) / dist;

    const bool lookingDown = lookY < -0.34f;
    const bool raised = relY > -0.45f;
    const bool inView = ahead > 0.85f;
    const bool wristToEyes = facing > 0.70f;

    static int logTick;
    if (inView && (logTick++ % 36) == 0) {
        vr_log("[VR_WATCH] dist %.2f ahead %.2f facing %.2f lookY %.2f relY %.2f", dist, ahead, facing, lookY, relY);
    }

    return (lookingDown && raised && inView && wristToEyes) ? 1 : 0;
}


// ============================================================================
// GoldenEye stereo aim: the grip pose of one controller in view (head) space,
// raw OpenXR axes (+X right, +Y up, -Z forward; metres), orientation {x,y,z,w}.
// update_vr_controllers keeps the last tracked pose through tracking loss, so a
// pose is available once one has ever been seen. bondview2.c turns it into the
// first-person gun matrix and the aim ray.
// ============================================================================
// The same controller in play space (the virtual screen's space): the screen
// grab and the laser pointer (vr_openxr.cpp). 0 until it has been tracked.
extern "C" int gevrVrGripPosePlay(int hand, float pos[3], float quat[4])
{
    if (hand < 0 || hand > 1) {
        return 0;
    }
    const XrPosef& pose = gCtrlPosePlay[gevrPhysHand(hand)];
    const XrQuaternionf& q = pose.orientation;
    if (q.x == 0.0f && q.y == 0.0f && q.z == 0.0f && q.w == 0.0f) {
        return 0;
    }
    pos[0] = pose.position.x;
    pos[1] = pose.position.y;
    pos[2] = pose.position.z;
    quat[0] = q.x;
    quat[1] = q.y;
    quat[2] = q.z;
    quat[3] = q.w;
    return 1;
}

/*
 * The controllers as they were when the game took its camera pose
 * (vr_openxr.cpp gevrVrSnapshotCameraPose). controller_pose is relative to
 * the head at the newest XR frame; the camera is the head at the snapshot.
 * With a 60 Hz game over a 72 Hz display a new XR frame often lands between
 * the two, and a hand placed from the newer pose on the older camera jumped
 * by however far the head had moved - seen as the hands flickering in
 * motion. The game places hands and guns from this copy instead.
 */
static XrPosef gCamCtrlPose[2];
static bool gCamCtrlValid[2];
static bool gCamCtrlTracked[2];
static bool gCamCtrlUsable[2];
static unsigned gCamCtrlSnapshotId;

/*
 * While the session is not focused (the Quest menu is up) the runtime stops
 * updating the controllers, and their last pose relative to the head made
 * the hands follow the head around. Then the hands are put back from their
 * last tracked pose in play space, relative to the current head, so they
 * stay where they were in the room.
 */
/*
 * Aim steadying (issue #7, goldeneye-vr.ini AimSteadying 0/1/2): the raw
 * controller orientation carries hand tremor, which the crosshair - at the
 * aim ray's hit point, metres away - magnifies (1 degree is ~35 cm at 20 m).
 * The menu pointer was already smoothed; aiming was not. Perfect Dark VR
 * filters its controller rotation too (CTRL_SMOOTH_ALPHA_ROT_*). Advance
 * once per XR frame, including retained-geometry redraws, in play space
 * (so a head turn never drags the gun), with
 * the pointer's speed-dependent weight: heavy for tremor-sized changes, none
 * once the hand really moves. Position is left raw.
 */
static XrQuaternionf gSteadyQ[2];
static bool gSteadyInit[2];
static bool gSteadyUsed[2];   // the current XR pose uses the steadied turn

/*
 * Aiming a gun with a scope (bondview2.c gevrGripSteadyOn), Perfect Dark VR's
 * grip steadying: while gripping a zoom weapon its controller turn is slerped
 * CTRL_SMOOTH_ALPHA_ROT_GRIP (0.10) of the way each XR frame, whatever the
 * hand's speed (vr_input.cpp WepCanZoom). Here 0.15 at
 * 60 Hz is its 0.10 at 90 Hz (1 - 0.9^1.5), time-scaled below.
 * Issue #58: the scope magnifies the hand's tremor.
 */
#define GEVR_GRIP_STEADY_ALPHA 0.15f
extern "C" int gevrGripSteadyOnCtrl(int ctrl);   // bondview2.c: 1 the gun hand, 0 the off hand
extern "C" int gevrStereoTwoHandGrip(void); // bondview2.c
extern "C" float gevrScopeMagnificationCtrl(int ctrl); // bondview2.c

static XrQuaternionf gevr_steady(int h, const XrQuaternionf& raw, bool grip, float ticks)
{
    // weight a: aMin below d0 degrees of change per frame, 1 above d1
    static const float aMin[3] = { 1.0f, 0.30f, 0.12f };
    static const float d0[3]   = { 0.0f, 0.3f,  0.5f };
    static const float d1[3]   = { 1.0f, 3.0f,  5.0f };
    const int lvl = VrAimSteady < 0 ? 0 : VrAimSteady > 2 ? 2 : VrAimSteady;
    XrQuaternionf s = gSteadyQ[h];
    if (!gSteadyInit[h] || (lvl == 0 && !grip)) {
        gSteadyQ[h] = raw;
        gSteadyInit[h] = true;
        return raw;
    }
    float dot = s.x * raw.x + s.y * raw.y + s.z * raw.z + s.w * raw.w;
    if (dot < 0.0f) {
        s.x = -s.x; s.y = -s.y; s.z = -s.z; s.w = -s.w;
        dot = -dot;
    }
    if (dot > 1.0f) dot = 1.0f;
    // The thresholds are degrees per 60 Hz game frame: measure this XR
    // frame's change at that rate, or a fast hand at 90/120 Hz reads slow.
    const float deg = 2.0f * (float)acos((double)dot) * (180.0f / 3.14159265f)
        / (ticks > 0.0f ? ticks : 1.0f);

    float eff_d0 = d0[lvl];
    float eff_d1 = d1[lvl];
    float targetA = aMin[lvl];
    float maxA = 1.0f;

    // Both hands supporting a gun use that gun's magnification.
    const float mag = gevrStereoTwoHandGrip() ? gevrScopeMagnificationCtrl(1 - gevrStereoTwoHandGun()) : gevrScopeMagnificationCtrl(gevrPhysHand(h));
    if (grip) {
        // Base alpha respects launcher setting: Low = 0.15f, High = 0.08f, Off = 0.25f
        float baseA = (lvl == 2) ? 0.08f : (lvl == 0 ? 0.25f : 0.15f);
        if (gevrStereoTwoHandGrip()) {
            baseA *= 0.65f; // two-handed hold steadies the grip
        }
        targetA = baseA;
    }
    if (mag > 1.05f) {
        // The scope is zoomed even before the eye-near/aim flag turns on.
        // Limit the raw-speed branch for every scoped frame, including that transition.
        targetA /= 1.0f + 0.12f * (mag - 1.0f);
        if (targetA < 0.015f) targetA = 0.015f;
        maxA = 0.08f + 0.50f / mag;
        if (maxA > 0.5f) maxA = 0.5f;
        eff_d0 = 0.2f;
        eff_d1 = 3.0f;
    }

    float t = (deg - eff_d0) / (eff_d1 - eff_d0);
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    const float frameA = targetA + (maxA - targetA) * t;
    // Preserve the 60 Hz response at any headset refresh rate.
    const float a = 1.0f - powf(1.0f - frameA, ticks);

    XrQuaternionf q = { s.x + (raw.x - s.x) * a, s.y + (raw.y - s.y) * a,
                        s.z + (raw.z - s.z) * a, s.w + (raw.w - s.w) * a };
    const float len = sqrtf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (len > 1e-6f) { q.x /= len; q.y /= len; q.z /= len; q.w /= len; }
    gSteadyQ[h] = q;
    return q;
}

/* Called after OpenXR samples both controllers, before either a fresh draw
 * or a redraw. Getters and game snapshots only read this filtered pose. */
extern "C" void gevrVrSteadyControllers(XrTime time, int focused)
{
    static XrTime previous;
    if (time == previous) return;
    /* The early tick locates the controllers for its frame's predicted display
     * time, and the frame's begin locates them again for the time xrWaitFrame
     * returned, which can be a little earlier. Taken as a clock fault that
     * restarted the steadying on the raw turn some 15 times a second, and the
     * filter dragged the hand back each time (user, 2026-10-14: the controllers
     * stuttery, as if the position were fighting). A sample less than 50 ms
     * back is skipped; only a larger regression restarts. */
    if (previous && time < previous && previous - time < 50000000) return;
    const float dt = previous && time > previous ? (float)((time - previous) * 1e-9) : 1.0f / 60.0f;
    const bool restart = !previous || time < previous || dt > 0.1f;
    previous = time;
    const float ticks = restart ? 1.0f : dt * 60.0f;
    for (int h = 0; h < 2; h++) {
        if (!focused || !gControllerStates[h].is_active) continue;
        const XrQuaternionf& raw = gCtrlPosePlay[h].orientation;
        if (raw.x == 0.0f && raw.y == 0.0f && raw.z == 0.0f && raw.w == 0.0f) continue;
        const bool twoHand = gevrStereoTwoHandGrip() != 0;
        const bool grip = gevrGripSteadyOnCtrl(gevrPhysHand(h)) ||
            (h == gevrPhysHand(0) && twoHand && gevrGripSteadyOnCtrl(1));
        if (restart) gSteadyInit[h] = false;
        gSteadyUsed[h] = VrAimSteady > 0 || grip;
        if (gSteadyUsed[h]) gevr_steady(h, raw, grip, ticks);
        else gSteadyInit[h] = false;
    }
}

static XrPosef gevrPlayPoseToView(const XrPosef& play, const XrPosef& head)
{
    const XrQuaternionf hc = { -head.orientation.x, -head.orientation.y, -head.orientation.z, head.orientation.w };
    const float d[3] = { play.position.x - head.position.x, play.position.y - head.position.y, play.position.z - head.position.z };
    const float qx = hc.x, qy = hc.y, qz = hc.z, qw = hc.w;
    const float tx = 2.0f * (qy * d[2] - qz * d[1]);
    const float ty = 2.0f * (qz * d[0] - qx * d[2]);
    const float tz = 2.0f * (qx * d[1] - qy * d[0]);
    const XrQuaternionf& pq = play.orientation;
    XrPosef v;
    v.position = { d[0] + qw * tx + (qy * tz - qz * ty),
                   d[1] + qw * ty + (qz * tx - qx * tz),
                   d[2] + qw * tz + (qx * ty - qy * tx) };
    v.orientation = { qw * pq.x + qx * pq.w + qy * pq.z - qz * pq.y,
                      qw * pq.y - qx * pq.z + qy * pq.w + qz * pq.x,
                      qw * pq.z + qx * pq.y - qy * pq.x + qz * pq.w,
                      qw * pq.w - qx * pq.x - qy * pq.y - qz * pq.z };
    return v;
}

extern "C" void gevrVrSnapshotControllers(const XrPosef *head, int focused)
{
    ++gCamCtrlSnapshotId;
    for (int h = 0; h < 2; h++) {
        const bool usable = focused && gControllerStates[h].is_active;
        gCamCtrlUsable[h] = usable;
        gCamCtrlTracked[h] = usable && gControllerStates[h].is_tracked;
        if (usable) {
            const XrQuaternionf& q = gControllerStates[h].controller_pose.orientation;
            gCamCtrlValid[h] = !(q.x == 0.0f && q.y == 0.0f && q.z == 0.0f && q.w == 0.0f);
            gCamCtrlPose[h] = gControllerStates[h].controller_pose;
            if (gSteadyUsed[h] && gSteadyInit[h]) {
                const XrQuaternionf s = gSteadyQ[h];
                const XrQuaternionf hq = head->orientation;
                const float cx = -hq.x, cy = -hq.y, cz = -hq.z, cw = hq.w;
                gCamCtrlPose[h].orientation = { cw * s.x + cx * s.w + cy * s.z - cz * s.y,
                                                cw * s.y - cx * s.z + cy * s.w + cz * s.x,
                                                cw * s.z + cx * s.y - cy * s.x + cz * s.w,
                                                cw * s.w - cx * s.x - cy * s.y - cz * s.z };
            }
            continue;
        }
        XrPosef play = gCtrlPosePlay[h];
        const XrQuaternionf& pq = play.orientation;
        if (pq.x == 0.0f && pq.y == 0.0f && pq.z == 0.0f && pq.w == 0.0f) {
            continue;   // never tracked: keep what we had
        }
        // Keep the same room-fixed, steadied pose on fresh frames and redraws.
        if (gSteadyUsed[h] && gSteadyInit[h]) play.orientation = gSteadyQ[h];
        gCamCtrlPose[h] = gevrPlayPoseToView(play, *head);
        gCamCtrlValid[h] = true;
    }
}

extern "C" unsigned gevrVrGripSnapshotId(void) { return gCamCtrlSnapshotId; }
extern "C" int gevrVrGripUsable(int hand)
{
    return hand >= 0 && hand < 2 && gCamCtrlUsable[gevrPhysHand(hand)];
}
extern "C" int gevrVrGripTracked(int hand)
{
    if (hand < 0 || hand > 1) return 0;
#ifdef __ANDROID__
    // a hand pinned by the gevr_fakegrip.txt probe counts as tracked, so a pinned
    // two-handed hold can be taken with the controllers asleep (the tests splice this)
    if (s_fakeGripHave[hand]) return 1;
#endif
    return gCamCtrlTracked[gevrPhysHand(hand)];
}

extern "C" int gevrVrGripPose(int hand, float pos[3], float quat[4]);

// PORT probe: files/gevr_fakegrip.txt holds "hand x y z qx qy qz qw [grip]" lines
// (view space, metres): that controller is placed there, so a model on it can
// be looked at in a headset capture without holding anything. A ninth field of
// 1 holds that hand's grip (get_button_state), e.g. to take a two-handed hold.
static bool vr_fake_grip(int hand, float pos[3], float quat[4])
{
    // once a second by the clock: the poses ask for it many times a frame, and
    // counting calls opened the file 15-50 times a second
    static std::chrono::steady_clock::time_point next;
    static float fp[2][7];
    const auto now = std::chrono::steady_clock::now();
    if (now >= next) {
        next = now + std::chrono::seconds(1);
        s_fakeGripHave[0] = s_fakeGripHave[1] = s_fakeGripPress[0] = s_fakeGripPress[1] = false;
        FILE *f = gevrControlOpen("/sdcard/Android/data/com.gevr.port/files/gevr_fakegrip.txt", "r");
        if (f) {
            char line[256];
            while (fgets(line, sizeof(line), f)) {
                int h, press = 0;
                float v[7];
                if (sscanf(line, "%d %f %f %f %f %f %f %f %d", &h, &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6],
                           &press) >= 8 && (h == 0 || h == 1)) {
                    memcpy(fp[h], v, sizeof(v));
                    s_fakeGripHave[h] = true;
                    s_fakeGripPress[h] = press == 1;
                }
            }
            fclose(f);
        }
    }
    if (!s_fakeGripHave[hand]) return false;
    memcpy(pos, fp[hand], 3 * sizeof(float));
    memcpy(quat, fp[hand] + 3, 4 * sizeof(float));
    return true;
}

extern "C" int gevrVrGripPoseCamera(int hand, float pos[3], float quat[4])
{
    if (hand < 0 || hand > 1) {
        return 0;
    }
    if (vr_fake_grip(hand, pos, quat)) {
        return 1;
    }
    if (!gCamCtrlValid[gevrPhysHand(hand)]) {
        if (!gevrVrGripPose(hand, pos, quat)) return 0;
        gevrRecoilGripPose(hand, pos, quat);
        return 1;
    }
    const XrPosef& pose = gCamCtrlPose[gevrPhysHand(hand)];
    pos[0] = pose.position.x;
    pos[1] = pose.position.y;
    pos[2] = pose.position.z;
    quat[0] = pose.orientation.x;
    quat[1] = pose.orientation.y;
    quat[2] = pose.orientation.z;
    quat[3] = pose.orientation.w;
    gevrRecoilGripPose(hand, pos, quat);
    return 1;
}

/*
 * The newest pose, with this XR frame's steadied turn (gevr_steady):
 * the play-space steadying carried onto the newest view-space pose,
 * view = raw_view * raw_play^-1 * steady_play. The redrawn gun and the scope's
 * lens take it, so steadying is not undone between game frames (a raw newest
 * turn put the tremor back on every redrawn frame, and the lens slid off a
 * steadied gun).
 */
extern "C" int gevrVrGripPoseSteady(int hand, float pos[3], float quat[4])
{
    if (hand < 0 || hand > 1 || !gevrVrGripPose(hand, pos, quat)) {
        return 0;
    }
    const int h = gevrPhysHand(hand);
    const XrQuaternionf& rp = gCtrlPosePlay[h].orientation;
    if (!gSteadyUsed[h] || !gSteadyInit[h] || (rp.x == 0.0f && rp.y == 0.0f && rp.z == 0.0f && rp.w == 0.0f)) {
        gevrRecoilGripPose(hand, pos, quat);
        return 1;
    }
    // a = raw_view * conj(raw_play), then a * steady_play (Hamilton products)
    const XrQuaternionf v = { quat[0], quat[1], quat[2], quat[3] };
    const XrQuaternionf c = { -rp.x, -rp.y, -rp.z, rp.w };
    const XrQuaternionf& s = gSteadyQ[h];
    const XrQuaternionf a = { v.w * c.x + v.x * c.w + v.y * c.z - v.z * c.y,
                              v.w * c.y - v.x * c.z + v.y * c.w + v.z * c.x,
                              v.w * c.z + v.x * c.y - v.y * c.x + v.z * c.w,
                              v.w * c.w - v.x * c.x - v.y * c.y - v.z * c.z };
    XrQuaternionf r = { a.w * s.x + a.x * s.w + a.y * s.z - a.z * s.y,
                        a.w * s.y - a.x * s.z + a.y * s.w + a.z * s.x,
                        a.w * s.z + a.x * s.y - a.y * s.x + a.z * s.w,
                        a.w * s.w - a.x * s.x - a.y * s.y - a.z * s.z };
    const float len = sqrtf(r.x * r.x + r.y * r.y + r.z * r.z + r.w * r.w);
    if (len > 1e-6f) {
        quat[0] = r.x / len;
        quat[1] = r.y / len;
        quat[2] = r.z / len;
        quat[3] = r.w / len;
    }
    gevrRecoilGripPose(hand, pos, quat);
    return 1;
}

extern "C" int gevrVrGripPose(int hand, float pos[3], float quat[4])
{
    if (hand < 0 || hand > 1) {
        return 0;
    }
    // the probe places the layers held on a controller too (the scope's lens)
    if (vr_fake_grip(hand, pos, quat)) {
        return 1;
    }
    const int h = gevrPhysHand(hand);
    XrPosef pose = gControllerStates[h].controller_pose;
    if (!gControllerStates[h].is_active) {
        const XrPosef& play = gCtrlPosePlay[h];
        const XrQuaternionf& pq = play.orientation;
        XrPosef head;
        if ((pq.x == 0.0f && pq.y == 0.0f && pq.z == 0.0f && pq.w == 0.0f) || !gevrVrFrameHeadPose(&head)) return 0;
        // A retained VIEW pose belongs to the old head. Rebase the last PLAY
        // pose to this XR head instead, just as the game-frame snapshot does.
        pose = gevrPlayPoseToView(play, head);
    }
    const XrQuaternionf& q = pose.orientation;
    if (q.x == 0.0f && q.y == 0.0f && q.z == 0.0f && q.w == 0.0f) {
        return 0;
    }
    pos[0] = pose.position.x;
    pos[1] = pose.position.y;
    pos[2] = pose.position.z;
    quat[0] = q.x;
    quat[1] = q.y;
    quat[2] = q.z;
    quat[3] = q.w;
    return 1;
}
