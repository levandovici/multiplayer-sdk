package com.michitai.multiplayer;

import com.sun.net.httpserver.HttpExchange;
import com.sun.net.httpserver.HttpServer;

import com.michitai.multiplayer.module.realtime.Realtime;
import com.michitai.multiplayer.module.realtime.RealtimeRecovery;
import com.michitai.multiplayer.module.realtime.RealtimeRecoveryException;
import com.michitai.multiplayer.module.realtime.RealtimeServerInfo;
import com.michitai.multiplayer.module.realtime.TokenResponse;

import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.DatagramPacket;
import java.net.DatagramSocket;
import java.net.InetSocketAddress;
import java.net.ServerSocket;
import java.net.Socket;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.util.ArrayList;
import java.util.Base64;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.UUID;
import java.util.concurrent.CopyOnWriteArrayList;
import java.util.concurrent.atomic.AtomicInteger;
import java.util.concurrent.atomic.AtomicLong;

/**
 * Hermetic bounded realtime recovery coverage for the Java SDK. Uses a mock
 * HTTP API (resume exchange) plus a raw loopback WebSocket/UDP realtime
 * server, mirroring the .NET/Python recovery harnesses.
 *
 * Run: java -cp "bin;bin-test;lib/*" com.michitai.multiplayer.RealtimeRecoveryTests
 */
public class RealtimeRecoveryTests {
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

    // ====================== Mock HTTP API ======================

    private static class RecordedRequest {
        String method;
        String path;
        String body;
        Map<String, String> headers;
    }

    private static class MockApi {
        final HttpServer server;
        final Map<String, List<String>> sequenceBodies = new HashMap<>();
        final Map<String, List<Integer>> sequenceStatuses = new HashMap<>();
        final Map<String, RecordedRequest> requests = new HashMap<>();
        final Map<String, AtomicInteger> hits = new HashMap<>();

        MockApi() throws IOException {
            server = HttpServer.create(new InetSocketAddress("127.0.0.1", 0), 0);
            server.createContext("/", this::handle);
            server.start();
        }

        /** Pops (status, body) pairs in order per hit; the last one repeats. */
        void whenSequence(String path, List<Integer> statuses, List<String> bodies) {
            sequenceStatuses.put(path, statuses);
            sequenceBodies.put(path, bodies);
        }

        void when(String path, String json) {
            whenSequence(path, List.of(200), List.of(json));
        }

        void whenStatus(String path, int status, String json) {
            whenSequence(path, List.of(status), List.of(json));
        }

        int hitCount(String path) {
            AtomicInteger h = hits.get(path);
            return h == null ? 0 : h.get();
        }

        RecordedRequest lastRequest(String path) {
            return requests.get(path);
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
            rec.body = new String(ex.getRequestBody().readAllBytes(), StandardCharsets.UTF_8);
            rec.headers = new HashMap<>();
            ex.getRequestHeaders().forEach((k, v) ->
                rec.headers.put(k.toLowerCase(), String.join(",", v)));
            requests.put(path, rec);
            int hit = hits.computeIfAbsent(path, k -> new AtomicInteger()).incrementAndGet() - 1;

            int status = 200;
            String json = "{\"success\":false,\"error\":\"Invalid endpoint\"}";
            List<String> bodies = sequenceBodies.get(path);
            if (bodies != null) {
                int idx = Math.min(hit, bodies.size() - 1);
                status = sequenceStatuses.get(path).get(idx);
                json = bodies.get(idx);
            }
            byte[] bytes = json.getBytes(StandardCharsets.UTF_8);
            ex.getResponseHeaders().set("Content-Type", "application/json");
            ex.sendResponseHeaders(status, bytes.length);
            try (OutputStream os = ex.getResponseBody()) {
                os.write(bytes);
            }
        }
    }

    // ====================== Loopback realtime server ======================

    /**
     * Minimal raw WebSocket + UDP realtime server for hermetic recovery
     * coverage. Connection 1 receives a close frame with code 1012 shortly
     * after its connected payload when closeFirstConnection is set;
     * replacement connections stay open. When suppressConnectedPayload is
     * set the server accepts sockets but never sends the connected payload.
     */
    private static class LoopbackRealtimeServer {
        final ServerSocket server;
        final DatagramSocket udp;
        final int udpPort;
        final boolean suppressConnectedPayload;
        final boolean closeFirstConnection;
        final List<String> tokenHeaders = new CopyOnWriteArrayList<>();
        final AtomicInteger accepted = new AtomicInteger(0);
        final AtomicInteger udpBindCount = new AtomicInteger(0);
        volatile boolean closed = false;

        LoopbackRealtimeServer(boolean suppressConnectedPayload, boolean closeFirstConnection) throws IOException {
            this.suppressConnectedPayload = suppressConnectedPayload;
            this.closeFirstConnection = closeFirstConnection;
            server = new ServerSocket(0, 50, java.net.InetAddress.getByName("127.0.0.1"));
            udp = new DatagramSocket(0, java.net.InetAddress.getByName("127.0.0.1"));
            udpPort = udp.getLocalPort();
            Thread acceptThread = new Thread(this::acceptLoop, "loopback-ws-accept");
            acceptThread.setDaemon(true);
            acceptThread.start();
            Thread udpThread = new Thread(this::udpLoop, "loopback-udp");
            udpThread.setDaemon(true);
            udpThread.start();
        }

        String wsUrl() {
            return "ws://127.0.0.1:" + server.getLocalPort();
        }

        void close() {
            closed = true;
            try { server.close(); } catch (Exception ignored) {}
            try { udp.close(); } catch (Exception ignored) {}
        }

        private void udpLoop() {
            byte[] buf = new byte[2048];
            while (!closed) {
                try {
                    DatagramPacket packet = new DatagramPacket(buf, buf.length);
                    udp.receive(packet);
                    if (packet.getLength() < 21) continue;
                    byte[] data = packet.getData();
                    if (data[0] != 'M' || data[1] != 'U' || data[2] != 'R' || data[3] != '1') continue;
                    if (data[4] != 1) continue; // BIND only
                    udpBindCount.incrementAndGet();
                    byte[] body = "{\"ok\":true}".getBytes(StandardCharsets.UTF_8);
                    byte[] reply = new byte[21 + body.length];
                    System.arraycopy(data, packet.getOffset(), reply, 0, 21);
                    reply[4] = 2; // BIND_ACK
                    System.arraycopy(body, 0, reply, 21, body.length);
                    udp.send(new DatagramPacket(reply, reply.length, packet.getAddress(), packet.getPort()));
                } catch (Exception ex) {
                    if (closed) break;
                }
            }
        }

        private void acceptLoop() {
            while (!closed) {
                try {
                    Socket socket = server.accept();
                    int number = accepted.incrementAndGet();
                    Thread t = new Thread(() -> handleSocket(socket, number), "loopback-ws-" + number);
                    t.setDaemon(true);
                    t.start();
                } catch (Exception ex) {
                    if (closed) break;
                }
            }
        }

        private void handleSocket(Socket socket, int number) {
            try {
                socket.setSoTimeout(15000);
                InputStream in = socket.getInputStream();
                OutputStream out = socket.getOutputStream();

                // Read HTTP upgrade request headers.
                StringBuilder headers = new StringBuilder();
                while (true) {
                    int b = in.read();
                    if (b < 0) { socket.close(); return; }
                    headers.append((char) b);
                    int len = headers.length();
                    if (len >= 4
                        && headers.charAt(len - 4) == '\r' && headers.charAt(len - 3) == '\n'
                        && headers.charAt(len - 2) == '\r' && headers.charAt(len - 1) == '\n') {
                        break;
                    }
                    if (len > 16384) { socket.close(); return; }
                }
                String key = null;
                String token = null;
                for (String line : headers.toString().split("\r\n")) {
                    int colon = line.indexOf(':');
                    if (colon < 0) continue;
                    String name = line.substring(0, colon).trim().toLowerCase();
                    String value = line.substring(colon + 1).trim();
                    if ("sec-websocket-key".equals(name)) key = value;
                    if ("x-realtime-token".equals(name)) token = value;
                }
                tokenHeaders.add(token);
                if (key == null) { socket.close(); return; }

                String accept = Base64.getEncoder().encodeToString(
                    MessageDigest.getInstance("SHA-1")
                        .digest((key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").getBytes(StandardCharsets.UTF_8)));
                String response = "HTTP/1.1 101 Switching Protocols\r\n"
                    + "Upgrade: websocket\r\n"
                    + "Connection: Upgrade\r\n"
                    + "Sec-WebSocket-Accept: " + accept + "\r\n\r\n";
                out.write(response.getBytes(StandardCharsets.UTF_8));
                out.flush();

                if (!suppressConnectedPayload) {
                    String connected = "{\"type\":\"connected\",\"data\":{\"connection_id\":\""
                        + UUID.randomUUID() + "\",\"udp_port\":" + udpPort + "}}";
                    sendFrame(out, 1, connected.getBytes(StandardCharsets.UTF_8));
                }

                if (number == 1 && closeFirstConnection && !suppressConnectedPayload) {
                    Thread closer = new Thread(() -> {
                        try {
                            Thread.sleep(150);
                            java.io.ByteArrayOutputStream payload = new java.io.ByteArrayOutputStream();
                            payload.write(1012 >>> 8);
                            payload.write(1012 & 0xFF);
                            payload.write("Room recovery in progress".getBytes(StandardCharsets.UTF_8));
                            synchronized (out) {
                                sendFrame(out, 8, payload.toByteArray());
                            }
                        } catch (Exception ignored) {}
                    }, "loopback-close-1012");
                    closer.setDaemon(true);
                    closer.start();
                }

                // Frame reader loop — answers client close frames.
                while (!closed) {
                    int opcode = readFrame(in);
                    if (opcode < 0) break;
                    if (opcode == 8) {
                        synchronized (out) {
                            sendFrame(out, 8, new byte[0]);
                        }
                        break;
                    }
                }
            } catch (Exception ignored) {
                // Loopback teardown is best-effort.
            } finally {
                try { socket.close(); } catch (Exception ignored) {}
            }
        }

        /** Writes one unmasked server frame. */
        private static void sendFrame(OutputStream out, int opcode, byte[] payload) throws IOException {
            synchronized (out) {
                out.write(0x80 | opcode);
                if (payload.length < 126) {
                    out.write(payload.length);
                } else if (payload.length <= 0xFFFF) {
                    out.write(126);
                    out.write((payload.length >>> 8) & 0xFF);
                    out.write(payload.length & 0xFF);
                } else {
                    out.write(127);
                    for (int i = 7; i >= 0; i--) {
                        out.write((int) ((payload.length >>> (8 * i)) & 0xFF));
                    }
                }
                out.write(payload);
                out.flush();
            }
        }

        /**
         * Reads one masked client frame and returns its opcode, or -1 on
         * EOF/error. Payload bytes are consumed and discarded — the harness
         * only needs close-frame detection.
         */
        private static int readFrame(InputStream in) throws IOException {
            int b1 = in.read();
            if (b1 < 0) return -1;
            int b2 = in.read();
            if (b2 < 0) return -1;
            int opcode = b1 & 0x0F;
            boolean masked = (b2 & 0x80) != 0;
            long length = b2 & 0x7F;
            if (length == 126) {
                length = ((long) in.read() << 8) | in.read();
            } else if (length == 127) {
                length = 0;
                for (int i = 0; i < 8; i++) {
                    length = (length << 8) | in.read();
                }
            }
            if (masked) {
                for (int i = 0; i < 4; i++) in.read();
            }
            long remaining = length;
            byte[] scratch = new byte[4096];
            while (remaining > 0) {
                int n = in.read(scratch, 0, (int) Math.min(scratch.length, remaining));
                if (n < 0) return -1;
                remaining -= n;
            }
            return opcode;
        }
    }

    // ====================== Recovery probe ======================

    private static class Probe implements Realtime.RecoveryListener {
        final AtomicInteger reconnectingCount = new AtomicInteger(0);
        final AtomicInteger recoveredCount = new AtomicInteger(0);
        final AtomicInteger failedCount = new AtomicInteger(0);
        final List<Integer> delays = new CopyOnWriteArrayList<>();
        volatile TokenResponse recoveredCredentials;
        volatile RealtimeRecoveryException lastError;
        volatile int failedAttempts;

        @Override
        public void onReconnecting(int attempt, int delayMs, RealtimeRecoveryException previousError) {
            reconnectingCount.incrementAndGet();
            delays.add(delayMs);
        }

        @Override
        public void onRecovered(TokenResponse credentials, int attempt) {
            recoveredCount.incrementAndGet();
            recoveredCredentials = credentials;
        }

        @Override
        public void onRecoveryFailed(RealtimeRecoveryException error, int attemptsMade) {
            failedCount.incrementAndGet();
            lastError = error;
            failedAttempts = attemptsMade;
        }
    }

    private static String resumeSuccessJson(LoopbackRealtimeServer rt) {
        return "{\"success\":true,\"token\":\"conn-token-same\","
            + "\"resume_token\":\"resume-token-same\",\"resume_expires_in\":600,"
            + "\"realtime_server\":{\"host\":\"127.0.0.1\",\"port\":" + rt.wsUrl().substring("ws://127.0.0.1:".length())
            + ",\"protocol\":\"ws\",\"udp_port\":" + rt.udpPort + "}}";
    }

    private static boolean waitFor(java.util.function.BooleanSupplier cond, long timeoutMs) {
        long deadline = System.currentTimeMillis() + timeoutMs;
        while (System.currentTimeMillis() < deadline) {
            if (cond.getAsBoolean()) return true;
            try {
                Thread.sleep(20);
            } catch (InterruptedException ex) {
                Thread.currentThread().interrupt();
                return false;
            }
        }
        return cond.getAsBoolean();
    }

    // ====================== Tests ======================

    private static void testRealtimeServerUrl() {
        System.out.println("[TEST] realtimeServerUrl coordinate parsing");

        RealtimeServerInfo info = new RealtimeServerInfo();
        info.setHost("relay-1.example.com");
        info.setPort(8443);
        info.setProtocol("wss");
        eq("wss://relay-1.example.com:8443", Realtime.realtimeServerUrl(info), "explicit wss coordinates");

        info.setProtocol("WS");
        eq("ws://relay-1.example.com:8443", Realtime.realtimeServerUrl(info), "protocol lowercased");

        info.setProtocol("bogus");
        eq("wss://relay-1.example.com:8443", Realtime.realtimeServerUrl(info), "unknown protocol falls back to wss");

        info.setProtocol("wss");
        info.setPort(0);
        eq("wss://relay-1.example.com:443", Realtime.realtimeServerUrl(info), "port zero defaults to 443 for wss");

        eq("wss://realtime.michitai.com", Realtime.realtimeServerUrl(null), "null coordinates use compatibility fallback");
        RealtimeServerInfo empty = new RealtimeServerInfo();
        empty.setHost("  ");
        eq("ws://fallback.example:1", Realtime.realtimeServerUrl(empty, "ws://fallback.example:1"),
            "blank host uses supplied fallback");
    }

    private static void testResumeHeaderTransport(MockApi api, Client client) throws IOException {
        System.out.println("[TEST] low-level resume header transport");

        api.when("module/realtime.php/resume",
            "{\"success\":true,\"token\":\"conn-1\",\"resume_token\":\"res-1\",\"resume_expires_in\":600,"
            + "\"resume_expires_at\":\"2026-12-13T00:00:00Z\","
            + "\"realtime_server\":{\"host\":\"127.0.0.1\",\"port\":9000,\"protocol\":\"ws\",\"udp_port\":9001}}");

        TokenResponse res = Realtime.resume(client, "player-secret", "resume-secret");
        check(res.isSuccess(), "resume success");
        eq("conn-1", res.getToken(), "resume connect token parsed");
        eq("res-1", res.getResumeToken(), "resume token parsed");
        eq(600L, res.getResumeExpiresIn(), "resume expiry parsed");
        eq("2026-12-13T00:00:00Z", res.getResumeExpiresAt(), "resume expires_at parsed");
        eq(9000, res.getRealtimeServer().getPort(), "resume relay port parsed");
        eq(9001, res.getRealtimeServer().getUdpPort(), "resume relay udp port parsed");
        eq(200, res.getHttpStatus(), "resume http status recorded");

        RecordedRequest rec = api.lastRequest("module/realtime.php/resume");
        eq("POST", rec.method, "resume uses POST");
        eq("player-secret", rec.headers.get("x-game-player-token"), "resume player token header");
        eq("resume-secret", rec.headers.get("x-realtime-resume-token"), "resume scoped token header");
        check(!rec.path.contains("resume-secret"), "resume secret stays out of path");
    }

    private static void testResumeErrorEvidence(MockApi api, Client client) throws IOException {
        System.out.println("[TEST] resume typed error evidence");

        api.whenStatus("module/realtime.php/resume", 401,
            "{\"success\":false,\"error\":\"Invalid or expired realtime resume credential\",\"code\":\"invalid_resume_token\"}");
        TokenResponse res = Realtime.resume(client, "player-secret", "wrong");
        check(!res.isSuccess(), "invalid resume rejected");
        eq("invalid_resume_token", res.getCode(), "typed code parsed");
        eq(401, res.getHttpStatus(), "error http status recorded");

        api.whenStatus("module/realtime.php/resume", 503,
            "{\"success\":false,\"error\":\"The assigned game server is temporarily unavailable\",\"code\":\"target_unavailable\",\"retry_after\":1.5}");
        res = Realtime.resume(client, "player-secret", "resume-secret");
        eq("target_unavailable", res.getCode(), "transient typed code parsed");
        eq(1.5, res.getRetryAfter(), "retry_after parsed");
        eq(503, res.getHttpStatus(), "transient http status recorded");
    }

    private static void testUnexpectedCloseRecovery() throws Exception {
        System.out.println("[TEST] unexpected close recovers onto returned coordinates");

        LoopbackRealtimeServer rt = new LoopbackRealtimeServer(false, true);
        MockApi api = new MockApi();
        try {
            api.when("module/realtime.php/resume", resumeSuccessJson(rt));
            Client client = new Client("PUB", "PRIV", api.baseUrl(), null);
            RealtimeRecovery recovery = new RealtimeRecovery(client, "player-secret", "resume-secret",
                5, 50, 500, true);
            Probe probe = new Probe();
            Realtime realtime = new Realtime(rt.wsUrl(), recovery);
            realtime.setRecoveryListener(probe);

            check(realtime.connect("conn-token-same"), "initial connect succeeds");
            check(waitFor(() -> realtime.getConnectionId() != null, 3000), "initial connected payload arrives");
            check(realtime.connectUdp(), "initial UDP bind acknowledged");
            // BIND is an unreliable datagram and the client is allowed one
            // retry before acknowledging failure, so the server can observe
            // two wire datagrams for one logical bind even when both arrive.
            int initialUdpBindDatagrams = rt.udpBindCount.get();
            check(initialUdpBindDatagrams >= 1 && initialUdpBindDatagrams <= 2,
                "one logical initial UDP bind with at most one wire retry");

            boolean recovered = waitFor(() -> probe.recoveredCount.get() > 0, 8000);
            check(recovered, "recovery completed after 1012 close");
            eq(1, probe.recoveredCount.get(), "exactly one recovered event");
            eq(0, probe.failedCount.get(), "no recovery failure");
            check(probe.reconnectingCount.get() >= 1, "reconnecting event fired");
            eq(0, probe.delays.get(0).intValue(), "first attempt is immediate");
            check(rt.accepted.get() >= 2, "replacement socket accepted");
            eq("conn-token-same", rt.tokenHeaders.get(0), "initial connect token header");
            eq("conn-token-same", rt.tokenHeaders.get(rt.tokenHeaders.size() - 1),
                "replacement uses same connect token");
            check(realtime.isConnected(), "realtime connected after recovery");
            check(!realtime.isRecovering(), "recovering flag clears after success");
            check(waitFor(realtime::isUdpConnected, 4000), "UDP rebound after recovery");
            check(rt.udpBindCount.get() > initialUdpBindDatagrams, "replacement UDP bind reached server");
            check(api.hitCount("module/realtime.php/resume") >= 1, "resume endpoint hit");
            RecordedRequest rec = api.lastRequest("module/realtime.php/resume");
            eq("resume-secret", rec.headers.get("x-realtime-resume-token"), "recovery resume uses scoped header");
            realtime.disconnect();
        } finally {
            rt.close();
            api.stop();
        }
    }

    private static void testTerminalInvalidCredential() throws Exception {
        System.out.println("[TEST] terminal invalid credential stops immediately");

        LoopbackRealtimeServer rt = new LoopbackRealtimeServer(false, true);
        MockApi api = new MockApi();
        try {
            api.whenStatus("module/realtime.php/resume", 401,
                "{\"success\":false,\"error\":\"Invalid or expired realtime resume credential\",\"code\":\"invalid_resume_token\"}");
            Client client = new Client("PUB", "PRIV", api.baseUrl(), null);
            RealtimeRecovery recovery = new RealtimeRecovery(client, "player-secret", "bad-resume",
                5, 50, 500, true);
            Probe probe = new Probe();
            Realtime realtime = new Realtime(rt.wsUrl(), recovery);
            realtime.setRecoveryListener(probe);

            check(realtime.connect("conn-token-same"), "initial connect succeeds");
            check(waitFor(() -> realtime.getConnectionId() != null, 3000), "initial connected payload arrives");

            boolean failed = waitFor(() -> probe.failedCount.get() > 0, 8000);
            check(failed, "recovery failure event fired");
            eq(0, probe.recoveredCount.get(), "no recovery success");
            eq(1, probe.failedAttempts, "terminal failure after exactly one attempt");
            eq(1, api.hitCount("module/realtime.php/resume"), "only one resume exchange for terminal failure");
            check(probe.lastError != null && probe.lastError.isTerminal(), "terminal classification surfaced");
            eq("invalid_resume_token", probe.lastError != null ? probe.lastError.getCode() : null,
                "typed terminal code surfaced");
            eq(401, probe.lastError != null ? probe.lastError.getHttpStatus() : 0, "terminal http status surfaced");
            eq(1, rt.accepted.get(), "no replacement connect attempted after terminal failure");
            check(!realtime.isRecovering(), "recovering flag clears after terminal failure");
        } finally {
            rt.close();
            api.stop();
        }
    }

    private static void testTransientThenSuccess() throws Exception {
        System.out.println("[TEST] transient retry pacing then success");

        LoopbackRealtimeServer rt = new LoopbackRealtimeServer(false, true);
        MockApi api = new MockApi();
        try {
            api.whenSequence("module/realtime.php/resume",
                List.of(503, 200),
                List.of(
                    "{\"success\":false,\"error\":\"The assigned game server is temporarily unavailable\",\"code\":\"target_unavailable\",\"retry_after\":0.2}",
                    resumeSuccessJson(rt)));
            Client client = new Client("PUB", "PRIV", api.baseUrl(), null);
            RealtimeRecovery recovery = new RealtimeRecovery(client, "player-secret", "resume-secret",
                5, 50, 500, false);
            Probe probe = new Probe();
            Realtime realtime = new Realtime(rt.wsUrl(), recovery);
            realtime.setRecoveryListener(probe);

            check(realtime.connect("conn-token-same"), "initial connect succeeds");
            check(waitFor(() -> realtime.getConnectionId() != null, 3000), "initial connected payload arrives");

            boolean recovered = waitFor(() -> probe.recoveredCount.get() > 0, 8000);
            check(recovered, "recovery succeeded after transient failure");
            eq(2, api.hitCount("module/realtime.php/resume"), "two resume exchanges");
            check(probe.reconnectingCount.get() >= 2, "second reconnecting event fired");
            if (probe.delays.size() >= 2) {
                check(probe.delays.get(1) >= 200, "retry_after paced second delay within cap (got "
                    + probe.delays.get(1) + ")");
            } else {
                check(false, "second delay recorded");
            }
            eq(0, probe.failedCount.get(), "no failure after transient success");
        } finally {
            rt.close();
            api.stop();
        }
    }

    private static void testBoundedExhaustion() throws Exception {
        System.out.println("[TEST] bounded exhaustion after transient failures");

        LoopbackRealtimeServer rt = new LoopbackRealtimeServer(false, true);
        MockApi api = new MockApi();
        try {
            api.whenStatus("module/realtime.php/resume", 503,
                "{\"success\":false,\"error\":\"The assigned game server is temporarily unavailable\",\"code\":\"target_unavailable\"}");
            Client client = new Client("PUB", "PRIV", api.baseUrl(), null);
            RealtimeRecovery recovery = new RealtimeRecovery(client, "player-secret", "resume-secret",
                3, 30, 100, false);
            Probe probe = new Probe();
            Realtime realtime = new Realtime(rt.wsUrl(), recovery);
            realtime.setRecoveryListener(probe);

            check(realtime.connect("conn-token-same"), "initial connect succeeds");
            check(waitFor(() -> realtime.getConnectionId() != null, 3000), "initial connected payload arrives");

            boolean failed = waitFor(() -> probe.failedCount.get() > 0, 10000);
            check(failed, "recovery failure after budget exhaustion");
            eq(3, probe.failedAttempts, "exactly max attempts consumed");
            eq(3, api.hitCount("module/realtime.php/resume"), "resume hit once per attempt");
            check(probe.lastError != null && !probe.lastError.isTerminal(), "transient failure stays non-terminal");
            eq(0, probe.recoveredCount.get(), "no recovery success on exhaustion");
            check(!realtime.isRecovering(), "recovering flag clears after exhaustion");
        } finally {
            rt.close();
            api.stop();
        }
    }

    private static void testExplicitDisconnectCancelsRecovery() throws Exception {
        System.out.println("[TEST] explicit disconnect cancels recovery during backoff");

        LoopbackRealtimeServer rt = new LoopbackRealtimeServer(false, true);
        MockApi api = new MockApi();
        try {
            api.whenStatus("module/realtime.php/resume", 503,
                "{\"success\":false,\"error\":\"The assigned game server is temporarily unavailable\",\"code\":\"target_unavailable\"}");
            Client client = new Client("PUB", "PRIV", api.baseUrl(), null);
            RealtimeRecovery recovery = new RealtimeRecovery(client, "player-secret", "resume-secret",
                5, 1500, 5000, false);
            Probe probe = new Probe();
            Realtime realtime = new Realtime(rt.wsUrl(), recovery);
            realtime.setRecoveryListener(probe);

            check(realtime.connect("conn-token-same"), "initial connect succeeds");
            check(waitFor(() -> realtime.getConnectionId() != null, 3000), "initial connected payload arrives");

            // Wait for the first attempt to fail so the loop sits in backoff.
            check(waitFor(() -> probe.reconnectingCount.get() >= 2, 5000), "loop entered backoff before second attempt");
            realtime.disconnect();
            Thread.sleep(400);
            eq(0, probe.recoveredCount.get(), "no recovery after explicit disconnect");
            eq(0, probe.failedCount.get(), "cancelled recovery emits no failure event");
            check(!realtime.isRecovering(), "recovering flag clears after cancellation");
            int hits = api.hitCount("module/realtime.php/resume");
            check(hits <= 1, "no further resume exchanges after cancellation (got " + hits + ")");
        } finally {
            rt.close();
            api.stop();
        }
    }

    private static void testInitialConnectFailureNoRecovery() throws Exception {
        System.out.println("[TEST] initial connect failure does not start recovery");

        MockApi api = new MockApi();
        try {
            api.when("module/realtime.php/resume", "{\"success\":false}");
            Client client = new Client("PUB", "PRIV", api.baseUrl(), null);
            RealtimeRecovery recovery = new RealtimeRecovery(client, "player-secret", "resume-secret",
                2, 30, 100, false);
            Probe probe = new Probe();
            // Nothing listens on this port — connect must fail without recovery.
            Realtime realtime = new Realtime("ws://127.0.0.1:9", recovery);
            realtime.setRecoveryListener(probe);

            check(!realtime.connect("conn-token-same"), "initial connect fails");
            Thread.sleep(400);
            eq(0, probe.reconnectingCount.get(), "no reconnecting event for initial failure");
            eq(0, api.hitCount("module/realtime.php/resume"), "no resume exchange for initial failure");
            check(!realtime.isRecovering(), "not recovering after initial failure");
        } finally {
            api.stop();
        }
    }

    private static void testConnectedPayloadGating() throws Exception {
        System.out.println("[TEST] replacement socket must receive connected payload");

        LoopbackRealtimeServer rt = new LoopbackRealtimeServer(false, true);
        MockApi api = new MockApi();
        try {
            // Coordinates point at a server that accepts but never sends connected.
            LoopbackRealtimeServer silent = new LoopbackRealtimeServer(true, false);
            try {
                api.when("module/realtime.php/resume",
                    "{\"success\":true,\"token\":\"conn-token-same\",\"resume_token\":\"resume-token-same\","
                    + "\"realtime_server\":{\"host\":\"127.0.0.1\",\"port\":"
                    + silent.wsUrl().substring("ws://127.0.0.1:".length())
                    + ",\"protocol\":\"ws\",\"udp_port\":" + silent.udpPort + "}}");
                Client client = new Client("PUB", "PRIV", api.baseUrl(), null);
                RealtimeRecovery recovery = new RealtimeRecovery(client, "player-secret", "resume-secret",
                    2, 30, 100, false);
                Probe probe = new Probe();
                Realtime realtime = new Realtime(rt.wsUrl(), recovery);
                realtime.setRecoveryListener(probe);

                check(realtime.connect("conn-token-same"), "initial connect succeeds");
                check(waitFor(() -> realtime.getConnectionId() != null, 3000), "initial connected payload arrives");

                boolean failed = waitFor(() -> probe.failedCount.get() > 0, 15000);
                check(failed, "gated replacement sockets exhaust the budget");
                eq(2, probe.failedAttempts, "both attempts consumed by payload gating");
                eq(0, probe.recoveredCount.get(), "no recovery without connected payload");
                check(silent.accepted.get() >= 2, "replacement sockets were opened and dropped");
            } finally {
                silent.close();
            }
        } finally {
            rt.close();
            api.stop();
        }
    }

    private static void testRecoveryValidation() {
        System.out.println("[TEST] recovery configuration validation");

        Client client = new Client("PUB");
        boolean thrown = false;
        try {
            new RealtimeRecovery(client, "player", "resume", 0, 500, 5000, true);
        } catch (IllegalArgumentException ex) {
            thrown = true;
        }
        check(thrown, "max attempts below 1 rejected");

        thrown = false;
        try {
            new RealtimeRecovery(client, "player", "resume", 21, 500, 5000, true);
        } catch (IllegalArgumentException ex) {
            thrown = true;
        }
        check(thrown, "max attempts above 20 rejected");

        thrown = false;
        try {
            new RealtimeRecovery(client, "player", "resume", 5, 6000, 5000, true);
        } catch (IllegalArgumentException ex) {
            thrown = true;
        }
        check(thrown, "max delay below base delay rejected");

        thrown = false;
        try {
            new RealtimeRecovery(client, " ", "resume");
        } catch (IllegalArgumentException ex) {
            thrown = true;
        }
        check(thrown, "blank player token rejected");

        thrown = false;
        try {
            new RealtimeRecovery(client, "player", "");
        } catch (IllegalArgumentException ex) {
            thrown = true;
        }
        check(thrown, "blank resume token rejected");

        RealtimeRecovery valid = new RealtimeRecovery(client, "player", "resume");
        eq(5, valid.getMaxAttempts(), "default max attempts");
        eq(500, valid.getBaseDelayMs(), "default base delay");
        eq(5000, valid.getMaxDelayMs(), "default max delay");
        check(valid.isRebindUdp(), "UDP rebind default enabled");
    }

    public static int runHarness() throws Exception {
        passed = 0;
        failed = 0;
        MockApi api = new MockApi();
        Client client = new Client("PUB", "PRIV", api.baseUrl(), null);

        try {
            testRealtimeServerUrl();
            testResumeHeaderTransport(api, client);
            testResumeErrorEvidence(api, client);
        } finally {
            api.stop();
        }

        testUnexpectedCloseRecovery();
        testTerminalInvalidCredential();
        testTransientThenSuccess();
        testBoundedExhaustion();
        testExplicitDisconnectCancelsRecovery();
        testInitialConnectFailureNoRecovery();
        testConnectedPayloadGating();
        testRecoveryValidation();

        System.out.println();
        System.out.println("=== realtime recovery: " + passed + " passed, " + failed + " failed ===");
        return failed;
    }

    public static void main(String[] args) throws Exception {
        if (runHarness() > 0) {
            System.exit(1);
        }
    }
}
