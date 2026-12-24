package com.gevr.port;

import android.app.ActivityManager;
import android.app.ApplicationExitInfo;
import android.content.ContentValues;
import android.content.Context;
import android.content.SharedPreferences;
import android.net.Uri;
import android.os.Build;
import android.os.Environment;
import android.provider.MediaStore;
import android.provider.Settings;
import android.util.Base64;
import android.util.Log;

import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.List;
import java.util.Locale;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.regex.Pattern;
import java.util.zip.GZIPOutputStream;

/**
 * Collects one explicitly approved report off the VR render thread.
 *
 * Community ROM hacks (port/include/gevr_modpack.h; owner, 2026-12-18: "we
 * support the hacks we support"): a dead run whose own record
 * (gevr_run_hack.txt) says it played an imported hack is never offered or sent.
 * It is marked offered at once, and gevr_hack_stopped.txt (reason=crash) has
 * the next boot put the campaign back to GoldenEye and say why (vr_menus.cpp).
 * Nor is a debug log sent while this run plays one. "save|note64|player64|build"
 * writes what a send would have sent to Download/GoldenEye VR instead, for the
 * player's own GitHub issue (status "saved:<path>"). As port/pc/pc_reports.cpp.
 */
final class LogReporter {
    private static final String TAG = "GEVR-Report";
    private static final String ENDPOINT = "https://lobbies.goldeneyevr.com/v1/reports";
    private static final String HACK_RUN_FILE = "gevr_run_hack.txt";          // gevr_modpack.h GEVR_HACK_RUN_FILE
    private static final String HACK_STOPPED_FILE = "gevr_hack_stopped.txt";  // GEVR_HACK_STOPPED_FILE
    /** A hack run's record is written at its boot, after the foreground marker: no later than this after the end. */
    private static final long HACK_RECORD_SLACK_MS = 60_000;
    private static final int MAX_LOG = 2_500_000;
    private static final int MAX_TRACE = 1_000_000;
    private static final Pattern ADDRESS = Pattern.compile("(?<![0-9.])(?!(?:127)\\.)\\d{1,3}(?:\\.\\d{1,3}){3}(?![0-9.])");
    private static final Pattern SIGNAL = Pattern.compile("(?im)^(.*(?:lobbyCommand|launcher: lobbyCommand).*(?:offer|answer)\\|).*$");
    private final Context context;
    private final ExecutorService worker = Executors.newSingleThreadExecutor(r -> {
        Thread thread = new Thread(r, "log-reporter");
        thread.setDaemon(true);
        return thread;
    });
    private final SharedPreferences prefs;
    private volatile String state = "idle";
    private long crashTimestamp;
    private ApplicationExitInfo crash;
    private boolean unexpectedExit;
    /** When this APK was installed or updated; exits before it belong to another build. */
    private long installTime;
    private long versionCode;
    /** The exit records as logged at startup, for the report's exit history section. */
    private final StringBuilder exitHistory = new StringBuilder();
    /** The dead run's record when it played an imported community ROM hack: not offered or sent. */
    private HackRecord deadHack;

    /** gevr_run_hack.txt (gevr_modpack.c hackRunRecord): "<pid> <ms>", then name=, id=, hash=, source=. */
    static final class HackRecord {
        int pid;
        long at;
        String name = "", id = "", hash = "", source = "";

        static HackRecord read(File file) {
            if (file == null || !file.isFile()) return null;
            try {
                String[] lines;
                try (FileInputStream in = new FileInputStream(file)) {
                    lines = new String(readBounded(in, 8192), StandardCharsets.UTF_8).split("\\r?\\n");
                }
                HackRecord h = new HackRecord();
                String[] first = lines[0].trim().split(" ");
                h.pid = Integer.parseInt(first[0]);
                h.at = first.length > 1 ? Long.parseLong(first[1]) : 0;
                for (int i = 1; i < lines.length; i++) {
                    int eq = lines[i].indexOf('=');
                    if (eq < 0) continue;
                    String key = lines[i].substring(0, eq), value = lines[i].substring(eq + 1);
                    if ("name".equals(key)) h.name = value;
                    else if ("id".equals(key)) h.id = value;
                    else if ("hash".equals(key)) h.hash = value;
                    else if ("source".equals(key)) h.source = value;
                }
                if (h.name.isEmpty()) h.name = h.id.isEmpty() ? "a community ROM hack" : h.id;
                return h.at > 0 ? h : null;
            } catch (Exception e) {
                return null;
            }
        }

        String describe() {
            return name + " (" + (source.isEmpty() ? "unknown source" : source) + ", cartridge "
                    + (hash.isEmpty() ? "unknown" : hash) + ")";
        }
    }

    private File filesDir() { return context.getExternalFilesDir(null); }

    /** This run's own record: it plays an imported community ROM hack. */
    private HackRecord currentHack() {
        File files = filesDir();
        HackRecord h = files == null ? null : HackRecord.read(new File(files, HACK_RUN_FILE));
        return h != null && h.pid == android.os.Process.myPid() ? h : null;
    }

    LogReporter(Context context) {
        this.context = context.getApplicationContext();
        prefs = this.context.getSharedPreferences("debug_reports", Context.MODE_PRIVATE);
        try {
            android.content.pm.PackageInfo info = this.context.getPackageManager()
                    .getPackageInfo(this.context.getPackageName(), 0);
            installTime = info.lastUpdateTime;
            versionCode = Build.VERSION.SDK_INT >= 28 ? info.getLongVersionCode() : info.versionCode;
        } catch (Exception e) { Log.w(TAG, "Could not read install time", e); }
        long offered = prefs.getLong("offered_crash", 0);
        long lastExit = 0;
        Log.i(TAG, "Install " + CrashExitPolicy.isoUtc(installTime) + " versionCode " + versionCode
                + (offered != 0 ? ", last offered crash " + CrashExitPolicy.isoUtc(offered) : ""));
        if (Build.VERSION.SDK_INT >= 30) {
            try {
                ActivityManager manager = (ActivityManager) context.getSystemService(Context.ACTIVITY_SERVICE);
                List<ApplicationExitInfo> exits = manager.getHistoricalProcessExitReasons(null, 0, 32);
                for (ApplicationExitInfo exit : exits) {
                    String line = CrashExitPolicy.describe(exit.getTimestamp(), exit.getReason(),
                            exit.getStatus(), exit.getDescription(), installTime);
                    if (!this.context.getPackageName().equals(exit.getProcessName())) line += " process " + exit.getProcessName();
                    Log.i(TAG, "Previous exit: " + line);
                    exitHistory.append(line).append('\n');
                    if (this.context.getPackageName().equals(exit.getProcessName()))
                        lastExit = Math.max(lastExit, exit.getTimestamp());
                    if (this.context.getPackageName().equals(exit.getProcessName())
                            && CrashExitPolicy.qualifies(exit.getReason(), exit.getStatus(),
                                    exit.getTimestamp(), installTime, offered)) {
                        if (crash == null || CrashExitPolicy.isBetterCrash(exit.getReason(), exit.getTimestamp(),
                                crash.getReason(), crash.getTimestamp())) {
                            crash = exit;
                            crashTimestamp = exit.getTimestamp();
                        }
                    }
                }
                if (crash != null) state = "offer";
            } catch (Exception e) { Log.w(TAG, "Could not inspect previous exits", e); }
        }
        // Quest exit records can be missing. Persist only foreground runs and
        // ignore activity recreation within this same process. A marker older
        // than the install is the install itself killing the running app, and
        // one followed by an exit record already has its non-crash reason.
        // A marker from before the current boot belongs to a previous boot that
        // was terminated by shutdown/reboot (report 73a899cd), not a game crash.
        // A Lepton container restart keeps the host's clocks, so only the boot
        // count shows it (report 79a638bb).
        long previousRun = prefs.getLong("foreground_run", 0);
        long currentElapsed = android.os.SystemClock.elapsedRealtime();
        long bootAt = System.currentTimeMillis() - currentElapsed;
        long previousBoot = prefs.getLong("foreground_boot", 0);
        long previousElapsed = prefs.getLong("foreground_elapsed", 0);
        boolean rebooted = previousRun < bootAt
                || (previousBoot != 0 && Math.abs(bootAt - previousBoot) > 5000)
                || (previousElapsed != 0 && currentElapsed < previousElapsed)
                || CrashExitPolicy.bootCountChanged(prefs.getInt("foreground_boot_count", -1), bootCount());
        if (crash == null && !rebooted
                && CrashExitPolicy.unexpectedExit(previousRun, installTime, offered, lastExit, bootAt)
                && prefs.getInt("run_pid", 0) != android.os.Process.myPid()) {
            crashTimestamp = previousRun;
            unexpectedExit = true;
            state = "offer";
        }
        // The dead run's own record: an imported community ROM hack is never
        // offered or sent. Another pid's record is the run before this one; this
        // run's boot writes its own (gevr_modpack.c).
        File files = filesDir();
        HackRecord hack = files == null ? null : HackRecord.read(new File(files, HACK_RUN_FILE));
        if (hack != null && hack.pid != android.os.Process.myPid()) {
            new File(files, HACK_RUN_FILE).delete();
            if (deadRunPlayed(hack, crash != null || unexpectedExit, crashTimestamp)) {
                deadHack = hack;
                prefs.edit().putLong("offered_crash", crashTimestamp).apply();   // not offered now, nor later
                state = "idle";
                writeHackStopped(files, hack);
                Log.i(TAG, "The run from " + CrashExitPolicy.isoUtc(crashTimestamp) + " played the community ROM hack "
                        + hack.describe() + ": not sent (the next boot plays GoldenEye and says so)");
            }
        }
        foreground(true);
    }

    /**
     * Whether the run that ended (crashTimestamp: its crash or its marker) played the hack of
     * another run's record: only a record from before that end is that run's (a later record is
     * a run after it, which exited cleanly).
     */
    static boolean deadRunPlayed(HackRecord hack, boolean crashed, long crashTimestamp) {
        return hack != null && crashed && hack.at <= crashTimestamp + HACK_RECORD_SLACK_MS;
    }

    /** gevr_hack_stopped.txt for a crash: the next boot plays GoldenEye and says why (vr_menus.cpp). */
    private static void writeHackStopped(File files, HackRecord h) {
        File out = new File(files, HACK_STOPPED_FILE);
        try (OutputStream o = new java.io.FileOutputStream(out)) {
            o.write(("reason=crash\nname=" + h.name + "\nid=" + h.id + "\nhash=" + h.hash + "\nsource=" + h.source
                    + "\nline=\n").getBytes(StandardCharsets.UTF_8));
        } catch (Exception e) { Log.w(TAG, "Could not write " + out, e); }
    }

    void foreground(boolean active) {
        long now = System.currentTimeMillis();
        long elapsed = android.os.SystemClock.elapsedRealtime();
        prefs.edit().putLong("foreground_run", active ? now : 0)
                .putLong("foreground_boot", active ? (now - elapsed) : 0)
                .putLong("foreground_elapsed", active ? elapsed : 0)
                .putInt("foreground_boot_count", active ? bootCount() : -1)
                .putInt("run_pid", android.os.Process.myPid()).commit();
    }

    /** Android's boot count, or -1 when the system does not keep one. */
    private int bootCount() {
        try {
            return Settings.Global.getInt(context.getContentResolver(), Settings.Global.BOOT_COUNT, -1);
        } catch (Exception e) { return -1; }
    }

    String status() { return state; }

    void command(String command) {
        if ("offered".equals(command)) {
            if (crashTimestamp != 0) prefs.edit().putLong("offered_crash", crashTimestamp).apply();
            if ("offer".equals(state)) state = "idle";
            return;
        }
        final boolean save = command.startsWith("save|");
        if (!save && !command.startsWith("send|")) return;
        if ("sending".equals(state) || "saving".equals(state)) return;
        String[] parts = command.split("\\|", 4);
        if (parts.length != 4) { state = "error:Invalid report"; return; }
        final String note, player, build;
        try {
            note = redact(new String(Base64.decode(parts[1], Base64.URL_SAFE | Base64.NO_WRAP), StandardCharsets.UTF_8));
            player = redact(new String(Base64.decode(parts[2], Base64.URL_SAFE | Base64.NO_WRAP), StandardCharsets.UTF_8));
            build = parts[3];
        } catch (IllegalArgumentException e) { state = "error:Invalid report"; return; }
        if (note.length() > 500 || player.length() > 64 || build.length() > 64) {
            state = "error:Report details too long";
            return;
        }
        if (save) {
            // all of it, the hack's crash too: the player attaches it to their own issue
            final boolean withCrash = crash != null || unexpectedExit;
            state = "saving";
            worker.execute(() -> saveReport(withCrash, note, player, build));
            return;
        }
        HackRecord now = currentHack();
        if (now != null) {
            Log.i(TAG, "Not sent: this run plays the community ROM hack " + now.describe());
            state = "error:Reports from community ROM hacks aren't sent. Save the debug report for a GitHub issue instead.";
            return;
        }
        // a community hack's crash is never sent: a debug log sent after it is this run's alone
        final boolean withCrash = (crash != null || unexpectedExit) && deadHack == null;
        state = "sending";
        worker.execute(() -> send(withCrash, note, player, build));
    }

    private static byte[] readBounded(InputStream input, int max) throws Exception {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        byte[] chunk = new byte[8192];
        int n;
        while ((n = input.read(chunk)) != -1) {
            if (out.size() + n > max) throw new Exception("Report data exceeds limit");
            out.write(chunk, 0, n);
        }
        return out.toByteArray();
    }

    private static String tail(File file, int max) throws Exception {
        if (!file.isFile()) return "";
        long skip = Math.max(0, file.length() - max);
        try (FileInputStream in = new FileInputStream(file)) {
            while (skip > 0) skip -= in.skip(skip);
            return new String(readBounded(in, max), StandardCharsets.UTF_8);
        }
    }

    private String logcat() {
        Process process = null;
        try {
            process = new ProcessBuilder("logcat", "-d", "-v", "threadtime", "-t", "1500").start();
            byte[] data = readBounded(process.getInputStream(), 600_000);
            return new String(data, StandardCharsets.UTF_8);
        } catch (Exception e) {
            Log.w(TAG, "Logcat unavailable", e);
            return "";
        } finally {
            if (process != null) process.destroy();
        }
    }

    private static String redact(String value) {
        return ADDRESS.matcher(SIGNAL.matcher(value).replaceAll("$1[redacted signaling]"))
                .replaceAll("[redacted address]");
    }

    private static String b64(byte[] value) { return Base64.encodeToString(value, Base64.NO_WRAP); }

    /** What a report holds: the log text (redacted, clipped), the crash's trace and its summary line. */
    private static final class Bundle {
        byte[] plain;
        byte[] trace = new byte[0];
        String crashSummary;
    }

    private Bundle bundle(boolean withCrash) throws Exception {
        File files = context.getExternalFilesDir(null);
        if (files == null) throw new Exception("Game files unavailable");
        StringBuilder text = new StringBuilder();
        File ini = new File(files, "data/goldeneye-vr.ini");
        if (!ini.isFile()) ini = new File(files, "goldeneye-vr.ini");
        if (ini.isFile()) {
            text.append("=== goldeneye-vr.ini ===\n").append(tail(ini, 50_000)).append("\n");
        }
        /* Gun fit's gadget poses (bondview2.c gevrGadgetFitEnd): "item left up fwd rx ry rz scale fist" */
        File poses = new File(files, "gevr_itempose.txt");
        if (poses.isFile()) {
            text.append("=== gevr_itempose.txt ===\n").append(tail(poses, 20_000)).append("\n");
        }
        text.append("=== exit history ===\n")
                .append("install ").append(CrashExitPolicy.isoUtc(installTime))
                .append(" versionCode ").append(versionCode).append('\n')
                .append(exitHistory.length() > 0 ? exitHistory : "(no records)\n").append('\n');
        text.append("=== previous game run ===\n").append(tail(new File(files, "gevr.prev.log"), 1_200_000));
        text.append("\n=== current game run ===\n").append(tail(new File(files, "gevr.log"), 800_000));
        text.append("\n=== app logcat ===\n").append(logcat());
        byte[] plain = redact(text.toString()).getBytes(StandardCharsets.UTF_8);
        if (plain.length > MAX_LOG) {
            byte[] clipped = new byte[MAX_LOG];
            System.arraycopy(plain, plain.length - MAX_LOG, clipped, 0, MAX_LOG);
            plain = clipped;
        }
        Bundle out = new Bundle();
        out.plain = plain;
        if (withCrash && crash != null) {
            try (InputStream input = crash.getTraceInputStream()) {
                if (input != null) out.trace = readBounded(input, MAX_TRACE);
            }
        }
        String crashSummary = withCrash && crash != null
                ? redact(CrashExitPolicy.describe(crash.getTimestamp(), crash.getReason(),
                        crash.getStatus(), crash.getDescription(), installTime))
                : withCrash && unexpectedExit ? "Previous foreground run from "
                        + CrashExitPolicy.isoUtc(crashTimestamp) + " ended unexpectedly" : "";
        if (crashSummary.length() > 500) crashSummary = crashSummary.substring(0, 500);
        out.crashSummary = crashSummary;
        return out;
    }

    /** Download/GoldenEye VR, where the headset's Files app and a USB cable find it; the files folder before Android 10. */
    private String saveFile(String name, String mime, byte[] data) throws Exception {
        if (Build.VERSION.SDK_INT >= 29) {
            ContentValues values = new ContentValues();
            values.put(MediaStore.MediaColumns.DISPLAY_NAME, name);
            values.put(MediaStore.MediaColumns.MIME_TYPE, mime);
            values.put(MediaStore.MediaColumns.RELATIVE_PATH, Environment.DIRECTORY_DOWNLOADS + "/GoldenEye VR");
            Uri uri = context.getContentResolver().insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI, values);
            if (uri == null) throw new Exception("Could not save to Download/GoldenEye VR");
            try (OutputStream out = context.getContentResolver().openOutputStream(uri)) {
                if (out == null) throw new Exception("Could not save to Download/GoldenEye VR");
                out.write(data);
            }
            return Environment.DIRECTORY_DOWNLOADS + "/GoldenEye VR/" + name;
        }
        File files = filesDir();
        if (files == null) throw new Exception("Game files unavailable");
        File dir = new File(files, "debug-reports");
        if (!dir.isDirectory() && !dir.mkdirs()) throw new Exception("Could not make " + dir);
        File file = new File(dir, name);
        try (OutputStream out = new java.io.FileOutputStream(file)) { out.write(data); }
        return file.getPath();
    }

    /** "save|": the report as a file the player can attach to a GitHub issue, nothing sent. */
    private void saveReport(boolean withCrash, String note, String player, String build) {
        try {
            Bundle b = bundle(withCrash);
            String version = context.getPackageManager().getPackageInfo(context.getPackageName(), 0).versionName;
            String stamp = new SimpleDateFormat("yyyyMMdd-HHmmss", Locale.US).format(new Date());
            String name = "gevr-report-" + stamp + ".txt";
            String tombstone = "";
            if (b.trace.length > 0) tombstone = saveFile("gevr-report-" + stamp + "-tombstone.pb", "application/octet-stream", b.trace);
            HackRecord now = currentHack();
            String hack = deadHack != null ? "the run that stopped: " + deadHack.describe()
                    : now != null ? "this run: " + now.describe() : "none";
            String header = "GoldenEye VR debug report (saved on this device, not sent)\n"
                    + "Version: " + version + "\nBuild: " + build + "\nDevice: " + Build.MANUFACTURER + " " + Build.MODEL
                    + "\nPlayer: " + player + "\nNote: " + note
                    + "\nCrash: " + (b.crashSummary.isEmpty() ? "none" : b.crashSummary)
                    + "\nTombstone: " + (tombstone.isEmpty() ? "none" : tombstone + " (attach it too)")
                    + "\nCommunity ROM hack: " + redact(hack)
                    + "\nSaved: " + CrashExitPolicy.isoUtc(System.currentTimeMillis()) + "\n\n";
            byte[] head = header.getBytes(StandardCharsets.UTF_8);
            byte[] all = new byte[head.length + b.plain.length];
            System.arraycopy(head, 0, all, 0, head.length);
            System.arraycopy(b.plain, 0, all, head.length, b.plain.length);
            String where = saveFile(name, "text/plain", all);
            Log.i(TAG, "Saved a debug report to " + where + " (" + all.length + " bytes)");
            state = "saved:" + where;
        } catch (Exception e) {
            Log.w(TAG, "Save failed", e);
            state = "error:" + e.getMessage();
        }
    }

    private void send(boolean withCrash, String note, String player, String build) {
        try {
            Bundle b = bundle(withCrash);
            ByteArrayOutputStream compressed = new ByteArrayOutputStream();
            try (GZIPOutputStream gzip = new GZIPOutputStream(compressed)) { gzip.write(b.plain); }
            String version = context.getPackageManager().getPackageInfo(context.getPackageName(), 0).versionName;
            // community_hack: the run this report is about played an imported community ROM hack
            // (its name). Never sent so: "" tells the lobby Worker this build checked, where 0.6.4's
            // sent no field and the Worker reads its log instead.
            JSONObject body = new JSONObject()
                    .put("kind", withCrash ? "crash" : "manual")
                    .put("version", version).put("build", build)
                    .put("device", Build.MANUFACTURER + " " + Build.MODEL)
                    .put("player", player).put("note", note)
                    .put("crash_summary", b.crashSummary)
                    .put("community_hack", "")
                    .put("log_gz_b64", b64(compressed.toByteArray()))
                    .put("tombstone_b64", b64(b.trace));
            HttpURLConnection connection = (HttpURLConnection) new URL(ENDPOINT).openConnection();
            try {
                connection.setRequestMethod("POST");
                connection.setConnectTimeout(10000);
                connection.setReadTimeout(20000);
                connection.setDoOutput(true);
                connection.setRequestProperty("Content-Type", "application/json");
                try (OutputStream output = connection.getOutputStream()) {
                    output.write(body.toString().getBytes(StandardCharsets.UTF_8));
                }
                int code = connection.getResponseCode();
                if (code < 200 || code >= 300) throw new Exception("Server returned HTTP " + code);
                state = "sent";
                crash = null;
                unexpectedExit = false;   // reported: a later debug log is not that crash again
            } finally { connection.disconnect(); }
        } catch (Exception e) {
            Log.w(TAG, "Report failed", e);
            state = "error:" + e.getMessage();
        }
    }
}
