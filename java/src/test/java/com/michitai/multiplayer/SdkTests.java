package com.michitai.multiplayer;

import com.fasterxml.jackson.annotation.JsonProperty;
import com.fasterxml.jackson.databind.JsonNode;
import com.sun.net.httpserver.HttpExchange;
import com.sun.net.httpserver.HttpServer;

import com.michitai.multiplayer.errors.ErrorConverter;
import com.michitai.multiplayer.errors.ErrorEnums;
import com.michitai.multiplayer.core.games.GameDataResponse;
import com.michitai.multiplayer.core.games.Games;
import com.michitai.multiplayer.module.moderation.CensorResponse;
import com.michitai.multiplayer.module.moderation.Moderation;
import com.michitai.multiplayer.core.moderation.TextFilter;
import com.michitai.multiplayer.core.players.EBanTime;
import com.michitai.multiplayer.core.players.PlayerBanResponse;
import com.michitai.multiplayer.core.players.PlayerRegisterResponse;
import com.michitai.multiplayer.core.players.Players;
import com.michitai.multiplayer.core.regions.GameNodeResponse;
import com.michitai.multiplayer.core.regions.Regions;
import com.michitai.multiplayer.core.regions.RouteRefreshResponse;
import com.michitai.multiplayer.core.rooms.actions.ActionInfo;
import com.michitai.multiplayer.core.rooms.actions.ActionPendingResponse;
import com.michitai.multiplayer.core.rooms.actions.ActionPollResponse;
import com.michitai.multiplayer.core.rooms.actions.ActionSubmitRequest;
import com.michitai.multiplayer.core.rooms.actions.Actions;
import com.michitai.multiplayer.core.rooms.actions.ERoomActionStatus;
import com.michitai.multiplayer.core.rooms.actions.ERoomTargetPlayers;
import com.michitai.multiplayer.core.rooms.actions.PendingAction;
import com.michitai.multiplayer.core.rooms.actions.SubmitAction;
import com.michitai.multiplayer.core.rooms.updates.PlayerUpdate;
import com.michitai.multiplayer.core.rooms.updates.PollUpdates;
import com.michitai.multiplayer.core.rooms.updates.PollUpdatesRequest;
import com.michitai.multiplayer.core.rooms.updates.PollUpdatesResponse;
import com.michitai.multiplayer.core.rooms.updates.UpdatePlayersRequest;
import com.michitai.multiplayer.core.rooms.updates.Updates;
import com.michitai.multiplayer.core.matchmaking.Matchmaking;
import com.michitai.multiplayer.module.analytics.Analytics;
import com.michitai.multiplayer.module.analytics.AnalyticsFlushResult;
import com.michitai.multiplayer.module.analytics.FlushStatus;
import com.michitai.multiplayer.module.analytics.TrackResult;
import com.michitai.multiplayer.module.dvs.Dvs;
import com.michitai.multiplayer.module.realtime.MreApi;
import com.michitai.multiplayer.core.rooms.Rooms;
import com.michitai.multiplayer.module.realtime.Realtime;
import com.michitai.multiplayer.module.saves.PlayerSaveResponse;
import com.michitai.multiplayer.module.saves.Saves;
import com.michitai.multiplayer.core.time.ServerTimeResponse;

import java.io.IOException;
import java.io.OutputStream;
import java.net.InetSocketAddress;
import java.nio.charset.StandardCharsets;
import java.time.Instant;
import java.time.temporal.ChronoUnit;
import java.math.BigInteger;
import java.util.UUID;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.Future;
import java.util.concurrent.TimeUnit;
import java.util.function.Supplier;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.concurrent.ConcurrentHashMap;
import java.util.concurrent.ConcurrentLinkedDeque;
import java.util.concurrent.CopyOnWriteArrayList;

/**
 * Standalone test harness for the Michitai Multiplayer Java SDK.
 * Uses a local mock HTTP server (com.sun.net.httpserver) so no external
 * test framework or live API credentials are required.
 *
 * Run: java -cp "bin;bin-test;lib/*" com.michitai.multiplayer.SdkTests
 */
public class SdkTests {
    private static int passed = 0;
    private static int failed = 0;

    private static void check(boolean cond, String name) {
        if (cond) {
            passed++;
            System.out.println("  PASS  " + name);
        } else {
            failed++;
            System.out.println("  FAIL  " + name);
        }
    }

    private static void eq(Object expected, Object actual, String name) {
        boolean ok = expected == null ? actual == null : expected.equals(actual);
        if (!ok) {
            System.out.println("        expected=" + expected + " actual=" + actual);
        }
        check(ok, name);
    }

    // ====================== Mock server ======================

    private static class RecordedRequest {
        String method;
        String path;
        String query;
        String body;
        Map<String, String> headers;
    }

    private static class StubResponse {
        final int status;
        final String body;
        final String etag;

        StubResponse(int status, String body) {
            this(status, body, null);
        }

        StubResponse(int status, String body, String etag) {
            this.status = status;
            this.body = body;
            this.etag = etag;
        }
    }

    private static class MockApi {
        final HttpServer server;
        final Map<String, String> responses = new ConcurrentHashMap<>();
        final Map<String, RecordedRequest> requests = new ConcurrentHashMap<>();
        final Map<String, List<RecordedRequest>> history = new ConcurrentHashMap<>();
        final Map<String, ConcurrentLinkedDeque<StubResponse>> queued = new ConcurrentHashMap<>();
        final Map<String, Long> delays = new ConcurrentHashMap<>();

        MockApi() throws IOException {
            server = HttpServer.create(new InetSocketAddress("127.0.0.1", 0), 0);
            server.createContext("/", this::handle);
            server.start();
        }

        void when(String path, String json) {
            responses.put(path, json);
        }

        void queue(String path, int status, String json) {
            queued.computeIfAbsent(path, key -> new ConcurrentLinkedDeque<>()).add(new StubResponse(status, json));
        }

        void queue(String path, int status, String json, String etag) {
            queued.computeIfAbsent(path, key -> new ConcurrentLinkedDeque<>()).add(new StubResponse(status, json, etag));
        }

        void delay(String path, long millis) {
            delays.put(path, millis);
        }

        RecordedRequest lastRequest(String path) {
            return requests.get(path);
        }

        List<RecordedRequest> requests(String path) {
            return history.computeIfAbsent(path, key -> new CopyOnWriteArrayList<>());
        }

        String baseUrl() {
            return "http://127.0.0.1:" + server.getAddress().getPort() + "/api";
        }

        void stop() {
            server.stop(0);
        }

        private void handle(HttpExchange ex) throws IOException {
            String path = ex.getRequestURI().getPath().replaceFirst("^/api/", "");

            RecordedRequest rec = new RecordedRequest();
            rec.method = ex.getRequestMethod();
            rec.path = path;
            rec.query = ex.getRequestURI().getRawQuery();
            rec.body = new String(ex.getRequestBody().readAllBytes(), StandardCharsets.UTF_8);
            rec.headers = new HashMap<>();
            ex.getRequestHeaders().forEach((k, v) ->
                rec.headers.put(k.toLowerCase(), String.join(",", v)));
            requests.put(path, rec);
            history.computeIfAbsent(path, key -> new CopyOnWriteArrayList<>()).add(rec);

            Long delay = delays.get(path);
            if (delay != null && delay > 0) {
                try {
                    Thread.sleep(delay);
                } catch (InterruptedException interrupted) {
                    Thread.currentThread().interrupt();
                }
            }
            ConcurrentLinkedDeque<StubResponse> queue = queued.get(path);
            StubResponse stub = queue == null ? null : queue.poll();
            String json = stub != null ? stub.body
                : responses.getOrDefault(path, "{\"success\":false,\"error\":\"Invalid endpoint\"}");
            int status = stub != null ? stub.status : 200;
            byte[] bytes = json.getBytes(StandardCharsets.UTF_8);
            ex.getResponseHeaders().set("Content-Type", "application/json");
            if (stub != null && stub.etag != null) {
                ex.getResponseHeaders().set("ETag", stub.etag);
            }
            ex.getResponseHeaders().set("X-Token-Remaining", "98");
            ex.getResponseHeaders().set("X-Token-Reset", "1200");
            ex.getResponseHeaders().set("X-Player-Token-Daily-Remaining", "41");
            ex.getResponseHeaders().set("X-Player-Token-Monthly-Remaining", "490");
            ex.getResponseHeaders().set("X-Player-Token-Reset", "600");
            ex.sendResponseHeaders(status, bytes.length);
            try (OutputStream os = ex.getResponseBody()) {
                os.write(bytes);
            }
        }
    }

    private static final String UUID_V4_PATTERN =
        "[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}";

    private static String capabilitiesJson(int maxEvents, int maxBytes, int schema, boolean includeFeature) {
        String feature = includeFeature
            ? ",\"features\":{\"analytics_batch\":{\"schema\":" + schema
              + ",\"limits\":{\"max_events\":" + maxEvents + ",\"max_batch_bytes\":" + maxBytes + "}}}"
            : ",\"features\":{}";
        return "{\"success\":true,\"schema\":1" + feature + "}";
    }

    private static String acceptedJson(int accepted, int duplicates) {
        return "{\"success\":true,\"accepted\":" + accepted + ",\"duplicates\":" + duplicates
            + ",\"request_id\":\"0123456789abcdef0123456789abcdef\"}";
    }

    private static String analyticsErrorJson(String code, int retryAfter) {
        return "{\"success\":false,\"error\":\"" + code + "\",\"code\":\"" + code
            + "\",\"retry_after\":" + retryAfter
            + ",\"request_id\":\"0123456789abcdef0123456789abcdef\"}";
    }

    private static Client analyticsClient(MockApi api) {
        return new Client("PUB", "", api.baseUrl(), null);
    }


    @FunctionalInterface
    private interface ThrowingCall {
        void run() throws Exception;
    }

    private static boolean illegalArgument(ThrowingCall call) {
        try {
            call.run();
            return false;
        } catch (IllegalArgumentException expected) {
            return true;
        } catch (Exception unexpected) {
            return false;
        }
    }

    // ====================== Payload types ======================

    public static class TestGameData {
        @JsonProperty("current_event")
        public String currentEvent;
        @JsonProperty("version")
        public String version;
    }

    public static class TestPlayerData {
        @JsonProperty("level")
        public int level;
        @JsonProperty("wins")
        public int wins;
    }

    // ====================== Tests ======================

    private static void testUrlConstruction() {
        System.out.println("[TEST] URL construction");

        Client client = new Client("PUB", "PRIV", "http://localhost:9999/api", null);
        eq("http://localhost:9999/api/core/game_data.php/game/get",
            client.url("core/game_data.php/game/get"), "url() produces credential-free URL");
        eq("http://localhost:9999/api/x?format=json",
            client.url("x", "&format=json"), "url() normalizes '&' extras to '?'");
        eq("http://localhost:9999/api/x?format=json",
            client.url("x", "?format=json"), "url() keeps '?' extras as-is");

        Client noSlash = new Client("PUB", "PRIV", "http://localhost:9999/api", null);
        eq(noSlash.url("e"), client.url("e"), "missing trailing slash normalized");

        Client withSlash = new Client("PUB", "PRIV", "http://localhost:9999/api/", null);
        eq(withSlash.url("e"), client.url("e"), "existing trailing slash preserved");
    }

    private static void testEnumWireValues() throws IOException {
        System.out.println("[TEST] Enum wire values");

        for (ERoomTargetPlayers target : ERoomTargetPlayers.values()) {
            String expected = target.name().toLowerCase();
            ActionSubmitRequest req = new ActionSubmitRequest(target, "t", "{}", null);
            JsonNode node = Client.JSON_MAPPER.valueToTree(req);
            eq(expected, node.get("target_players").asText(), "action target_players=" + expected);
        }

        UpdatePlayersRequest upd = new UpdatePlayersRequest(ERoomTargetPlayers.OTHERS, "t", "{}", new int[]{1, 2});
        JsonNode node = Client.JSON_MAPPER.valueToTree(upd);
        eq("others", node.get("target_players").asText(), "update target_players=others");
        eq(2, node.get("target_players_ids").size(), "update target_players_ids serialized");

        PollUpdatesRequest poll = new PollUpdatesRequest(ERoomTargetPlayers.SPECIFIC, new int[]{5}, "u1");
        node = Client.JSON_MAPPER.valueToTree(poll);
        eq("specific", node.get("from_players").asText(), "poll from_players=specific");
        eq(5, node.get("from_players_ids").get(0).asInt(), "poll from_players_ids serialized");
        eq("u1", node.get("last_update").asText(), "poll last_update serialized");
    }

    private static void testRegisterPlayer(MockApi api, Client client) throws IOException {
        System.out.println("[TEST] registerPlayer");

        api.when("core/game_players.php/register",
            "{\"success\":true,\"player_id\":42,\"private_key\":\"pk-abc\",\"player_name\":\"Tester\",\"game_id\":7}");

        Map<String, Object> data = new HashMap<>();
        data.put("level", 3);
        PlayerRegisterResponse res = Players.registerPlayer(client, "Tester", data);

        check(res.isSuccess(), "registerPlayer success");
        eq(42, res.getPlayerId(), "registerPlayer player_id");
        eq("pk-abc", res.getPrivateKey(), "registerPlayer private_key");
        eq("Tester", res.getPlayerName(), "registerPlayer player_name");
        eq(7, res.getGameId(), "registerPlayer game_id");

        RecordedRequest rec = api.lastRequest("core/game_players.php/register");
        eq("POST", rec.method, "registerPlayer uses POST");
        eq("PUB", rec.headers.get("x-api-token"), "registerPlayer sends api_token header");
        check(rec.query == null || !rec.query.contains("api_token"),
            "registerPlayer keeps token out of query");
        JsonNode body = parse(rec.body);
        eq("Tester", body.get("player_name").asText(), "register body player_name");
        eq("{\"level\":3}", body.get("player_data").asText(), "register body player_data is JSON string");
    }

    private static void testProviderRestoreFlag(MockApi api, Client client) throws IOException {
        System.out.println("[TEST] provider restore flag");

        api.when("core/game_players.php/register",
            "{\"success\":true,\"player_id\":42,\"private_key\":\"pk-restore\",\"player_name\":\"Tester\",\"game_id\":7}");

        Players.registerPlayerWithSteam(client, "steam-ticket", null, "Tester", null, null, true);
        JsonNode body = parse(api.lastRequest("core/game_players.php/register").body);
        eq("steam-ticket", body.get("steam_ticket").asText(), "steam restore body ticket");
        check(body.get("restore") != null && body.get("restore").asBoolean(), "steam restore flag serialized");

        Players.registerPlayerWithGoogle(client, "google-code", null, "Tester", null, null, true);
        body = parse(api.lastRequest("core/game_players.php/register").body);
        eq("google-code", body.get("google_auth_code").asText(), "google restore body auth code");
        check(body.get("restore") != null && body.get("restore").asBoolean(), "google restore flag serialized");

        Players.registerPlayerWithSteam(client, "steam-ticket", null, "Tester", null);
        body = parse(api.lastRequest("core/game_players.php/register").body);
        check(body.get("restore") != null && !body.get("restore").asBoolean(), "restore defaults to false");
    }

    private static void testGameDataTyped(MockApi api, Client client) throws IOException {
        System.out.println("[TEST] getGameData typed deserialization");

        api.when("core/game_data.php/game/get",
            "{\"success\":true,\"type\":\"game\",\"game_id\":7," +
            "\"data\":{\"current_event\":\"SpringFestival\",\"version\":\"1.2.3\"}}");

        GameDataResponse<TestGameData> res = Games.getGameData(client, TestGameData.class);

        check(res.isSuccess(), "getGameData success");
        eq(7, res.getGameId(), "getGameData game_id");
        check(res.getData() != null, "getGameData data present");
        eq("SpringFestival", res.getData().currentEvent, "getGameData typed data.currentEvent");
        eq("1.2.3", res.getData().version, "getGameData typed data.version");

        RecordedRequest rec = api.lastRequest("core/game_data.php/game/get");
        eq("GET", rec.method, "getGameData uses GET");
        eq("PUB", rec.headers.get("x-api-token"), "getGameData sends api_token header");
        check(rec.query == null || !rec.query.contains("api_token"),
            "getGameData keeps token out of query");
    }

    private static void testPendingActionsTyped(MockApi api, Client client) throws IOException {
        System.out.println("[TEST] getPendingActions typed deserialization");

        api.when("core/game_room.php/actions/pending",
            "{\"success\":true,\"actions\":[{" +
            "\"action_id\":\"a1\",\"player_id\":11,\"target_id\":0,\"player_name\":\"PlayerOne\"," +
            "\"is_host\":false,\"action_type\":\"player_ready\"," +
            "\"request_data\":{\"level\":9},\"created_at\":\"2025-01-01T00:00:00Z\"}]}");

        ActionPendingResponse<TestPlayerData> res =
            Actions.getPendingActions(client, "PT", TestPlayerData.class);

        check(res.isSuccess(), "getPendingActions success");
        eq(1, res.getActions().size(), "getPendingActions count");
        PendingAction<TestPlayerData> a = res.getActions().get(0);
        eq("a1", a.getActionId(), "pending action_id");
        eq(11, a.getPlayerId(), "pending player_id");
        eq("PlayerOne", a.getPlayerName(), "pending player_name");
        eq("player_ready", a.getActionType(), "pending action_type");
        eq(9, a.getRequestData().level, "pending typed request_data.level");

        RecordedRequest rec = api.lastRequest("core/game_room.php/actions/pending");
        eq("PT", rec.headers.get("x-game-player-token"), "getPendingActions sends player_token header");
        check(rec.query == null || !rec.query.contains("player_token"),
            "getPendingActions keeps token out of query");
    }

    private static void testPollActionsTyped(MockApi api, Client client) throws IOException {
        System.out.println("[TEST] pollActions typed deserialization");

        api.when("core/game_room.php/actions/poll",
            "{\"success\":true,\"actions\":[{" +
            "\"action_id\":\"a2\",\"action_type\":\"player_ready\",\"is_host\":true,\"target_id\":22," +
            "\"status\":\"completed\",\"response_data\":{\"wins\":4}," +
            "\"processed_at\":\"2025-01-01T00:00:01Z\"}]}");

        ActionPollResponse<TestPlayerData> res = Actions.pollActions(client, "PT", TestPlayerData.class);

        check(res.isSuccess(), "pollActions success");
        ActionInfo<TestPlayerData> a = res.getActions().get(0);
        eq("a2", a.getActionId(), "poll action_id");
        eq("completed", a.getStatus(), "poll status");
        eq(ERoomActionStatus.COMPLETED, a.getActionStatus(), "poll getActionStatus() parsed");
        check(a.isHost(), "poll is_host");
        eq(22, a.getTargetId(), "poll target_id");
        eq(4, a.getResponseData().wins, "poll typed response_data.wins");
    }

    private static void testPollUpdatesTyped(MockApi api, Client client) throws IOException {
        System.out.println("[TEST] pollUpdates typed deserialization");

        api.when("core/game_room.php/updates/poll",
            "{\"success\":true,\"last_update\":\"u9\",\"updates\":[{" +
            "\"update_id\":\"u9\",\"from_player_id\":33,\"type\":\"game_start\"," +
            "\"data\":{\"level\":2},\"created_at\":\"2025-01-01T00:00:02Z\"}]}");

        PollUpdatesResponse<TestPlayerData> res =
            Updates.pollUpdates(client, "PT", new PollUpdates(ERoomTargetPlayers.HOST), TestPlayerData.class);

        check(res.isSuccess(), "pollUpdates success");
        eq("u9", res.getLastUpdate(), "pollUpdates last_update");
        PlayerUpdate<TestPlayerData> u = res.getUpdates().get(0);
        eq("u9", u.getUpdateId(), "update update_id");
        eq(33, u.getFromPlayerId(), "update from_player_id");
        eq("game_start", u.getType(), "update type");
        eq(2, u.getData().level, "update typed data.level");
        eq("2025-01-01T00:00:02Z", u.getCreatedAt(), "update created_at");

        RecordedRequest rec = api.lastRequest("core/game_room.php/updates/poll");
        eq("POST", rec.method, "pollUpdates uses POST");
        JsonNode body = parse(rec.body);
        eq("host", body.get("from_players").asText(), "pollUpdates body from_players=host");
    }

    private static void testBanPlayerWireValue(MockApi api, Client client) throws IOException {
        System.out.println("[TEST] banPlayer enum + private token");

        api.when("core/game_players.php/ban",
            "{\"success\":true,\"player_id\":11,\"ban_duration\":\"week\"}");

        PlayerBanResponse res = Players.banPlayer(client, 11, EBanTime.WEEK, "cheating");
        check(res.isSuccess(), "banPlayer success");

        RecordedRequest rec = api.lastRequest("core/game_players.php/ban");
        eq("POST", rec.method, "banPlayer uses POST");
        eq("PUB", rec.headers.get("x-api-token"), "banPlayer sends api_token header");
        eq("PRIV", rec.headers.get("x-api-private-token"), "banPlayer sends private_token header");
        check(rec.query == null || !rec.query.contains("token"),
            "banPlayer keeps tokens out of query");
        JsonNode body = parse(rec.body);
        eq("week", body.get("ban_duration").asText(), "ban body ban_duration=week");
        eq(11, body.get("player_id").asInt(), "ban body player_id");
        eq("cheating", body.get("ban_reason").asText(), "ban body ban_reason");
    }

    private static void testErrorResponse(MockApi api, Client client) throws IOException {
        System.out.println("[TEST] Error responses");

        api.when("core/game_data.php/game/get", "{\"success\":false,\"error\":\"Invalid API token\"}");
        GameDataResponse<?> res = Games.getGameData(client);
        check(!res.isSuccess(), "error response success=false");
        eq("Invalid API token", res.getError(), "error message preserved");

        api.when("core/time.php", "this is not json");
        SuccessResponse bad = client.get(client.url("core/time.php"), SuccessResponse.class);
        check(!bad.isSuccess(), "garbage body -> success=false");
        eq("Failed to deserialize response", bad.getError(), "garbage body -> fallback error");
    }

    private static void testErrorConverter() {
        System.out.println("[TEST] ErrorConverter");

        eq(ErrorEnums.ECommonError.InvalidApiToken,
            ErrorConverter.convertToEnum("Invalid API token", ErrorEnums.ECommonError.class),
            "convertToEnum maps message");

        eq(ErrorEnums.ECommonError.Unknown,
            ErrorConverter.convertToEnum("some unmapped error", ErrorEnums.ECommonError.class),
            "convertToEnum falls back to first constant");

        eq(ErrorEnums.ERoomJoinError.RoomIsFull,
            ErrorConverter.convertToEnum("Room is full", ErrorEnums.ERoomJoinError.class),
            "convertToEnum endpoint-specific enum");

        eq("Room is full",
            ErrorConverter.getErrorMessage(ErrorEnums.ERoomJoinError.RoomIsFull),
            "getErrorMessage round-trip");
    }

    private static void testSubmitActionRequest(MockApi api, Client client) throws IOException {
        System.out.println("[TEST] submitAction request shape");

        api.when("core/game_room.php/actions", "{\"success\":true,\"action_id\":\"a9\"}");

        SubmitAction<TestPlayerData> req =
            new SubmitAction<>(ERoomTargetPlayers.SPECIFIC, "trade", new TestPlayerData(), new int[]{7});
        Actions.submitAction(client, "PT", req);

        RecordedRequest rec = api.lastRequest("core/game_room.php/actions");
        eq("POST", rec.method, "submitAction uses POST");
        eq("PT", rec.headers.get("x-game-player-token"), "submitAction sends player_token header");
        check(rec.query == null || !rec.query.contains("player_token"),
            "submitAction keeps token out of query");
        JsonNode body = parse(rec.body);
        eq("specific", body.get("target_players").asText(), "action body target_players=specific");
        eq("trade", body.get("action_type").asText(), "action body action_type");
        eq(7, body.get("target_players_ids").get(0).asInt(), "action body target_players_ids");
        check(body.get("request_data").isTextual(), "action body request_data is JSON string");
    }


    private static void testOperationIds(MockApi api, Client client) throws IOException {
        System.out.println("[TEST] operation ids");

        // generation shape: 48 chars from [A-Za-z0-9_-], unique per call
        String id1 = OperationIds.generate();
        String id2 = OperationIds.generate();
        eq(48, id1.length(), "generated operation id length");
        check(id1.matches("[A-Za-z0-9_-]{48}"), "generated operation id alphabet");
        check(!id1.equals(id2), "generated operation ids are unique");
        eq("explicit-id", OperationIds.resolve("explicit-id"), "resolve keeps explicit id");
        check(OperationIds.resolve(null) != null, "resolve generates when null");

        // registration carries an auto-generated operation_id by default
        api.when("core/game_players.php/register",
            "{\"success\":true,\"player_id\":42,\"private_key\":\"pk\",\"player_name\":\"T\",\"game_id\":7}");
        Players.registerPlayer(client, "T", null);
        JsonNode body = parse(api.lastRequest("core/game_players.php/register").body);
        check(body.get("operation_id") != null && body.get("operation_id").asText().matches("[A-Za-z0-9_-]{48}"),
            "register auto-generates operation_id");

        // explicit operation id passes through unchanged
        Players.registerPlayer(client, "T", null, "reg-op-explicit-00000000000000000000000000");
        body = parse(api.lastRequest("core/game_players.php/register").body);
        eq("reg-op-explicit-00000000000000000000000000", body.get("operation_id").asText(),
            "register passes explicit operation_id");

        // room creation carries one too
        api.when("core/game_room.php/create", "{\"success\":true,\"room_id\":\"r1\"}");
        Rooms.createRoom(client, "PT", "room", 4, null, false, false, false, null, null, "room-op-1");
        body = parse(api.lastRequest("core/game_room.php/create").body);
        eq("room-op-1", body.get("operation_id").asText(), "createRoom passes explicit operation_id");

        // action wrapper objects carry a stable id across the wire
        api.when("core/game_room.php/actions", "{\"success\":true,\"action_id\":\"a9\"}");
        SubmitAction<SdkTests.TestPlayerData> act =
            new SubmitAction<>(ERoomTargetPlayers.ALL, "trade", null, null, "act-op-1");
        eq("act-op-1", act.getOperationId(), "SubmitAction keeps explicit id");
        Actions.submitAction(client, "PT", act);
        body = parse(api.lastRequest("core/game_room.php/actions").body);
        eq("act-op-1", body.get("operation_id").asText(), "submitAction passes wrapper operation_id");

        SubmitAction<SdkTests.TestPlayerData> actAuto = new SubmitAction<>(ERoomTargetPlayers.ALL, "trade", null);
        check(actAuto.getOperationId() != null && actAuto.getOperationId().matches("[A-Za-z0-9_-]{48}"),
            "SubmitAction auto-generates id at construction");

        // bodyless legacy surfaces now carry the operation id body
        api.when("core/matchmaking.php/start", "{\"success\":true,\"room_id\":\"r9\"}");
        Matchmaking.startGameFromMatchmaking(client, "PT", "mm-start-op-1");
        body = parse(api.lastRequest("core/matchmaking.php/start").body);
        eq("mm-start-op-1", body.get("operation_id").asText(), "matchmaking start passes explicit operation_id");

        api.when("module/realtime.php/token", "{\"success\":true,\"realtime_token\":\"rt\"}");
        Realtime.getToken(client, "PT", "rt-op-1");
        body = parse(api.lastRequest("module/realtime.php/token").body);
        eq("rt-op-1", body.get("operation_id").asText(), "realtime token passes explicit operation_id");

        Realtime.getToken(client, "PT");
        body = parse(api.lastRequest("module/realtime.php/token").body);
        check(body.get("operation_id") != null && body.get("operation_id").asText().matches("[A-Za-z0-9_-]{48}"),
            "realtime token auto-generates operation_id");
    }

    // Dirty literals are base64 so no readable banned words sit in the repo.
    private static String W(String b) {
        return new String(java.util.Base64.getDecoder().decode(b), java.nio.charset.StandardCharsets.UTF_8);
    }

    private static void testCensorText(MockApi api, Client client) throws IOException {
        System.out.println("[TEST] censor text");

        api.when("/api/module/moderation",
            "{\"success\":true,\"clean\":false,\"filtered\":\"say **** noob\"}");

        CensorResponse res = Moderation.censor(client, W("c2F5IGZ1Y2sgbm9vYg=="));

        check(res.isSuccess(), "censor success");
        check(!res.isClean(), "censor clean=false on profanity");
        eq("say **** noob", res.getFiltered(), "censor filtered output");

        RecordedRequest rec = api.lastRequest("/api/module/moderation");
        eq("POST", rec.method, "censor uses POST");
        eq("PUB", rec.headers.get("x-api-token"), "censor sends api_token header");
        check(rec.query == null || !rec.query.contains("api_token"),
            "censor keeps token out of query");
        JsonNode body = parse(rec.body);
        eq(W("c2F5IGZ1Y2sgbm9vYg=="), body.get("text").asText(), "censor body text");
    }

    private static void testLocalTextFilter() {
        System.out.println("[TEST] local TextFilter (hashed list)");

        check(TextFilter.isClean("Player1"), "local clean name");
        check(!TextFilter.isClean(W("ZnVjaw==")), "local flags profanity");
        check(!TextFilter.isClean(W("NWgxdA==")), "local flags digit leet");
        check(!TextFilter.isClean(W("M2E3YmE=")), "local flags marker overlap");
        check(!TextFilter.isClean(W("0YHRg9C60LA=")), "local flags cyrillic");
        check(TextFilter.isClean("Knight"), "local keeps Knight");
        check(TextFilter.isClean("Therapist"), "local allowlist");
        eq("say **** ****", TextFilter.filter(W("c2F5IGZ1Y2sgbm9vYg==")),
            "local filter masks");
        check(TextFilter.isNameAllowed("CoolDude"), "local name allowed");
        check(!TextFilter.isNameAllowed(W("c2gxdGxvcmQ=")), "local name rejected");
    }

    private static void testTokenBudget(MockApi api, Client client) throws IOException {
        System.out.println("[TEST] token budget headers");

        api.when("core/time.php", "{\"success\":true,\"utc\":\"2026-12-14 00:00:00\",\"timestamp\":1,\"readable\":\"x\"}");
        ServerTimeResponse response = client.get(client.url("core/time.php"), ServerTimeResponse.class);
        check(response.getTokenBudget() != null, "response token budget is populated");
        eq(98L, response.getTokenBudget().getRemaining(), "response developer remaining parsed");
        eq(41L, response.getTokenBudget().getPlayerDailyRemaining(), "response player daily remaining parsed");
        eq(98L, client.getTokenBudget().getRemaining(), "client token budget mirror updated");
        client.getTokenBudget().record(3);
        eq(95L, client.getTokenBudget().getRemaining(), "local token budget record decrements");
        eq(38L, client.getTokenBudget().getPlayerDailyRemaining(), "local player token budget record decrements");
    }

    private static JsonNode parse(String json) throws IOException {
        return Client.JSON_MAPPER.readTree(json);
    }

    private static void testAnalyticsWireContract() throws Exception {
        System.out.println("[TEST] schema-one analytics wire contract");
        MockApi api = new MockApi();
        try {
            api.queue("core/capabilities.php", 200, capabilitiesJson(25, 65536, 1, true));
            api.queue("/api/module/analytics/batch", 202, acceptedJson(1, 0));
            Client client = analyticsClient(api);
            Analytics analytics = new Analytics(client);
            UUID session = UUID.fromString("11111111-1111-4111-8111-111111111111");
            Instant occurredAt = Instant.now().minusSeconds(3600).truncatedTo(ChronoUnit.SECONDS);
            check(analytics.initialize("PLAYER", true), "analytics initialize");
            check(analytics.isEnabled(), "analytics enabled");
            eq(TrackResult.QUEUED, analytics.trackSessionStarted(session, occurredAt),
                "analytics queue session_started");
            AnalyticsFlushResult result = analytics.flush();
            eq(FlushStatus.ACCEPTED, result.getStatus(), "analytics flush accepted");
            eq(202, result.getHttpStatus(), "analytics accepted HTTP status");
            eq(1, result.getAccepted(), "analytics accepted count");
            eq(0, result.getDuplicates(), "analytics duplicate count");
            eq(0, analytics.getCount(), "analytics accepted batch removed");

            eq(1, api.requests("core/capabilities.php").size(), "one capability probe");
            RecordedRequest caps = api.requests("core/capabilities.php").get(0);
            eq("GET", caps.method, "capability probe uses GET");
            check(!caps.headers.containsKey("x-game-player-token"), "capability probe remains game scoped");
            eq(1, api.requests("/api/module/analytics/batch").size(), "one analytics batch post");
            RecordedRequest batch = api.requests("/api/module/analytics/batch").get(0);
            eq("POST", batch.method, "analytics flush uses POST");
            eq("PLAYER", batch.headers.get("x-game-player-token"), "analytics player token header");
            JsonNode body = parse(batch.body);
            eq(3, body.size(), "analytics batch root exact key count");
            eq(1, body.get("schema").asInt(), "analytics batch schema one");
            check(body.get("batch_id").asText().matches(UUID_V4_PATTERN), "analytics batch lowercase UUIDv4");
            eq(1, body.get("events").size(), "analytics batch one event");
            JsonNode event = body.get("events").get(0);
            eq(5, event.size(), "analytics event exact key count");
            check(event.get("event_id").asText().matches(UUID_V4_PATTERN), "analytics event lowercase UUIDv4");
            eq(session.toString(), event.get("session_id").asText(), "analytics session id stable");
            eq("session_started", event.get("name").asText(), "analytics event name");
            eq(occurredAt.toString(), event.get("occurred_at").asText(), "analytics whole-second UTC");
            eq(1, event.get("properties").size(), "analytics properties exact object");
            eq("desktop", event.get("properties").get("platform").asText(), "analytics fixed desktop platform");
            check(!event.has("timestamp"), "analytics client timestamp not serialized");
            check(batch.body.getBytes(StandardCharsets.UTF_8).length <= 65536, "analytics batch byte ceiling");
        } finally {
            api.stop();
        }
    }

    private static void testAnalyticsInitializationFailClosed() throws Exception {
        System.out.println("[TEST] analytics initialization fail-closed");
        MockApi api = new MockApi();
        try {
            Client client = analyticsClient(api);
            Analytics analytics = new Analytics(client);
            check(!analytics.initialize("PLAYER", false), "analytics no permission");
            check(!analytics.initialize("", true), "analytics no player token");
            eq(0, api.requests("core/capabilities.php").size(), "no unauthorized capability probe");
            api.queue("core/capabilities.php", 200, capabilitiesJson(25, 65536, 1, false));
            api.queue("core/capabilities.php", 200, capabilitiesJson(25, 65536, 2, true));
            api.queue("core/capabilities.php", 404, "{\"success\":false,\"error\":\"not_found\"}");
            api.queue("core/capabilities.php", 500, "{\"success\":false,\"error\":\"unavailable\"}");
            check(!analytics.initialize("PLAYER", true), "analytics absent feature refused");
            check(!analytics.initialize("PLAYER", true), "analytics schema two refused");
            check(!analytics.initialize("PLAYER", true), "analytics 404 older home refused");
            check(!analytics.initialize("PLAYER", true), "analytics unavailable probe refused");
            eq(4, api.requests("core/capabilities.php").size(), "one probe per initialization outcome");
            check(!analytics.isEnabled(), "analytics remains disabled");
        } finally {
            api.stop();
        }
    }

    private static void testAnalyticsValidation() throws Exception {
        System.out.println("[TEST] analytics validation and capacity");
        MockApi api = new MockApi();
        try {
            api.queue("core/capabilities.php", 200, capabilitiesJson(10, 65536, 1, true));
            Client client = analyticsClient(api);
            Analytics analytics = new Analytics(client);
            check(analytics.initialize("PLAYER", true), "analytics validation initialize");
            eq(10, Analytics.CLIENT_EVENTS.size(), "ten frozen event names");
            check(Analytics.CLIENT_EVENTS.contains("match_ended"), "match_ended frozen event present");
            eq(TrackResult.INVALID_EVENT, analytics.track("not_allowlisted"), "invalid event refused");
            eq(TrackResult.INVALID_SESSION,
                analytics.trackSessionStarted(UUID.fromString("00000000-0000-0000-0000-000000000000"), null),
                "non-v4 session refused");
            Supplier<TrackResult>[] methods = new Supplier[] {
                analytics::trackSessionStarted, analytics::trackSessionEnded,
                analytics::trackTutorialStarted, analytics::trackTutorialCompleted,
                analytics::trackLevelStarted, analytics::trackLevelCompleted,
                analytics::trackRoomJoined, analytics::trackRoomLeft,
                analytics::trackMatchStarted, analytics::trackMatchEnded
            };
            for (Supplier<TrackResult> method : methods) {
                eq(TrackResult.QUEUED, method.get(), "convenience event queued");
            }
            eq(10, analytics.getCount(), "ten convenience events queued");
            eq(TrackResult.FULL, analytics.trackSessionStarted(), "advertised capacity enforced");
        } finally {
            api.stop();
        }

        MockApi tiny = new MockApi();
        try {
            tiny.queue("core/capabilities.php", 200, capabilitiesJson(25, 80, 1, true));
            Client tinyClient = analyticsClient(tiny);
            Analytics tinyAnalytics = new Analytics(tinyClient);
            check(tinyAnalytics.initialize("PLAYER", true), "analytics byte fixture initialize");
            eq(TrackResult.TOO_LARGE, tinyAnalytics.trackSessionStarted(), "oversized event refused");
            eq(0, tinyAnalytics.getCount(), "oversized event not retained");
        } finally {
            tiny.stop();
        }
    }

    private static void testAnalyticsPauseAndExpiry() throws Exception {
        System.out.println("[TEST] analytics pause and expiry");
        MockApi api = new MockApi();
        try {
            api.queue("core/capabilities.php", 200, capabilitiesJson(25, 65536, 1, true));
            api.queue("/api/module/analytics/batch", 202, acceptedJson(1, 0));
            Client client = analyticsClient(api);
            Analytics analytics = new Analytics(client);
            check(analytics.initialize("PLAYER", true), "analytics expiry initialize");
            analytics.pause();
            eq(TrackResult.PAUSED, analytics.trackSessionStarted(), "track paused");
            eq(FlushStatus.PAUSED, analytics.flush().getStatus(), "flush paused");
            analytics.resume();
            Instant now = Instant.now();
            eq(TrackResult.QUEUED, analytics.trackSessionStarted(null, now.minusSeconds(86401)), "old event queued");
            eq(FlushStatus.EXPIRED, analytics.flush().getStatus(), "old event expired before transport");
            eq(0, analytics.getCount(), "old event discarded");
            eq(TrackResult.QUEUED, analytics.trackSessionStarted(null, now.plusSeconds(301)), "future event queued");
            eq(FlushStatus.EXPIRED, analytics.flush().getStatus(), "future event expired before transport");
            eq(0, analytics.getCount(), "future event discarded");
            eq(TrackResult.QUEUED, analytics.trackSessionStarted(), "fresh event queued");
            eq(FlushStatus.ACCEPTED, analytics.flush().getStatus(), "fresh event accepted");
            eq(1, api.requests("/api/module/analytics/batch").size(), "expired events never sent");
        } finally {
            api.stop();
        }
    }

    private static void testAnalyticsAmbiguousReplay() throws Exception {
        System.out.println("[TEST] analytics ambiguous failure replay");
        MockApi api = new MockApi();
        try {
            api.queue("core/capabilities.php", 200, capabilitiesJson(25, 65536, 1, true));
            api.queue("/api/module/analytics/batch", 500, "{\"success\":false,\"error\":\"unavailable\"}");
            api.queue("/api/module/analytics/batch", 202, acceptedJson(1, 0));
            Client client = analyticsClient(api);
            Analytics analytics = new Analytics(client);
            check(analytics.initialize("PLAYER", true), "analytics replay initialize");
            eq(TrackResult.QUEUED, analytics.trackLevelStarted(), "analytics replay event queued");
            eq(FlushStatus.UNAVAILABLE, analytics.flush().getStatus(), "ambiguous batch unavailable");
            eq(1, analytics.getCount(), "ambiguous batch retained");
            eq(FlushStatus.ACCEPTED, analytics.flush().getStatus(), "deliberate replay accepted");
            eq(0, analytics.getCount(), "replayed batch removed");
            eq(2, api.requests("/api/module/analytics/batch").size(), "two batch attempts");
            eq(api.requests("/api/module/analytics/batch").get(0).body,
                api.requests("/api/module/analytics/batch").get(1).body,
                "ambiguous replay preserves exact bytes and IDs");
        } finally {
            api.stop();
        }
    }

    private static void testAnalyticsMalformedAndQuota() throws Exception {
        System.out.println("[TEST] analytics malformed receipt and quota replay");
        MockApi malformedApi = new MockApi();
        try {
            malformedApi.queue("core/capabilities.php", 200, capabilitiesJson(25, 65536, 1, true));
            malformedApi.queue("/api/module/analytics/batch", 202, acceptedJson(0, 0));
            malformedApi.queue("/api/module/analytics/batch", 202, acceptedJson(1, 0));
            Client client = analyticsClient(malformedApi);
            Analytics analytics = new Analytics(client);
            check(analytics.initialize("PLAYER", true), "malformed receipt initialize");
            eq(TrackResult.QUEUED, analytics.trackMatchStarted(), "malformed receipt event queued");
            eq(FlushStatus.UNAVAILABLE, analytics.flush().getStatus(), "malformed accepted receipt fail-closed");
            eq(1, analytics.getCount(), "malformed receipt batch retained");
            eq(FlushStatus.ACCEPTED, analytics.flush().getStatus(), "malformed receipt replay accepted");
            eq(malformedApi.requests("/api/module/analytics/batch").get(0).body,
                malformedApi.requests("/api/module/analytics/batch").get(1).body,
                "malformed receipt replay preserves bytes");
        } finally {
            malformedApi.stop();
        }

        MockApi api = new MockApi();
        try {
            api.queue("core/capabilities.php", 200, capabilitiesJson(25, 65536, 1, true));
            api.queue("/api/module/analytics/batch", 429, analyticsErrorJson("token_quota_exceeded", 9));
            api.queue("/api/module/analytics/batch", 429, analyticsErrorJson("player_token_cap", 0));
            api.queue("/api/module/analytics/batch", 429, analyticsErrorJson("rate_limited", 3));
            api.queue("/api/module/analytics/batch", 202, acceptedJson(1, 0));
            Client client = analyticsClient(api);
            Analytics analytics = new Analytics(client);
            check(analytics.initialize("PLAYER", true), "quota initialize");
            eq(TrackResult.QUEUED, analytics.trackRoomJoined(), "quota event queued");
            AnalyticsFlushResult ownerQuota = analytics.flush();
            eq(FlushStatus.OWNER_QUOTA, ownerQuota.getStatus(), "owner quota typed");
            eq(9, ownerQuota.getRetryAfter(), "owner quota retry-after typed");
            eq(1, analytics.getCount(), "owner quota batch retained");
            eq(FlushStatus.PLAYER_CAP, analytics.flush().getStatus(), "player cap typed");
            eq(FlushStatus.THROTTLED, analytics.flush().getStatus(), "unknown 429 conservative throttled");
            eq(FlushStatus.ACCEPTED, analytics.flush().getStatus(), "quota replay accepted");
            eq(4, api.requests("/api/module/analytics/batch").size(), "four quota batch attempts");
            String first = api.requests("/api/module/analytics/batch").get(0).body;
            for (RecordedRequest request : api.requests("/api/module/analytics/batch")) {
                eq(first, request.body, "quota replay byte-identical");
            }
        } finally {
            api.stop();
        }
    }

    private static void testAnalyticsTerminalResponses() throws Exception {
        System.out.println("[TEST] analytics terminal responses");
        MockApi api = new MockApi();
        try {
            api.queue("core/capabilities.php", 200, capabilitiesJson(25, 65536, 1, true));
            api.queue("/api/module/analytics/batch", 409, analyticsErrorJson("batch_conflict", 0));
            api.queue("/api/module/analytics/batch", 400, analyticsErrorJson("invalid_batch", 0));
            api.queue("/api/module/analytics/batch", 401, analyticsErrorJson("invalid_player_token", 0));
            api.queue("core/capabilities.php", 200, capabilitiesJson(25, 65536, 1, true));
            api.queue("/api/module/analytics/batch", 403, analyticsErrorJson("analytics_disabled", 0));
            Client client = analyticsClient(api);
            Analytics analytics = new Analytics(client);
            check(analytics.initialize("PLAYER", true), "terminal initialize");
            eq(TrackResult.QUEUED, analytics.trackMatchEnded(), "terminal event queued");
            eq(FlushStatus.REJECTED, analytics.flush().getStatus(), "batch conflict rejected");
            eq(0, analytics.getCount(), "conflicted batch dropped");
            eq(TrackResult.QUEUED, analytics.trackMatchEnded(), "event queued after conflict");
            eq(FlushStatus.REJECTED, analytics.flush().getStatus(), "malformed batch rejected");
            eq(0, analytics.getCount(), "malformed batch dropped");
            eq(TrackResult.QUEUED, analytics.trackMatchEnded(), "event queued before unauthorized");
            eq(FlushStatus.REFRESH_HOME, analytics.flush().getStatus(), "unauthorized requires home refresh");
            check(!analytics.isEnabled(), "unauthorized disables analytics");
            eq(0, analytics.getCount(), "unauthorized clears analytics state");
            eq(TrackResult.DISABLED, analytics.trackMatchEnded(), "track disabled after shutdown");
            check(analytics.initialize("PLAYER", true), "explicit reinitialize");
            eq(TrackResult.QUEUED, analytics.trackMatchEnded(), "event queued after reinitialize");
            eq(FlushStatus.DISABLED, analytics.flush().getStatus(), "feature-disabled shuts down");
            check(!analytics.isEnabled(), "feature-disabled remains disabled");
        } finally {
            api.stop();
        }
    }

    private static void testAnalyticsConcurrentFlush() throws Exception {
        System.out.println("[TEST] analytics concurrent flush busy");
        MockApi api = new MockApi();
        ExecutorService executor = Executors.newSingleThreadExecutor();
        try {
            api.queue("core/capabilities.php", 200, capabilitiesJson(25, 65536, 1, true));
            api.queue("/api/module/analytics/batch", 202, acceptedJson(1, 0));
            api.delay("/api/module/analytics/batch", 400);
            Client client = analyticsClient(api);
            Analytics analytics = new Analytics(client);
            check(analytics.initialize("PLAYER", true), "concurrency initialize");
            eq(TrackResult.QUEUED, analytics.trackSessionStarted(), "concurrency event queued");
            Future<AnalyticsFlushResult> first = executor.submit(analytics::flush);
            for (int i = 0; i < 100 && api.requests("/api/module/analytics/batch").isEmpty(); i++) {
                Thread.sleep(10);
            }
            eq(1, api.requests("/api/module/analytics/batch").size(), "first flush reached transport");
            eq(FlushStatus.BUSY, analytics.flush().getStatus(), "concurrent flush busy");
            eq(FlushStatus.ACCEPTED, first.get(2, TimeUnit.SECONDS).getStatus(), "first flush accepted");
            eq(0, analytics.getCount(), "concurrent flush removed batch");
        } finally {
            executor.shutdownNow();
            api.stop();
        }
    }


    private static void testPlayerSaves(MockApi api, Client client) throws Exception {
        System.out.println("[TEST] conditional player saves");

        String raw = "{\"chapter\":1,\"large\":123456789012345678901234567890}";
        api.queue("/api/module/saves/0", 201, "{\"success\":true,\"version\":1}", "\"1-abc\"");
        PlayerSaveResponse created = Saves.create(client, "PT", 0, raw);
        check(created.isSuccess(), "save create success");
        eq(1, created.version, "save create version");
        eq("\"1-abc\"", created.getEtag(), "save create etag captured");
        check(!created.isVersionConflict(), "save create is not conflict");
        RecordedRequest create = api.lastRequest("/api/module/saves/0");
        eq("PUT", create.method, "save create uses PUT");
        eq(raw, create.body, "save create preserves exact raw JSON");
        eq("*", create.headers.get("if-none-match"), "save create sends If-None-Match star");
        eq("PT", create.headers.get("x-game-player-token"), "save create sends player token header");
        check(create.headers.get("content-type") != null && create.headers.get("content-type").startsWith("application/json"),
            "save create sends JSON content type");

        api.queue("/api/module/saves/0", 200,
            "{\"success\":true,\"version\":2,\"payload\":{\"large\":123456789012345678901234567890,\"text\":\"brace }\"}}",
            "\"2-def\"");
        PlayerSaveResponse read = Saves.get(client, "PT", 0);
        check(read.isSuccess(), "save read success");
        eq(new BigInteger("123456789012345678901234567890"), read.payload.get("large").bigIntegerValue(),
            "save read preserves large integer");
        eq("GET", api.lastRequest("/api/module/saves/0").method, "save read uses GET");

        api.queue("/api/module/saves/0", 412,
            "{\"success\":false,\"error\":\"save_version_conflict\",\"code\":\"save_version_conflict\",\"version\":2}",
            "\"2-def\"");
        PlayerSaveResponse conflict = Saves.update(client, "PT", 0, Map.of("chapter", 2), "\"1-abc\"");
        check(!conflict.isSuccess(), "save conflict unsuccessful");
        check(conflict.isVersionConflict(), "save conflict typed");
        eq(2, conflict.version, "save conflict current version");
        eq("\"2-def\"", conflict.getEtag(), "save conflict current etag");
        RecordedRequest update = api.lastRequest("/api/module/saves/0");
        eq("\"1-abc\"", update.headers.get("if-match"), "save update sends exact quoted If-Match");
        eq("{\"chapter\":2}", update.body, "save update serializes object payload");

        int requests = api.requests("/api/module/saves/0").size();
        check(illegalArgument(() -> Saves.create(client, "PT", 8, Map.of())), "invalid save slot rejected client-side");
        check(illegalArgument(() -> Saves.update(client, "PT", 0, Map.of(), "1-abc")), "unquoted save etag rejected client-side");
        check(illegalArgument(() -> Saves.create(client, "PT", 0, new int[0])), "non-object save payload rejected client-side");
        check(illegalArgument(() -> Saves.create(client, "PT", 0, "{broken")), "invalid save JSON rejected client-side");
        eq(requests, api.requests("/api/module/saves/0").size(), "save validation happens before transport");
    }

    // ====================== Main ======================


    private static void testResolveGameDiscoveryV2(MockApi api, Client client) throws IOException {
        System.out.println("[TEST] discovery v2 resolution");

        api.when("core/discover.php",
            "{\"success\":true,\"region\":\"eu\",\"node\":{\"region\":\"eu\",\"label\":\"Europe\",\"api_url\":\"https://eu.example/api\",\"realtime\":null}}");
        GameNodeResponse legacy = Regions.resolveGame(client, "PUB");
        RecordedRequest rec = api.lastRequest("core/discover.php");
        eq("POST", rec.method, "legacy resolve uses POST");
        eq("PUB", rec.headers.get("x-api-token"), "legacy resolve sends key in header");
        eq("PUB", parse(rec.body).asText(), "legacy resolve preserves scalar body");
        check(legacy.getRouting() == null, "legacy resolve has no routing object");
        check(!legacy.supportsRouteCapability("discovery_v2"), "legacy resolve has no echoed capabilities");

        api.when("core/discover.php",
            "{\"success\":true,\"region\":\"eu\",\"node\":{\"region\":\"eu\",\"label\":\"Europe\",\"api_url\":\"https://eu.example/api\",\"realtime\":null}," +
            "\"routing\":{\"version\":2,\"project_id\":42,\"allocation_revision\":7,\"expires_at\":\"2026-12-09T21:00:00Z\",\"mode\":\"compatibility\"," +
            "\"primary\":{\"type\":\"home\",\"region\":\"eu\",\"api_url\":\"https://eu.example/api\",\"realtime\":null,\"eligible\":true,\"reason\":\"compatibility_home\"}," +
            "\"candidates\":[{\"type\":\"home\",\"region\":\"eu\",\"api_url\":\"https://eu.example/api\",\"realtime\":null,\"eligible\":true,\"reason\":\"compatibility_home\"}]," +
            "\"capabilities\":[\"discovery_v2\"]}}");
        GameNodeResponse resolved = Regions.resolveGame(client, "PUB", 2,
            List.of("TYPED_ERRORS", "discovery_v2", "discovery_v2", "bad chars"));
        JsonNode body = parse(api.lastRequest("core/discover.php").body);
        eq(2, body.get("route_version").asInt(), "v2 resolve sends route_version");
        eq("typed_errors", body.get("capabilities").get(0).asText(), "v2 capabilities normalized");
        eq("discovery_v2", body.get("capabilities").get(1).asText(), "v2 capabilities deduplicated");
        eq(2, body.get("capabilities").size(), "v2 invalid capability omitted");
        eq(42, resolved.getRouting().getProjectId(), "v2 routing project id typed");
        eq(Integer.valueOf(7), resolved.getRouting().getAllocationRevision(), "v2 allocation revision typed");
        eq("compatibility", resolved.getRouting().getMode(), "v2 routing mode typed");
        eq("home", resolved.getRouting().getPrimary().getType(), "v2 primary candidate typed");
        eq("compatibility_home", resolved.getRouting().getCandidates().get(0).getReason(), "v2 candidate reason typed");
        check(resolved.supportsRouteCapability("DISCOVERY_V2"), "capability helper case-insensitive");
        check(!resolved.supportsRouteCapability("typed_errors"), "unsupported echo not enabled");

        Regions.resolveGame(client, "PUB", 2);
        body = parse(api.lastRequest("core/discover.php").body);
        eq("discovery_v2", body.get("capabilities").get(0).asText(), "v2 default discovery capability declared");
        eq("route_refresh", body.get("capabilities").get(1).asText(), "v2 default refresh capability declared");
        eq(2, body.get("capabilities").size(), "v2 default capability count");

        api.when("core/route.php",
            "{\"success\":true,\"region\":\"eu\",\"node\":{\"region\":\"eu\",\"label\":\"Europe\",\"api_url\":\"https://eu.example/api\",\"realtime\":null}," +
            "\"routing\":{\"version\":2,\"project_id\":42,\"allocation_revision\":7,\"expires_at\":\"2026-12-09T21:00:00Z\",\"mode\":\"compatibility\"," +
            "\"primary\":{\"type\":\"home\",\"region\":\"eu\",\"eligible\":true},\"candidates\":[],\"capabilities\":[\"discovery_v2\",\"route_refresh\"]}," +
            "\"refresh\":{\"presented_allocation_revision\":7,\"status\":\"current\"}}");
        RouteRefreshResponse refreshed = Regions.refreshRoute(client, "PUB", 7);
        RecordedRequest refreshRequest = api.lastRequest("core/route.php");
        eq("POST", refreshRequest.method, "route refresh uses POST");
        eq("PUB", refreshRequest.headers.get("x-api-token"), "route refresh sends key in header");
        body = parse(refreshRequest.body);
        eq(2, body.get("route_version").asInt(), "route refresh sends route_version");
        eq(7, body.get("allocation_revision").asInt(), "route refresh presents generation");
        eq("discovery_v2", body.get("capabilities").get(0).asText(), "route refresh default discovery capability declared");
        eq("route_refresh", body.get("capabilities").get(1).asText(), "route refresh default refresh capability declared");
        eq(2, body.get("capabilities").size(), "route refresh default capability count");
        check(refreshed.getRouting() != null, "route refresh routing object exposed");
        eq(7, refreshed.getRefresh().get("presented_allocation_revision").asInt(), "route refresh presented revision parsed");
        eq("current", refreshed.getRefresh().get("status").asText(), "route refresh status parsed");
        check(refreshed.supportsRouteCapability("ROUTE_REFRESH"), "route refresh capability helper case-insensitive");
        check(!refreshed.supportsRouteCapability("typed_errors"), "route refresh does not enable unsupported echo");
    }

    static int runHarness() throws Exception {
        passed = 0;
        failed = 0;
        MockApi api = new MockApi();
        Client client = new Client("PUB", "PRIV", api.baseUrl(), null);

        try {
            api.when("/api/module/dvs", "{\"success\":true,\"xp\":42}");
            check(Dvs.send(client, Map.of("action", "lookup_manifest")).rawJson.contains("\"xp\":42"), "DVS reply");
            check(!api.lastRequest("/api/module/dvs").headers.containsKey("x-game-player-token"), "game-only manifest lookup");
            Dvs.send(client, Map.of("action", "progress"), "PLAYER");
            check("PLAYER".equals(api.lastRequest("/api/module/dvs").headers.get("x-game-player-token")), "DVS player");
            Rooms.getRoomStateCheckpointJson(client, "PLAYER");
            check("GET".equals(api.lastRequest("core/game_room.php/state/checkpoint").method), "checkpoint GET");
            MreApi.issueConnectTicket(client, "PLAYER", Map.of("room", "r"));
            check("POST".equals(api.lastRequest("module/net.php/ticket").method), "MRE ticket POST");
            Dvs.manageManifest(client, Map.of());
            check("PRIV".equals(api.lastRequest("/api/module/dvs/manifest").headers.get("x-api-private-token")), "manifest owner");
            testUrlConstruction();
            testEnumWireValues();
            testRegisterPlayer(api, client);
            testProviderRestoreFlag(api, client);
            testGameDataTyped(api, client);
            testPendingActionsTyped(api, client);
            testPollActionsTyped(api, client);
            testPollUpdatesTyped(api, client);
            testSubmitActionRequest(api, client);
            testOperationIds(api, client);
            testBanPlayerWireValue(api, client);
            testCensorText(api, client);
            testLocalTextFilter();
            testErrorResponse(api, client);
            testErrorConverter();
            testResolveGameDiscoveryV2(api, client);
            testPlayerSaves(api, client);
            testAnalyticsWireContract();
            testAnalyticsInitializationFailClosed();
            testAnalyticsValidation();
            testAnalyticsPauseAndExpiry();
            testAnalyticsAmbiguousReplay();
            testAnalyticsMalformedAndQuota();
            testAnalyticsTerminalResponses();
            testAnalyticsConcurrentFlush();
            testTokenBudget(api, client);
        } finally {
            api.stop();
        }

        int recoveryFailed = RealtimeRecoveryTests.runHarness();

        System.out.println();
        System.out.println("=== " + passed + " passed, " + (failed + recoveryFailed) + " failed (realtime recovery suite counted above) ===");
        return failed + recoveryFailed;
    }

    public static void main(String[] args) throws Exception {
        if (runHarness() > 0) {
            System.exit(1);
        }
    }
}
