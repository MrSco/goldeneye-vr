package com.gevr.port;

import java.util.Locale;

/**
 * Which build belongs on this device. The Steam Frame APK (the "frame" flavor)
 * leaves out Meta's device list and features so Valve's Lepton installs it, and
 * so a Quest installs and runs it too, without Meta's passthrough or keyboard
 * and with an updater that only ever fetches the Frame's APK. Report ce009aee
 * (reports #69) was that build on a Quest 3S. On a Meta headset it now says
 * which one to install and does not start (WrongDeviceActivity).
 */
final class WrongDevice {
    /** Where a Quest player finds the Quest's build. */
    static final String QUEST_DOWNLOAD = "https://goldeneyevr.com/#install";

    private WrongDevice() {}

    /** A Meta (Oculus) headset, from android.os.Build's MANUFACTURER, BRAND and MODEL. */
    static boolean isMetaHeadset(String manufacturer, String brand, String model) {
        final String m = lower(manufacturer), b = lower(brand), d = lower(model);
        return m.equals("oculus") || m.equals("meta") || b.equals("oculus") || b.equals("meta")
                || d.startsWith("quest") || d.startsWith("meta quest");
    }

    /** Whether this flavor refuses to run on that device: the Frame's on a Meta headset. */
    static boolean refuses(String flavor, String manufacturer, String brand, String model) {
        return "frame".equals(flavor) && isMetaHeadset(manufacturer, brand, model);
    }

    private static String lower(String s) {
        return s == null ? "" : s.trim().toLowerCase(Locale.ROOT);
    }
}
