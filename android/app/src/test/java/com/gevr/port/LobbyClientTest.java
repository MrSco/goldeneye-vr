package com.gevr.port;

import org.json.JSONArray;
import org.json.JSONObject;
import org.junit.After;
import org.junit.Before;
import org.junit.BeforeClass;
import org.junit.Test;

import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.net.HttpURLConnection;
import java.net.URL;
import java.net.URLStreamHandler;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.Executors;
import java.util.concurrent.ScheduledExecutorService;
import java.util.concurrent.TimeUnit;

import static org.junit.Assert.*;

/** Exercises the real client with fake HTTP; no requests can reach production. */
public class LobbyClientTest {
    private static final List<FakeConnection> requests = new ArrayList<>();
    private static int putStatus, getStatus, deleteStatus, postStatus, turnStatus;
    private static String failureBody, hostRequests, listedLobbies, lookedUpLobby, quickPlayReply;
    private static CountDownLatch removalGate;
    private LobbyClient client;
    private ScheduledExecutorService executor;

    @BeforeClass public static void interceptHttp() {
        URL.setURLStreamHandlerFactory(protocol -> "https".equals(protocol) ? new URLStreamHandler() {
            @Override protected java.net.URLConnection openConnection(URL url) {
                FakeConnection connection = new FakeConnection(url);
                requests.add(connection);
                return connection;
            }
        } : null);
    }

    @Before public void setup() throws Exception {
        requests.clear();
        putStatus = getStatus = deleteStatus = postStatus = turnStatus = 200;
        failureBody = "{\"error\":\"Lobby idle timeout\"}";
        hostRequests = "[]";
        listedLobbies = "[]";
        lookedUpLobby = "{\"code\":\"ABCDEFGH\",\"name\":\"A\"}";   // an older service: no transport
        quickPlayReply = null;
        removalGate = null;
        client = new LobbyClient();
        ((ScheduledExecutorService) get("worker")).shutdownNow();
        // Drive polling explicitly rather than waiting for the two-second timer.
        executor = Executors.newSingleThreadScheduledExecutor();
        set("worker", executor);
    }

    @After public void teardown() throws Exception {
        if (removalGate != null) removalGate.countDown();
        client.shutdown();
        assertTrue(executor.awaitTermination(2, TimeUnit.SECONDS));
    }

    private Object get(String name) throws Exception {
        Field field = LobbyClient.class.getDeclaredField(name);
        field.setAccessible(true);
        return field.get(client);
    }
    private void set(String name, Object value) throws Exception {
        Field field = LobbyClient.class.getDeclaredField(name);
        field.setAccessible(true);
        field.set(client, value);
    }
    private void command(String command) throws Exception {
        client.command(command);
        executor.submit(() -> {}).get(2, TimeUnit.SECONDS);
    }
    private void poll() throws Exception {
        Method method = LobbyClient.class.getDeclaredMethod("poll");
        method.setAccessible(true);
        executor.submit(() -> {
            try { method.invoke(client); }
            catch (Exception e) { throw new RuntimeException(e); }
        }).get(2, TimeUnit.SECONDS);
    }
    private void resume() throws Exception {
        command("resume|ABCDEFGH|owner-token|4|warmup|1|B's game");
        assertEquals("CREATED|ABCDEFGH|owner-token", client.event());
    }

    @Test public void migrationSendsNameAndSupportsOldResume() throws Exception {
        resume();
        poll();
        assertEquals("B's game", new JSONObject(requests.get(0).body.toString("UTF-8")).getString("name"));
        command("resume|ABCDEFGH|owner-token|4|warmup|1");
        poll();
        assertFalse(new JSONObject(requests.get(2).body.toString("UTF-8")).has("name"));
    }

    @Test public void resumeInProgressAloneHeartbeatsAsWarmup() throws Exception {
        command("resume|ABCDEFGH|owner-token|4|in_progress|1|B's game");
        assertEquals("CREATED|ABCDEFGH|owner-token", client.event());
        poll();
        JSONObject first = new JSONObject(requests.get(0).body.toString("UTF-8"));
        assertEquals("warmup", first.getString("phase"));
        assertEquals(1, first.getInt("players"));
        requests.clear();
        command("refresh|2|1|4");
        poll();
        JSONObject two = new JSONObject(requests.get(0).body.toString("UTF-8"));
        assertEquals("in_progress", two.getString("phase"));
        assertEquals(2, two.getInt("players"));
        requests.clear();
        command("refresh|1|1|4");
        poll();
        JSONObject alone = new JSONObject(requests.get(0).body.toString("UTF-8"));
        assertEquals("warmup", alone.getString("phase"));
        assertEquals(1, alone.getInt("players"));
        requests.clear();
        command("phase|in_progress|1");
        poll();
        assertEquals("warmup", new JSONObject(requests.get(0).body.toString("UTF-8")).getString("phase"));
    }

    @Test public void heartbeatCarriesTransportFromCreateAndResume() throws Exception {
        command("resume|ABCDEFGH|owner-token|4|warmup|1|B's game|both");
        assertEquals("CREATED|ABCDEFGH|owner-token", client.event());
        poll();
        JSONObject both = new JSONObject(requests.get(0).body.toString("UTF-8"));
        assertEquals("B's game", both.getString("name"));
        assertEquals("both", both.getString("transport"));
        requests.clear();
        command("resume|ABCDEFGH|owner-token|4|warmup|1|B's game|juice");
        client.event();
        poll();
        assertEquals("juice", new JSONObject(requests.get(0).body.toString("UTF-8")).getString("transport"));
        requests.clear();
        command("resume|ABCDEFGH|owner-token|4|warmup|1|B's game|bogus");
        client.event();
        poll();
        JSONObject bogus = new JSONObject(requests.get(0).body.toString("UTF-8"));
        assertEquals("B's game", bogus.getString("name"));
        assertFalse(bogus.has("transport"));
        requests.clear();
        command("resume|ABCDEFGH|owner-token|4|warmup|1");   // old 6-field resume
        client.event();
        poll();
        JSONObject old6 = new JSONObject(requests.get(0).body.toString("UTF-8"));
        assertFalse(old6.has("name"));
        assertFalse(old6.has("transport"));
        requests.clear();
        command("create|public|A's game|31|1|2|4|0|0|both");
        client.event();
        requests.clear();
        poll();
        assertEquals("both", new JSONObject(requests.get(0).body.toString("UTF-8")).getString("transport"));
    }

    @Test public void staleKeepalivePausesAllHostRequestsAndUnchangedRefreshResumes() throws Exception {
        resume();
        set("lastKeepalive", -60_001L);  // mocked Android elapsedRealtime is zero
        poll();
        poll();
        assertTrue(requests.isEmpty());
        assertEquals(true, get("heartbeatPaused"));
        command("refresh|1|1");
        poll();
        assertEquals(false, get("heartbeatPaused"));
        assertEquals(2, requests.size());
        assertEquals("PUT", requests.get(0).getRequestMethod());
        assertEquals("GET", requests.get(1).getRequestMethod());
    }

    @Test public void refreshCarriesTheHostsPlayerCountToTheHeartbeat() throws Exception {
        resume();   // registered for four
        poll();
        assertEquals(4, new JSONObject(requests.get(0).body.toString("UTF-8")).getInt("maxPlayers"));
        requests.clear();
        command("refresh|3|1|8");   // the host picked eight after registering
        poll();
        assertEquals("PUT", requests.get(0).getRequestMethod());
        JSONObject state = new JSONObject(requests.get(0).body.toString("UTF-8"));
        assertEquals(8, state.getInt("maxPlayers"));
        assertEquals(3, state.getInt("players"));
        requests.clear();
        command("refresh|3|1");   // without a count the last one stays
        assertEquals(8, get("maxPlayers"));
    }

    @Test public void aHackCampaignGoesWithCreate() throws Exception {
        command("create|public|A's game|6|218|0|4|0|2");   // Tomorrow Never Dies co-op
        assertEquals(2, new JSONObject(requests.get(0).body.toString("UTF-8")).getInt("campaign"));
        requests.clear();
        command("create|public|A's game|6|1|2|4|0");   // without it: GoldenEye's, as the Worker takes a missing field
        assertFalse(new JSONObject(requests.get(requests.size() - 1).body.toString("UTF-8")).has("campaign"));
    }

    @Test public void vrPlayersOnlyGoesWithCreateAndHeartbeatAndInputClassWithListAndJoin() throws Exception {
        command("create|public|A's game|6|1|2|4|1");
        assertTrue(new JSONObject(requests.get(0).body.toString("UTF-8")).getBoolean("vrOnly"));
        requests.clear();
        command("refresh|1|1|4|0");   // the host switched it off in the lobby
        poll();
        assertEquals("PUT", requests.get(0).getRequestMethod());
        assertFalse(new JSONObject(requests.get(0).body.toString("UTF-8")).getBoolean("vrOnly"));
        requests.clear();
        command("refresh|1|1|4");   // without it the last setting stays
        assertEquals(0, get("vrOnly"));
        resume();                     // a new host: the Worker keeps it until a refresh says it
        poll();
        assertFalse(new JSONObject(requests.get(0).body.toString("UTF-8")).has("vrOnly"));
        requests.clear();
        command("create|public|A's game|6|1|2|4");   // the old command: no field (after the DELETE of the last lobby)
        assertEquals("POST", requests.get(requests.size() - 1).getRequestMethod());
        assertFalse(new JSONObject(requests.get(requests.size() - 1).body.toString("UTF-8")).has("vrOnly"));
        requests.clear();
        command("list|26|3");
        assertEquals("version=26&inputClass=3", requests.get(0).getURL().getQuery());
        requests.clear();
        command("list|26");
        assertEquals("version=26", requests.get(0).getURL().getQuery());
        requests.clear();
        command("join|abcdefgh|26|1");
        assertEquals("/v1/lobbies/ABCDEFGH", requests.get(0).getURL().getPath());   // the host's transport first
        assertEquals(1, new JSONObject(requests.get(1).body.toString("UTF-8")).getInt("inputClass"));
        requests.clear();
        command("join|abcdefgh|26");
        assertFalse(new JSONObject(requests.get(1).body.toString("UTF-8")).has("inputClass"));
    }

    @Test public void devicesGoWithTheHeartbeat() throws Exception {
        resume();
        command("devices|quest@0.5.21,pcvr@0.5.21,ios@,BAD@1,tvos@0.5 rc");
        command("refresh|4|1|4|0|1");
        poll();
        JSONArray devices = new JSONObject(requests.get(0).body.toString("UTF-8")).getJSONArray("devices");
        assertEquals(3, devices.length());   // the odd entries are left out
        assertEquals("quest", devices.getJSONObject(0).getString("device"));
        assertEquals("0.5.21", devices.getJSONObject(1).getString("build"));
        assertEquals("", devices.getJSONObject(2).getString("build"));
        requests.clear();
        resume();                           // a new host: not sent until it says them
        poll();
        assertFalse(new JSONObject(requests.get(0).body.toString("UTF-8")).has("devices"));
    }

    @Test public void flatPlayersGoWithTheHeartbeatAndHideFlatWithTheList() throws Exception {
        resume();
        command("refresh|3|1|4|0|2");   // two of the three play flat
        poll();
        JSONObject state = new JSONObject(requests.get(0).body.toString("UTF-8"));
        assertEquals(2, state.getInt("flatPlayers"));
        assertFalse(state.getBoolean("vrOnly"));
        requests.clear();
        command("refresh|3|1|4|0");   // without a count the last one stays
        assertEquals(2, get("flatPlayers"));
        command("phase|warmup|1");      // fewer players than the count: never sent above them
        poll();
        assertEquals(1, new JSONObject(requests.get(0).body.toString("UTF-8")).getInt("flatPlayers"));
        requests.clear();
        resume();                       // a new host: not sent until its refresh counts them
        poll();
        assertFalse(new JSONObject(requests.get(0).body.toString("UTF-8")).has("flatPlayers"));
        requests.clear();
        listedLobbies = "[{\"code\":\"ABCDEFGH\",\"name\":\"A\",\"stage\":1,\"weapons\":2,\"players\":2,"
                + "\"maxPlayers\":4,\"phase\":\"warmup\",\"flatPlayers\":1,\"vrOnly\":false,\"campaign\":1,\"dedicated\":true},"
                + "{\"code\":\"BCDEFGHJ\",\"name\":\"B\",\"stage\":1,\"weapons\":2,\"players\":1,"
                + "\"maxPlayers\":4,\"vrOnly\":true}]";
        command("list|26|0|1");
        assertEquals("version=26&inputClass=0&hideFlat=1", requests.get(0).getURL().getQuery());
        assertEquals("LIST_BEGIN", client.event());
        assertEquals("LOBBY|ABCDEFGH|A|1|2|2|4|warmup|1|0|1|1|0|-1|-1|-1|-2", client.event());   // Goldfinger 64's co-op on a dedicated server
        assertEquals("LOBBY|BCDEFGHJ|B|1|2|1|4|waiting|-1|1|0|0|0|-1|-1|-1|-2", client.event());   // an older Worker's row: GoldenEye, player-hosted
        assertEquals("LIST_END", client.event());
        requests.clear();
        command("list|26|0|0");
        assertEquals("version=26&inputClass=0", requests.get(0).getURL().getQuery());
    }

    @Test public void reloadGoesWithTheHeartbeatAndTheList() throws Exception {
        resume();
        command("reload|1|2");   // "Hand reload only", two reload with the button
        command("refresh|3|1|4|0|0");
        poll();
        JSONObject state = new JSONObject(requests.get(0).body.toString("UTF-8"));
        assertTrue(state.getBoolean("handReloadOnly"));
        assertEquals(2, state.getInt("buttonPlayers"));
        requests.clear();
        command("phase|warmup|1");   // never sent above the players
        poll();
        assertEquals(1, new JSONObject(requests.get(0).body.toString("UTF-8")).getInt("buttonPlayers"));
        requests.clear();
        resume();                    // a new host: not sent until it says them
        poll();
        JSONObject fresh = new JSONObject(requests.get(0).body.toString("UTF-8"));
        assertFalse(fresh.has("handReloadOnly") || fresh.has("buttonPlayers"));
        requests.clear();
        listedLobbies = "[{\"code\":\"ABCDEFGH\",\"name\":\"A\",\"stage\":1,\"weapons\":2,\"players\":2,"
                + "\"maxPlayers\":4,\"phase\":\"warmup\",\"handReloadOnly\":true,\"buttonPlayers\":0}]";
        command("list|26|0");
        assertEquals("LIST_BEGIN", client.event());
        assertEquals("LOBBY|ABCDEFGH|A|1|2|2|4|warmup|-1|0|0|0|1|0|-1|-1|-2", client.event());
        assertEquals("LIST_END", client.event());
    }

    @Test public void spectatorsGoWithTheHeartbeatAndTheList() throws Exception {
        resume();
        command("refresh|3|1|4|0|0");
        poll();
        assertFalse(new JSONObject(requests.get(0).body.toString("UTF-8")).has("allowSpectators"));   // not said yet
        requests.clear();
        command("spectators|0");   // the host's "Allow spectators" off
        command("refresh|3|1|4|0|0");
        poll();
        assertFalse(new JSONObject(requests.get(0).body.toString("UTF-8")).getBoolean("allowSpectators"));
        requests.clear();
        listedLobbies = "[{\"code\":\"ABCDEFGH\",\"name\":\"A\",\"stage\":1,\"weapons\":2,\"players\":2,"
                + "\"maxPlayers\":4,\"vrOnly\":true,\"allowSpectators\":false},"
                + "{\"code\":\"BCDEFGHJ\",\"name\":\"B\",\"stage\":1,\"weapons\":2,\"players\":1,"
                + "\"maxPlayers\":4,\"allowSpectators\":true}]";
        command("list|26|255");
        assertEquals("LIST_BEGIN", client.event());
        assertEquals("LOBBY|ABCDEFGH|A|1|2|2|4|waiting|-1|1|0|0|0|-1|0|-1|-2", client.event());
        assertEquals("LOBBY|BCDEFGHJ|B|1|2|1|4|waiting|-1|0|0|0|0|-1|1|-1|-2", client.event());
        assertEquals("LIST_END", client.event());
    }

    @Test public void matchGoesWithTheHeartbeatAndTheScenarioWithTheList() throws Exception {
        resume();
        command("refresh|3|1|4|0|0");
        poll();
        assertFalse(new JSONObject(requests.get(0).body.toString("UTF-8")).has("scenario"));   // not said yet
        requests.clear();
        command("match|27|14|13");   // Streets, Custom, Capture the flag
        command("refresh|3|1|4|0|0");
        poll();
        JSONObject beat = new JSONObject(requests.get(0).body.toString("UTF-8"));
        assertEquals(27, beat.getInt("stage"));
        assertEquals(14, beat.getInt("weapons"));
        assertEquals(13, beat.getInt("scenario"));
        requests.clear();
        listedLobbies = "[{\"code\":\"ABCDEFGH\",\"name\":\"A\",\"stage\":27,\"weapons\":14,\"players\":2,"
                + "\"maxPlayers\":4,\"scenario\":13,\"ping\":45},"
                + "{\"code\":\"BCDEFGHJ\",\"name\":\"B\",\"stage\":1,\"weapons\":2,\"players\":1,\"maxPlayers\":4,\"ping\":null}]";
        command("list|26|255");
        assertEquals("LIST_BEGIN", client.event());
        assertEquals("LOBBY|ABCDEFGH|A|27|14|2|4|waiting|-1|0|0|0|0|-1|-1|13|45", client.event());
        assertEquals("LOBBY|BCDEFGHJ|B|1|2|1|4|waiting|-1|0|0|0|0|-1|-1|-1|-1", client.event());   // an older host's row, and its ping not known
        assertEquals("LIST_END", client.event());
    }

    @Test public void unchangedPhaseAlsoRenewsKeepalive() throws Exception {
        resume();
        set("lastKeepalive", -60_001L);
        command("phase|warmup|1");
        poll();
        assertEquals(2, requests.size());
    }

    @Test public void missingAndExpiredHeartbeatForgetLobbyOnce() throws Exception {
        for (int status : new int[] {404, 410}) {
            resume();
            putStatus = status;
            poll();
            assertEquals(false, get("hosting"));
            assertEquals("", get("code"));
            assertEquals("LOBBY_LOST|ABCDEFGH|Lobby idle timeout", client.event());
            int count = requests.size();
            poll();
            assertEquals(count, requests.size());
            assertEquals("", client.event());
        }
    }

    @Test public void missingOfferPollAndNonJsonErrorsRetainHttpStatus() throws Exception {
        resume();
        getStatus = 404;
        failureBody = "not-json";
        poll();
        assertEquals("LOBBY_LOST|ABCDEFGH|HTTP 404", client.event());
        assertEquals(false, get("hosting"));
    }

    @Test public void transientHeartbeatFailureDoesNotForgetLobby() throws Exception {
        resume();
        putStatus = 503;
        poll();
        assertEquals(true, get("hosting"));
        assertTrue(client.event().startsWith("ERROR|"));
    }

    @Test public void pendingRegistrationDoesNotRetryWithoutKeepalive() throws Exception {
        postStatus = 503;
        command("create|public|A's game|6|1|2|4");
        assertNotNull(get("pendingCreate"));
        int count = requests.size();
        set("lastKeepalive", -60_001L);
        poll();
        assertEquals(count, requests.size());
        postStatus = 200;
        command("refresh|1|1");
        poll();
        assertEquals(true, get("hosting"));
        assertNull(get("pendingCreate"));
    }

    @Test public void queuedLeavePreservesHandedOverLobby() throws Exception {
        resume();
        client.command("leave");
        client.stopAndWait(1000);
        assertTrue(requests.isEmpty());
        assertEquals(false, get("hosting"));
    }

    @Test public void queuedStopAndAlreadyGoneDeleteCompleteBeforeReturn() throws Exception {
        for (int status : new int[] {200, 404, 410}) {
            resume();
            deleteStatus = status;
            int count = requests.size();
            client.command("stop");
            client.stopAndWait(1000);
            assertEquals(count + 1, requests.size());
            assertEquals("DELETE", requests.get(count).getRequestMethod());
            assertEquals(false, get("hosting"));
        }
    }

    @Test public void joinProceedsWithoutRelayCredentials() throws Exception {
        turnStatus = 503;
        failureBody = "{\"error\":\"Monthly relay budget used; direct connections only\"}";
        command("join|abcdefgh|10");
        assertEquals("JOINED|join-1|||juice|ABCDEFGH", client.event());
        assertEquals("", client.event());
        assertEquals("/v1/lobbies/ABCDEFGH/turn", requests.get(2).getURL().getPath());
        turnStatus = 200;
        command("join|abcdefgh|10");
        assertEquals("JOINED|join-1|relay-user|relay-pass|juice|ABCDEFGH", client.event());
    }

    @Test public void joinSaysWhatTheHostSpeaks() throws Exception {
        lookedUpLobby = "{\"code\":\"ABCDEFGH\",\"transport\":\"webrtc\"}";   // a browser host
        command("join|abcdefgh|30|0");
        assertEquals("JOINED|join-1|relay-user|relay-pass|webrtc|ABCDEFGH", client.event());
        assertEquals("version=30", requests.get(0).getURL().getQuery());
        lookedUpLobby = "{\"transport\":\"both\"}";
        command("join|abcdefgh|30|0");
        assertEquals("JOINED|join-1|relay-user|relay-pass|both|ABCDEFGH", client.event());
        getStatus = 404;   // the look-up failed: juice, as every host spoke before
        command("join|abcdefgh|30|0");
        assertEquals("JOINED|join-1|relay-user|relay-pass|juice|ABCDEFGH", client.event());
    }

    @Test public void createAndListCarryTheTransport() throws Exception {
        command("create|public|A's game|30|1|2|4|0|0|both");
        assertEquals("both", new JSONObject(requests.get(0).body.toString("UTF-8")).getString("transport"));
        requests.clear();
        command("create|public|A's game|30|1|2|4|0|0|nonsense");
        assertFalse(new JSONObject(requests.get(requests.size() - 1).body.toString("UTF-8")).has("transport"));   // after the old lobby's DELETE
        requests.clear();
        command("create|public|A's game|30|1|2|4|0|0");   // a build without WebRTC: no field
        assertFalse(new JSONObject(requests.get(requests.size() - 1).body.toString("UTF-8")).has("transport"));   // after the old lobby's DELETE
        requests.clear();
        command("list|30|0|0|both");
        assertEquals("version=30&inputClass=0&transport=both", requests.get(0).getURL().getQuery());
        requests.clear();
        command("list|30|0|1|");
        assertEquals("version=30&inputClass=0&hideFlat=1", requests.get(0).getURL().getQuery());
    }

    @Test public void quickPlayJoinsOrHosts() throws Exception {
        quickPlayReply = "{\"action\":\"join\",\"code\":\"WXYZ2345\",\"name\":\"Bond|s game\",\"transport\":\"both\"}";
        command("quickplay|30|1|0|0|both");
        assertEquals("QUICKPLAY_JOIN|WXYZ2345|Bond s game", client.event());
        JSONObject body = new JSONObject(requests.get(0).body.toString("UTF-8"));
        assertEquals("/v1/lobbies/quickplay", requests.get(0).getURL().getPath());
        assertEquals("both", body.getString("transport"));
        assertEquals(1, body.getInt("inputClass"));
        assertEquals(0, body.getInt("campaign"));
        quickPlayReply = "{\"action\":\"host\"}";
        command("quickplay|30|1|0|0|both");
        assertEquals("QUICKPLAY_HOST", client.event());
        // an older service (no /quickplay): the best open game of the list
        requests.clear();
        quickPlayReply = null;
        postStatus = 404;
        listedLobbies = "[{\"code\":\"EMPTY234\",\"name\":\"Empty\",\"players\":1,\"maxPlayers\":4,\"phase\":\"waiting\"},"
                + "{\"code\":\"FULL2345\",\"name\":\"Full\",\"players\":4,\"maxPlayers\":4,\"phase\":\"warmup\"},"
                + "{\"code\":\"BUSY2345\",\"name\":\"Busy\",\"players\":3,\"maxPlayers\":8,\"phase\":\"warmup\"},"
                + "{\"code\":\"HACK2345\",\"name\":\"Hack\",\"players\":5,\"maxPlayers\":8,\"campaign\":2}]";
        command("quickplay|30|1|0|0|both");
        assertEquals("QUICKPLAY_JOIN|BUSY2345|Busy", client.event());
        assertEquals("version=30&inputClass=1&transport=both", requests.get(1).getURL().getQuery());
        listedLobbies = "[]";
        command("quickplay|30|1|0|0|both");
        assertEquals("QUICKPLAY_HOST", client.event());
    }

    @Test public void hostOffersPeersWithoutRelayCredentials() throws Exception {
        resume();
        turnStatus = 503;
        hostRequests = "[{\"id\":\"req-1\",\"offer\":\"a=ice-ufrag:x\"}]";
        poll();
        String event = client.event();
        assertTrue(event, event.startsWith("HOST_PEER|req-1|"));
        assertTrue(event, event.endsWith("||"));
        assertEquals("", client.event());
        assertEquals(true, get("hosting"));
    }

    @Test public void slowRemovalHasBoundedWaitAndCanFinishAfterTimeout() throws Exception {
        resume();
        removalGate = new CountDownLatch(1);
        long started = System.nanoTime();
        client.stopAndWait(50);
        assertTrue(TimeUnit.NANOSECONDS.toMillis(System.nanoTime() - started) < 1000);
        removalGate.countDown();
        executor.submit(() -> {}).get(2, TimeUnit.SECONDS);
        assertEquals(false, get("hosting"));
        assertEquals(1, requests.size());
    }

    private static final class FakeConnection extends HttpURLConnection {
        final ByteArrayOutputStream body = new ByteArrayOutputStream();
        FakeConnection(URL url) { super(url); }
        @Override public void connect() {}
        @Override public void disconnect() {}
        @Override public boolean usingProxy() { return false; }
        @Override public OutputStream getOutputStream() { return body; }
        @Override public int getResponseCode() throws java.io.IOException {
            if ("DELETE".equals(method) && removalGate != null) {
                try { removalGate.await(); }
                catch (InterruptedException e) { throw new java.io.IOException(e); }
            }
            if (url.getPath().endsWith("/turn")) return turnStatus;
            return "PUT".equals(method) ? putStatus : "GET".equals(method) ? getStatus :
                "DELETE".equals(method) ? deleteStatus : postStatus;
        }
        @Override public InputStream getErrorStream() {
            return new ByteArrayInputStream(failureBody.getBytes(StandardCharsets.UTF_8));
        }
        @Override public InputStream getInputStream() {
            String path = url.getPath();
            String json = "GET".equals(method) && path.endsWith("/v1/lobbies") ? "{\"lobbies\":" + listedLobbies + "}" :
                "GET".equals(method) && path.matches("/v1/lobbies/[A-Z0-9]{8}") ? lookedUpLobby :
                "POST".equals(method) && path.endsWith("/quickplay") && quickPlayReply != null ? quickPlayReply :
                "GET".equals(method) ? "{\"requests\":" + hostRequests + "}" :
                path.endsWith("/turn") ? "{\"username\":\"relay-user\",\"credential\":\"relay-pass\"}" :
                path.endsWith("/joins") ? "{\"id\":\"join-1\",\"joinToken\":\"join-token\"}" :
                "POST".equals(method) ? "{\"code\":\"ABCDEFGH\",\"ownerToken\":\"owner-token\"}" : "{}";
            return new ByteArrayInputStream(json.getBytes(StandardCharsets.UTF_8));
        }
    }
}
