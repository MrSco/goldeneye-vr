package com.gevr.port;

import static org.junit.Assert.*;

import java.io.File;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import org.junit.Test;

/** Imported community ROM hacks (gevr_modpack.h): the dead run's own record decides (pc_reports.cpp's twin). */
public class HackRecordTest {
    private static File record(String text) throws Exception {
        File f = File.createTempFile("gevr_run_hack", ".txt");
        f.deleteOnExit();
        Files.write(f.toPath(), text.getBytes(StandardCharsets.UTF_8));
        return f;
    }

    @Test public void readsTheRecordGevrModpackWrites() throws Exception {
        LogReporter.HackRecord h = LogReporter.HackRecord.read(record(
                "4242 1766000000000\nname=GoldenEye Tower\nid=rom-0123456789abcdef0123456789ab\nhash=ab12\n"
                        + "source=local import (a patch or cartridge the player chose)\n"));
        assertNotNull(h);
        assertEquals(4242, h.pid);
        assertEquals(1766000000000L, h.at);
        assertEquals("GoldenEye Tower", h.name);
        assertEquals("rom-0123456789abcdef0123456789ab", h.id);
        assertEquals("GoldenEye Tower (local import (a patch or cartridge the player chose), cartridge ab12)", h.describe());
    }

    @Test public void aBrokenOrMissingRecordIsNone() throws Exception {
        assertNull(LogReporter.HackRecord.read(record("")));
        assertNull(LogReporter.HackRecord.read(record("not a pid\nname=x\n")));
        assertNull(LogReporter.HackRecord.read(new File("no-such-gevr_run_hack.txt")));
    }

    @Test public void aCrashInTheHacksRunIsNotSent() throws Exception {
        LogReporter.HackRecord h = LogReporter.HackRecord.read(record("4242 1766000000000\nid=rom-ab\n"));
        assertTrue(LogReporter.deadRunPlayed(h, true, 1766000005000L));
        assertEquals("rom-ab", h.name);   // no name: the id stands in
    }

    @Test public void aLaterRunsRecordOrNoCrashKeepsTheReport() throws Exception {
        LogReporter.HackRecord h = LogReporter.HackRecord.read(record("4242 1766000200000\nname=Tower\n"));
        assertFalse(LogReporter.deadRunPlayed(h, true, 1766000000000L));   // the hack ran after the crash
        assertFalse(LogReporter.deadRunPlayed(h, false, 1766000300000L));  // nothing ended badly
        assertFalse(LogReporter.deadRunPlayed(null, true, 1766000300000L)); // GoldenEye or a built-in campaign
    }
}
