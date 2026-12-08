package com.gevr.port;

import org.junit.Test;
import static org.junit.Assert.*;

public class WrongDeviceTest {
    // android.os.Build on the owner's Quest 3 (adb getprop, 2026-12-08), and a Quest 3S's model
    @Test public void questsAreMetaHeadsets() {
        assertTrue(WrongDevice.isMetaHeadset("Oculus", "oculus", "Quest 3"));
        assertTrue(WrongDevice.isMetaHeadset("Oculus", "oculus", "Quest 3S"));
        assertTrue(WrongDevice.isMetaHeadset("Meta", "meta", "Meta Quest 4"));
        assertTrue(WrongDevice.isMetaHeadset(null, null, "Quest Pro"));
    }

    @Test public void othersAreNot() {
        assertFalse(WrongDevice.isMetaHeadset("Valve", "valve", "Steam Frame"));
        assertFalse(WrongDevice.isMetaHeadset("Google", "google", "Pixel 9"));
        assertFalse(WrongDevice.isMetaHeadset("samsung", "samsung", "SM-S928B"));
        assertFalse(WrongDevice.isMetaHeadset(null, null, null));
    }

    // Report ce009aee (reports #69): the Frame's APK on a Quest 3S
    @Test public void onlyTheFrameBuildRefusesAQuest() {
        assertTrue(WrongDevice.refuses("frame", "Oculus", "oculus", "Quest 3S"));
        assertFalse(WrongDevice.refuses("quest", "Oculus", "oculus", "Quest 3S"));
        assertFalse(WrongDevice.refuses("quest1", "Oculus", "oculus", "Quest"));
        assertFalse(WrongDevice.refuses("mobile", "Oculus", "oculus", "Quest 3"));
        assertFalse(WrongDevice.refuses("frame", "Valve", "valve", "Steam Frame"));
    }
}
