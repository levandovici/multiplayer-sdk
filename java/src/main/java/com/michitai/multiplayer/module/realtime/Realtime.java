package com.michitai.multiplayer.module.realtime;

import com.fasterxml.jackson.databind.JsonNode;
import com.fasterxml.jackson.databind.ObjectMapper;
import com.michitai.multiplayer.Client;
import com.michitai.multiplayer.OperationIdRequest;

import java.io.IOException;
import java.net.DatagramPacket;
import java.net.DatagramSocket;
import java.net.InetAddress;
import java.net.InetSocketAddress;
import java.net.URI;
import java.net.http.HttpClient;
import java.net.http.HttpRequest;
import java.net.http.HttpResponse;
import java.net.http.WebSocket;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.util.HashMap;
import java.util.Map;
import java.util.UUID;
import java.util.concurrent.CompletableFuture;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicBoolean;
import java.util.concurrent.atomic.AtomicInteger;
import java.util.concurrent.atomic.AtomicLong;

/**
 * Manages realtime communication in game rooms over two channels:
 * a reliable WebSocket (TCP) connection for control traffic plus one
 * optional bound UDP address for high-frequency unreliable traffic
 * (movement state, inputs). One player may hold one TCP connection
 * and one UDP binding at the same time — see {@link #connectUdp()}.
 * Pass a {@link RealtimeRecovery} to opt into bounded scoped-credential
 * reconnects after an unexpected established-session close.
 */
public class Realtime {
    /** Compatibility realtime WebSocket endpoint used when placement coordinates are absent. */
    public static final String DEFAULT_REALTIME_WEBSOCKET_URL = "wss://realtime.michitai.com";

    private volatile WebSocket webSocket;
    private volatile String token;
    private volatile String realtimeWebSocketUrl;
    private final ObjectMapper objectMapper;
    private final AtomicBoolean isConnected = new AtomicBoolean(false);
    private final RealtimeRecovery recovery;

    private final AtomicLong sessionEpoch = new AtomicLong(0);
    private final AtomicLong recoveryEpoch = new AtomicLong(0);
    private volatile boolean recovering = false;
    private volatile CompletableFuture<Boolean> connectReady;
    private volatile int placementEpoch = 0;
    private volatile RealtimeRecoveryMigration lastRecoveryMigration;

    // UDP companion channel state
    private volatile DatagramSocket udpSocket;
    private volatile Thread udpReaderThread;
    private final AtomicBoolean udpBound = new AtomicBoolean(false);
    private final AtomicLong udpGeneration = new AtomicLong(0);
    private volatile String connectionId;
    private final AtomicInteger serverUdpPort = new AtomicInteger(0);
    private final AtomicLong udpSeq = new AtomicLong(0);
    private volatile int lastUdpRttMs = 0;

    /**
     * Event raised when a message is received (either transport).
     */
    public interface MessageListener {
        void onMessage(String command, Object data, SenderInfo sender);
    }

    /**
     * Event raised when the WebSocket connection is established.
     * During recovery this also fires for a replacement socket; use
     * {@link RecoveryListener#onRecovered} to distinguish a completed
     * bounded recovery cycle.
     */
    public interface ConnectionListener {
        void onConnected();
    }

    /**
     * Bounded recovery lifecycle callbacks.
     */
    public interface RecoveryListener {
        /** Fires before each bounded attempt with (attempt, delayMs, previousError). First delay is zero. */
        default void onReconnecting(int attempt, int delayMs, RealtimeRecoveryException previousError) {}

        /** Fires after recovery resumes credentials, opens the replacement socket and receives its connected payload. */
        default void onRecovered(TokenResponse credentials, int attempt) {}

        /** Fires when the bounded recovery budget ends. Arguments are (last error, attempts made). */
        default void onRecoveryFailed(RealtimeRecoveryException error, int attemptsMade) {}
    }

    /**
     * Non-fatal realtime/recovery diagnostics.
     */
    public interface ErrorListener {
        void onError(String message, Exception error);
    }

    private volatile MessageListener messageListener;
    private volatile ConnectionListener connectionListener;
    private volatile RecoveryListener recoveryListener;
    private volatile ErrorListener errorListener;

    /**
     * Initializes a new Realtime instance.
     *
     * @param realtimeWebSocketUrl The WebSocket server URL (default: wss://realtime.michitai.com).
     * @param recovery Optional bounded scoped-credential recovery configuration.
     */
    public Realtime(String realtimeWebSocketUrl, RealtimeRecovery recovery) {
        this.realtimeWebSocketUrl = realtimeWebSocketUrl != null ? realtimeWebSocketUrl : DEFAULT_REALTIME_WEBSOCKET_URL;
        this.recovery = recovery;
        this.objectMapper = Client.JSON_MAPPER;
    }

    public Realtime(String realtimeWebSocketUrl) {
        this(realtimeWebSocketUrl, null);
    }

    public Realtime() {
        this(DEFAULT_REALTIME_WEBSOCKET_URL, null);
    }

    /**
     * Sets the message listener for received messages.
     */
    public void setMessageListener(MessageListener listener) {
        this.messageListener = listener;
    }

    /**
     * Sets the connection listener for connection events.
     */
    public void setConnectionListener(ConnectionListener listener) {
        this.connectionListener = listener;
    }

    /**
     * Sets the bounded recovery lifecycle listener.
     */
    public void setRecoveryListener(RecoveryListener listener) {
        this.recoveryListener = listener;
    }

    /**
     * Sets the non-fatal diagnostics listener.
     */
    public void setErrorListener(ErrorListener listener) {
        this.errorListener = listener;
    }

    /** The connection id issued by the server, or null before connect. */
    public String getConnectionId() {
        return connectionId;
    }

    /** True while a UDP address is bound to this session. */
    public boolean isUdpConnected() {
        return udpBound.get() && udpSocket != null;
    }

    /** True while the bounded recovery loop is active. */
    public boolean isRecovering() {
        return recovering;
    }

    /**
     * Migration evidence for the last completed recovery, or null before the
     * first one. Authoritative state must be resynchronized after every
     * recovery — in-flight traffic during the close/migration window is not
     * replayed.
     */
    public RealtimeRecoveryMigration getLastRecoveryMigration() {
        return lastRecoveryMigration;
    }

    /** Last measured UDP round-trip time in milliseconds (0 = unknown). */
    public int getLastUdpRttMs() {
        return lastUdpRttMs;
    }

    /**
     * Retrieves a realtime authentication token for WebSocket connections.
     *
     * @param client The API client instance.
     * @param playerToken The player's private authentication token.
     * @return Response containing the realtime token.
     * @throws IOException if the request fails.
     */
    public static TokenResponse getToken(Client client, String playerToken) throws IOException {
        return getToken(client, playerToken, null);
    }

    /**
     * Claims a realtime session token with an explicit exactly-once operation
     * ID. A fresh random ID is generated when {@code operationId} is null;
     * pass a stable value to retry the same logical claim across timeouts —
     * the replay returns the same session token instead of rotating it.
     *
     * @param client The API client instance.
     * @param playerToken The player's private authentication token.
     * @param operationId Exactly-once operation key — a fresh random ID is generated when null.
     * @return Response containing the realtime token.
     * @throws IOException if the request fails.
     */
    public static TokenResponse getToken(Client client, String playerToken, String operationId) throws IOException {
        String url = client.url(Endpoints.REALTIME_TOKEN);
        return client.send("POST", url, new OperationIdRequest(operationId), TokenResponse.class, playerToken, false);
    }

    /**
     * Exchanges a scoped realtime resume credential for a fresh connect window.
     * The player token uses the normal player header while the scoped secret
     * travels only in X-Realtime-Resume-Token. The exchange is idempotent
     * and normally returns the same connect/resume secrets with current
     * placement-aware relay coordinates.
     *
     * @param client The API client instance.
     * @param playerToken The player's private authentication token.
     * @param resumeToken The scoped realtime resume credential.
     * @return Response containing the same connect token plus current relay coordinates.
     * @throws IOException if the request fails.
     */
    public static TokenResponse resume(Client client, String playerToken, String resumeToken) throws IOException {
        String url = client.url(Endpoints.REALTIME_RESUME);
        Map<String, String> headers = new HashMap<>();
        headers.put("X-Realtime-Resume-Token", resumeToken);
        return client.send("POST", url, new OperationIdRequest(null), TokenResponse.class, playerToken, false, headers);
    }

    /**
     * Builds the WebSocket URL advertised in a token/resume response.
     * Placement-aware rooms may live on a numbered worker rather than the
     * compatibility realtime host, so clients should use these coordinates
     * for the initial connection as well as recovery.
     *
     * @param server The relay coordinates from a token/resume response (may be null).
     * @param fallback URL used when coordinates are absent or incomplete.
     * @return The WebSocket base URL without query parameters.
     */
    public static String realtimeServerUrl(RealtimeServerInfo server, String fallback) {
        if (server == null || server.getHost() == null || server.getHost().trim().isEmpty()) {
            return fallback;
        }
        String protocol = server.getProtocol() != null ? server.getProtocol().trim().toLowerCase() : "wss";
        if (!"ws".equals(protocol) && !"wss".equals(protocol)) {
            protocol = "wss";
        }
        int port = server.getPort();
        if (port <= 0 || port > 65535) {
            port = "wss".equals(protocol) ? 443 : 80;
        }
        return protocol + "://" + server.getHost() + ":" + port;
    }

    /**
     * Builds the WebSocket URL advertised in a token/resume response,
     * falling back to the compatibility realtime host.
     */
    public static String realtimeServerUrl(RealtimeServerInfo server) {
        return realtimeServerUrl(server, DEFAULT_REALTIME_WEBSOCKET_URL);
    }

    /**
     * Connects to the realtime WebSocket server using the provided token.
     * A manual connect is application intervention: it cancels any active
     * recovery loop and starts a fresh session generation.
     *
     * @param realtimeToken The realtime authentication token.
     * @return True if connection succeeded, false otherwise.
     */
    public boolean connect(String realtimeToken) {
        cancelRecovery();
        dropTransport();
        long session = sessionEpoch.incrementAndGet();
        return connectOnce(realtimeToken, realtimeWebSocketUrl, session);
    }

    private boolean connectOnce(String realtimeToken, String wsUrl, long session) {
        WebSocket socket = null;
        try {
            this.token = realtimeToken;
            isConnected.set(false);

            // The compatibility host may need a cheap HTTP wake-up. This is
            // deliberately skipped for worker/loopback coordinates and wake
            // failure never makes the realtime connect fail by itself.
            if (shouldWakeCompatibilityService(wsUrl)) {
                try {
                    HttpClient httpClient = HttpClient.newBuilder()
                        .connectTimeout(java.time.Duration.ofSeconds(10))
                        .build();
                    HttpRequest wakeRequest = HttpRequest.newBuilder()
                        .uri(URI.create("https://realtime.michitai.com/"))
                        .GET()
                        .build();
                    httpClient.send(wakeRequest, HttpResponse.BodyHandlers.ofString());
                } catch (Exception ignored) {
                    // Best-effort wake only.
                }
            }

            URI uri = buildWebSocketUri(wsUrl);

            final long capturedSession = session;
            final CompletableFuture<Boolean> ready = new CompletableFuture<>();
            final AtomicBoolean closeHandled = new AtomicBoolean(false);

            WebSocket.Listener listener = new WebSocket.Listener() {
                private final StringBuilder messageBuilder = new StringBuilder();

                @Override
                public CompletableFuture<Void> onText(WebSocket ws, CharSequence data, boolean last) {
                    messageBuilder.append(data);
                    if (last) {
                        String message = messageBuilder.toString();
                        messageBuilder.setLength(0);
                        handleMessage(message, capturedSession, ready);
                    }
                    ws.request(1);
                    return CompletableFuture.completedFuture(null);
                }

                @Override
                public void onOpen(WebSocket ws) {
                    ws.request(1);
                }

                @Override
                public CompletableFuture<Void> onClose(WebSocket ws, int statusCode, String reason) {
                    if (closeHandled.compareAndSet(false, true)) {
                        handleTransportClose(ws, capturedSession, statusCode, reason, null, ready);
                    }
                    return CompletableFuture.completedFuture(null);
                }

                @Override
                public void onError(WebSocket ws, Throwable error) {
                    if (closeHandled.compareAndSet(false, true)) {
                        handleTransportClose(ws, capturedSession, null, null, error, ready);
                    }
                }
            };

            // Session state must initialize before the socket goes live: the
            // relay pushes its connected payload immediately after the upgrade,
            // so resetting fields after connect could clobber that handling.
            connectionId = null;
            serverUdpPort.set(0);
            connectReady = ready;

            socket = HttpClient.newHttpClient()
                .newWebSocketBuilder()
                .header("X-Realtime-Token", realtimeToken)
                .buildAsync(uri, listener)
                .join();

            if (session != sessionEpoch.get()) {
                closeSocketQuietly(socket);
                return false;
            }

            webSocket = socket;
            isConnected.set(true);

            emitConnected();
            startHeartbeat(socket, session);

            return true;
        } catch (Exception ex) {
            System.err.println("Connection failed: " + ex.getMessage());
            if (socket != null) {
                closeSocketQuietly(socket);
            }
            return false;
        }
    }

    private static boolean shouldWakeCompatibilityService(String wsUrl) {
        try {
            return "realtime.michitai.com".equalsIgnoreCase(URI.create(wsUrl).getHost());
        } catch (Exception ex) {
            return false;
        }
    }

    private static URI buildWebSocketUri(String wsUrl) {
        String separator = wsUrl.contains("?") ? "&" : "?";
        return URI.create(wsUrl + separator + "client=json");
    }

    /**
     * Binds a UDP endpoint to this session. Call after {@link #connect}; the
     * server accepts one UDP binding per connection. Datagrams are
     * authenticated with the connection id issued on the socket.
     *
     * @param udpPort Override port — pass null to use the udp_port
     *                announced in the server's connected payload.
     * @return True when the server acknowledged the binding.
     */
    public boolean connectUdp(Integer udpPort) {
        if (!isConnected.get() || connectionId == null) return false;
        if (udpBound.get()) return true;

        try {
            URI uri = URI.create(realtimeWebSocketUrl);
            // The WS port is a proxy port for wss:// — UDP needs the
            // service port announced by the server (3000 by default).
            int port = udpPort != null ? udpPort
                : (serverUdpPort.get() > 0 ? serverUdpPort.get() : 3000);

            DatagramSocket socket = new DatagramSocket();
            socket.connect(new InetSocketAddress(uri.getHost(), port));
            long generation = udpGeneration.incrementAndGet();
            udpSocket = socket;

            udpReaderThread = new Thread(() -> udpReadLoop(socket, generation), "realtime-udp-reader");
            udpReaderThread.setDaemon(true);
            udpReaderThread.start();

            // BIND is unreliable — retry once before giving up.
            byte[] bindPacket = UdpWire.encode(UdpWire.TYPE_BIND, connectionId, "{\"v\":1}");
            InetAddress host = InetAddress.getByName(uri.getHost());
            for (int attempt = 0; attempt < 2 && !udpBound.get(); attempt++) {
                socket.send(new DatagramPacket(bindPacket, bindPacket.length, host, port));
                long deadline = System.currentTimeMillis() + 1500;
                while (!udpBound.get() && System.currentTimeMillis() < deadline) {
                    Thread.sleep(25);
                }
            }
            return udpBound.get();
        } catch (Exception ex) {
            System.err.println("UDP connect failed: " + ex.getMessage());
            return false;
        }
    }

    /**
     * Binds a UDP endpoint using the server-announced port.
     */
    public boolean connectUdp() {
        return connectUdp(null);
    }

    /**
     * Sends a message to the specified players via WebSocket.
     *
     * @param target The target players (ALL, HOST, OTHERS, SPECIFIC).
     * @param command The command/type of the message.
     * @param data Optional data payload to send.
     * @param targetIds Specific player IDs if target is SPECIFIC.
     */
    public void send(ERoomTargetPlayer target, String command, Object data, int[] targetIds) {
        WebSocket socket = webSocket;
        if (!isConnected.get() || socket == null) return;

        try {
            SendMessage message = new SendMessage();
            message.setType("send");
            message.setCommand(command);
            message.setData(data);
            message.setTargetIds(targetIds != null ? targetIds : new int[0]);
            message.setTarget(target.name().toLowerCase());

            String json = objectMapper.writeValueAsString(message);
            socket.sendText(json, true);
        } catch (Exception ex) {
            System.err.println("Send error: " + ex.getMessage());
        }
    }

    /**
     * Sends over the bound UDP channel — unordered, unacknowledged,
     * latest-wins via seq. Best for movement/state streams.
     * Falls back to the WebSocket when UDP is not bound.
     */
    public void sendUnreliable(ERoomTargetPlayer target, String command, Object data, int[] targetIds) {
        DatagramSocket socket = udpSocket;
        if (!udpBound.get() || socket == null || connectionId == null) {
            send(target, command, data, targetIds);
            return;
        }

        try {
            SendMessage message = new SendMessage();
            message.setType("send");
            message.setCommand(command);
            message.setData(data);
            message.setSeq(udpSeq.incrementAndGet());
            message.setTargetIds(targetIds != null ? targetIds : new int[0]);
            message.setTarget(target.name().toLowerCase());

            byte[] packet = UdpWire.encode(UdpWire.TYPE_MSG, connectionId,
                objectMapper.writeValueAsString(message));
            socket.send(new DatagramPacket(packet, packet.length));
        } catch (Exception ex) {
            System.err.println("UDP send error: " + ex.getMessage());
        }
    }

    /**
     * Disconnects intentionally and cancels any bounded recovery loop.
     */
    public void disconnect() {
        cancelRecovery();
        sessionEpoch.incrementAndGet();
        dropTransport();
    }

    private void cancelRecovery() {
        recoveryEpoch.incrementAndGet();
        recovering = false;
    }

    private void dropTransport() {
        CompletableFuture<Boolean> ready = connectReady;
        if (ready != null) {
            ready.complete(false);
        }
        connectReady = null;

        udpGeneration.incrementAndGet();
        udpBound.set(false);
        DatagramSocket udp = udpSocket;
        udpSocket = null;
        if (udp != null) {
            try {
                udp.close();
            } catch (Exception ignored) {
                // Transport teardown is best-effort.
            }
        }

        WebSocket socket = webSocket;
        webSocket = null;
        connectionId = null;
        serverUdpPort.set(0);
        isConnected.set(false);
        if (socket != null) {
            closeSocketQuietly(socket);
        }
    }

    private static void closeSocketQuietly(WebSocket socket) {
        try {
            socket.sendClose(WebSocket.NORMAL_CLOSURE, "Client disconnecting");
        } catch (Exception ignored) {
            // Transport teardown is best-effort.
        }
    }

    /**
     * Handles a close/error callback for one socket generation. Listeners for
     * replaced or intentionally closed generations are stale evidence and must
     * never start a competing recovery loop.
     */
    private void handleTransportClose(WebSocket socket, long session, Integer closeCode,
                                      String closeReason, Throwable error,
                                      CompletableFuture<Boolean> ready) {
        if (session != sessionEpoch.get() || webSocket != socket) {
            return;
        }

        boolean established = connectionId != null;
        boolean restoreUdp = udpBound.get() || udpSocket != null;
        int epochBefore = placementEpoch;

        sessionEpoch.incrementAndGet();
        dropTransport();
        if (ready != null) {
            ready.complete(false);
        }

        if (established && recovery != null) {
            startRecovery(closeCode, closeReason, restoreUdp, epochBefore);
        } else if (error != null) {
            emitError("Realtime connection closed: " + error.getMessage(),
                error instanceof Exception ? (Exception) error : new Exception(error));
        }
    }

    private void startRecovery(Integer closeCode, String closeReason, boolean restoreUdp) {
        startRecovery(closeCode, closeReason, restoreUdp, 0);
    }

    private void startRecovery(Integer closeCode, String closeReason, boolean restoreUdp, int epochBefore) {
        if (recovery == null || recovering) {
            return;
        }
        long epoch = recoveryEpoch.incrementAndGet();
        recovering = true;
        Thread thread = new Thread(() -> recoverLoop(epoch, closeCode, closeReason, restoreUdp, epochBefore),
            "realtime-recovery");
        thread.setDaemon(true);
        thread.start();
    }

    private boolean recoveryIsCurrent(long epoch) {
        return epoch == recoveryEpoch.get();
    }

    private void recoverLoop(long epoch, Integer closeCode, String closeReason, boolean restoreUdp) {
        recoverLoop(epoch, closeCode, closeReason, restoreUdp, 0);
    }

    private void recoverLoop(long epoch, Integer closeCode, String closeReason, boolean restoreUdp, int epochBefore) {
        RealtimeRecoveryException lastError = null;
        int attemptsMade = 0;
        try {
            for (int attempt = 1; attempt <= recovery.getMaxAttempts(); attempt++) {
                if (!recoveryIsCurrent(epoch)) {
                    return;
                }

                int delayMs = recoveryDelayMs(attempt, lastError);
                emitReconnecting(attempt, delayMs, lastError);
                if (!sleepInterruptibly(delayMs, epoch)) {
                    return;
                }
                attemptsMade = attempt;

                try {
                    TokenResponse credentials = resumeRecovery(attempt, closeCode, closeReason);
                    if (!recoveryIsCurrent(epoch)) {
                        return;
                    }

                    String serverUrl = realtimeServerUrl(credentials.getRealtimeServer(), null);
                    if (serverUrl != null && !serverUrl.isEmpty()) {
                        realtimeWebSocketUrl = serverUrl;
                    }

                    dropTransport();
                    long session = sessionEpoch.incrementAndGet();
                    boolean connected = connectOnce(credentials.getToken(), realtimeWebSocketUrl, session);
                    if (!recoveryIsCurrent(epoch)) {
                        return;
                    }
                    if (!connected || !isConnected.get()) {
                        throw new RealtimeRecoveryException("Replacement realtime connection failed");
                    }

                    boolean readyOk = waitConnectionReady(session, 2000, epoch);
                    if (!recoveryIsCurrent(epoch)) {
                        return;
                    }
                    if (!readyOk) {
                        sessionEpoch.incrementAndGet();
                        dropTransport();
                        throw new RealtimeRecoveryException("Timed out waiting for realtime session recovery");
                    }

                    if (restoreUdp && recovery.isRebindUdp()) {
                        try {
                            boolean udpRebound = connectUdp();
                            if (!udpRebound) {
                                throw new RealtimeRecoveryException("UDP rebind failed");
                            }
                        } catch (Exception udpError) {
                            if (!recoveryIsCurrent(epoch)) {
                                return;
                            }
                            emitError("UDP rebind failed: " + udpError.getMessage(),
                                udpError instanceof Exception ? (Exception) udpError : new Exception(udpError));
                        }
                    }

                    if (!recoveryIsCurrent(epoch)) {
                        return;
                    }
                    if (!isConnected.get()) {
                        throw new RealtimeRecoveryException("Recovered realtime connection closed");
                    }
                    // An incremented ownership epoch proves the room migrated
                    // while the migration window dropped in-flight traffic.
                    // Even without migration the close itself loses in-flight
                    // messages, so applications must resync authoritative
                    // state after every recovery.
                    int epochAfter = placementEpoch;
                    lastRecoveryMigration = new RealtimeRecoveryMigration(
                        epochBefore > 0 ? epochBefore : null,
                        epochAfter > 0 ? epochAfter : null,
                        epochBefore > 0 && epochAfter > 0 && epochAfter != epochBefore);
                    emitRecovered(credentials, attempt);
                    return;
                } catch (RealtimeRecoveryException ex) {
                    lastError = ex;
                    if (ex.isTerminal()) {
                        break;
                    }
                } catch (Exception ex) {
                    lastError = new RealtimeRecoveryException(ex.getMessage(), ex);
                }
            }

            if (!recoveryIsCurrent(epoch)) {
                return;
            }
            emitRecoveryFailed(lastError != null ? lastError
                : new RealtimeRecoveryException("Realtime recovery failed"), attemptsMade);
        } finally {
            if (recoveryIsCurrent(epoch)) {
                recovering = false;
            }
        }
    }

    /**
     * Sleeps in small increments so recovery cancellation is observed promptly.
     *
     * @return false when the generation was cancelled during the delay.
     */
    private boolean sleepInterruptibly(int delayMs, long epoch) {
        long deadline = System.currentTimeMillis() + delayMs;
        while (System.currentTimeMillis() < deadline) {
            if (!recoveryIsCurrent(epoch)) {
                return false;
            }
            try {
                Thread.sleep(Math.min(25, Math.max(1, deadline - System.currentTimeMillis())));
            } catch (InterruptedException ex) {
                Thread.currentThread().interrupt();
                return false;
            }
        }
        return recoveryIsCurrent(epoch);
    }

    private int recoveryDelayMs(int attempt, RealtimeRecoveryException lastError) {
        if (attempt <= 1) {
            return 0;
        }
        double exponential = recovery.getBaseDelayMs() * Math.pow(2, attempt - 2);
        int delay = (int) Math.min(recovery.getMaxDelayMs(), Math.min(Integer.MAX_VALUE, exponential));
        double retryAfter = lastError != null ? lastError.getRetryAfter() : 0;
        if (retryAfter > 0) {
            int retryAfterMs = (int) Math.ceil(retryAfter * 1000);
            delay = Math.max(delay, Math.min(recovery.getMaxDelayMs(), retryAfterMs));
        }
        return delay;
    }

    private TokenResponse resumeRecovery(int attempt, Integer closeCode, String closeReason)
        throws RealtimeRecoveryException {
        RealtimeRecoveryContext context = new RealtimeRecoveryContext(
            attempt,
            recovery.getPlayerToken(),
            recovery.getResumeToken(),
            closeCode,
            closeReason);

        TokenResponse response;
        try {
            response = recovery.resume(context);
        } catch (Exception ex) {
            throw new RealtimeRecoveryException("Realtime resume failed: " + ex.getMessage(), ex);
        }

        if (response != null && response.isSuccess()
            && response.getToken() != null && !response.getToken().isEmpty()) {
            recovery.adopt(response);
            return response;
        }

        String code;
        String detail;
        int httpStatus;
        double retryAfter;
        if (response == null) {
            code = "invalid_resume_response";
            detail = "Realtime resume did not return a token response";
            httpStatus = 0;
            retryAfter = 0;
        } else {
            code = response.getCode() != null ? response.getCode()
                : (response.isSuccess() ? "invalid_resume_response" : "unknown_resume_error");
            detail = response.getError() != null ? response.getError()
                : "Realtime resume did not return a connect token";
            httpStatus = response.getHttpStatus();
            retryAfter = response.getRetryAfter();
        }

        boolean terminal = "invalid_resume_response".equals(code)
            || "invalid_resume_token".equals(code)
            || "session_revoked".equals(code)
            || "operation_conflict".equals(code)
            || "operation_invalid".equals(code)
            || httpStatus == 400 || httpStatus == 401 || httpStatus == 403
            || httpStatus == 404 || httpStatus == 409;
        throw new RealtimeRecoveryException(
            "Realtime resume failed: " + detail,
            code, httpStatus, retryAfter, terminal);
    }

    /**
     * Waits for the replacement session's realtime connected payload.
     *
     * @return true when the current session generation received its payload.
     */
    private boolean waitConnectionReady(long session, long timeoutMs, long epoch) {
        CompletableFuture<Boolean> ready = connectReady;
        if (ready == null) {
            return false;
        }
        long deadline = System.currentTimeMillis() + timeoutMs;
        while (System.currentTimeMillis() < deadline) {
            if (!recoveryIsCurrent(epoch)) {
                return false;
            }
            if (ready.isDone()) {
                Boolean ok = ready.getNow(false);
                return ok
                    && session == sessionEpoch.get()
                    && isConnected.get()
                    && connectionId != null;
            }
            try {
                Thread.sleep(10);
            } catch (InterruptedException ex) {
                Thread.currentThread().interrupt();
                return false;
            }
        }
        return false;
    }

    private void handleMessage(String message, long session, CompletableFuture<Boolean> ready) {
        try {
            RealtimeMessage realtimeMessage = objectMapper.readValue(message, RealtimeMessage.class);

            if ("connected".equals(realtimeMessage.getType())) {
                handleConnectedPayload(realtimeMessage, session, ready);
            } else if ("receive".equals(realtimeMessage.getType()) && messageListener != null) {
                try {
                    messageListener.onMessage(
                        realtimeMessage.getCommand() != null ? realtimeMessage.getCommand() : "",
                        realtimeMessage.getData() != null ? realtimeMessage.getData() : new Object(),
                        realtimeMessage.getSender()
                    );
                } catch (Exception callbackError) {
                    emitError("Realtime receive callback failed: " + callbackError.getMessage(), callbackError);
                }
            }
        } catch (Exception ex) {
            // Malformed relay payloads are ignored, matching the other SDKs.
        }
    }

    private void handleConnectedPayload(RealtimeMessage realtimeMessage, long session,
                                        CompletableFuture<Boolean> ready) {
        if (session != sessionEpoch.get()) {
            return;
        }
        try {
            JsonNode data = objectMapper.valueToTree(realtimeMessage.getData());
            if (data != null && data.isObject()) {
                JsonNode cid = data.get("connection_id");
                if (cid != null) connectionId = cid.asText();
                JsonNode up = data.get("udp_port");
                if (up != null && up.isNumber()) serverUdpPort.set(up.asInt());
                JsonNode pe = data.get("placement_epoch");
                placementEpoch = pe != null && pe.isNumber() ? pe.asInt() : 0;
                if (ready != null) {
                    ready.complete(true);
                }
            }
        } catch (Exception ignored) {
            // Malformed connected payloads never mark the session ready.
        }
    }

    private void udpReadLoop(DatagramSocket socket, long generation) {
        byte[] buf = new byte[2048];
        while (generation == udpGeneration.get() && socket == udpSocket && !socket.isClosed()) {
            try {
                DatagramPacket packet = new DatagramPacket(buf, buf.length);
                socket.receive(packet);
                if (generation != udpGeneration.get() || socket != udpSocket) break;

                String[] connIdOut = new String[1];
                byte type = UdpWire.decodeType(packet.getData(), packet.getLength(), connIdOut);
                String currentConnectionId = connectionId;
                if (type == 0 || currentConnectionId == null || !currentConnectionId.equals(connIdOut[0])) continue;

                String json = UdpWire.decodeBody(packet.getData(), packet.getLength());

                switch (type) {
                    case UdpWire.TYPE_BIND_ACK: {
                        JsonNode ack = objectMapper.readTree(json);
                        if (ack.has("ok") && ack.get("ok").asBoolean()
                            && generation == udpGeneration.get() && socket == udpSocket) {
                            udpBound.set(true);
                        }
                        break;
                    }
                    case UdpWire.TYPE_MSG: {
                        RealtimeMessage msg = objectMapper.readValue(json, RealtimeMessage.class);
                        if ("receive".equals(msg.getType()) && messageListener != null) {
                            messageListener.onMessage(
                                msg.getCommand() != null ? msg.getCommand() : "",
                                msg.getData() != null ? msg.getData() : new Object(),
                                msg.getSender()
                            );
                        }
                        break;
                    }
                    case UdpWire.TYPE_PONG: {
                        JsonNode pong = objectMapper.readTree(json);
                        JsonNode t = pong.get("t");
                        if (t != null && t.isNumber()) {
                            lastUdpRttMs = Math.max(0, (int) (System.currentTimeMillis() - t.asLong()));
                        }
                        break;
                    }
                    default:
                        break;
                }
            } catch (Exception ex) {
                if (socket.isClosed() || socket != udpSocket) break;
            }
        }
    }

    private void startHeartbeat(WebSocket socket, long session) {
        Thread thread = new Thread(() -> {
            while (session == sessionEpoch.get() && webSocket == socket && isConnected.get()) {
                try {
                    TimeUnit.SECONDS.sleep(20);

                    if (session == sessionEpoch.get() && webSocket == socket && isConnected.get()) {
                        sendHeartbeat(socket);
                    }
                } catch (InterruptedException e) {
                    break;
                } catch (Exception ex) {
                    System.err.println("Heartbeat error: " + ex.getMessage());
                }
            }
        }, "realtime-heartbeat");
        thread.setDaemon(true);
        thread.start();
    }

    private void sendHeartbeat(WebSocket socket) {
        try {
            HeartbeatMessage message = new HeartbeatMessage();
            message.setType("heartbeat");

            String json = objectMapper.writeValueAsString(message);
            socket.sendText(json, true);

            // Keep the NAT mapping warm on the UDP channel too.
            DatagramSocket udp = udpSocket;
            if (udpBound.get() && udp != null && connectionId != null) {
                byte[] ping = UdpWire.encode(UdpWire.TYPE_PING, connectionId,
                    "{\"t\":" + System.currentTimeMillis() + "}");
                udp.send(new DatagramPacket(ping, ping.length));
            }
        } catch (Exception ex) {
            System.err.println("Send heartbeat error: " + ex.getMessage());
        }
    }

    private void emitConnected() {
        ConnectionListener listener = connectionListener;
        if (listener != null) {
            try {
                listener.onConnected();
            } catch (Exception ignored) {
                // Application callbacks must not break the transport.
            }
        }
    }

    private void emitReconnecting(int attempt, int delayMs, RealtimeRecoveryException error) {
        RecoveryListener listener = recoveryListener;
        if (listener != null) {
            try {
                listener.onReconnecting(attempt, delayMs, error);
            } catch (Exception ignored) {
                // Application callbacks must not break the transport.
            }
        }
    }

    private void emitRecovered(TokenResponse credentials, int attempt) {
        RecoveryListener listener = recoveryListener;
        if (listener != null) {
            try {
                listener.onRecovered(credentials, attempt);
            } catch (Exception ignored) {
                // Application callbacks must not break the transport.
            }
        }
    }

    private void emitRecoveryFailed(RealtimeRecoveryException error, int attempts) {
        RecoveryListener listener = recoveryListener;
        if (listener != null) {
            try {
                listener.onRecoveryFailed(error, attempts);
            } catch (Exception ignored) {
                // Application callbacks must not break the transport.
            }
        }
    }

    private void emitError(String message, Exception error) {
        ErrorListener listener = errorListener;
        if (listener != null) {
            try {
                listener.onError(message, error);
            } catch (Exception ignored) {
                // Application callbacks must not break the transport.
            }
        }
    }

    /**
     * Inner class for send messages.
     */
    private static class SendMessage {
        private String type;
        private String command;
        private Object data;
        private long seq;
        private int[] targetIds;
        private String target;

        public String getType() { return type; }
        public void setType(String type) { this.type = type; }
        public String getCommand() { return command; }
        public void setCommand(String command) { this.command = command; }
        public Object getData() { return data; }
        public void setData(Object data) { this.data = data; }
        public long getSeq() { return seq; }
        public void setSeq(long seq) { this.seq = seq; }
        public int[] getTargetIds() { return targetIds; }
        public void setTargetIds(int[] targetIds) { this.targetIds = targetIds; }
        public String getTarget() { return target; }
        public void setTarget(String target) { this.target = target; }
    }

    /**
     * Inner class for heartbeat messages.
     */
    private static class HeartbeatMessage {
        private String type;

        public String getType() { return type; }
        public void setType(String type) { this.type = type; }
    }

    /** True while the WebSocket transport is open. */
    public boolean isConnected() {
        return isConnected.get();
    }

    /**
     * MUR1 datagram codec — [4B magic][1B type][16B connection id][JSON].
     * Shared layout with realtime/src/protocol.js.
     */
    static final class UdpWire {
        static final int HEADER_SIZE = 21;
        static final byte TYPE_BIND = 1;
        static final byte TYPE_BIND_ACK = 2;
        static final byte TYPE_MSG = 3;
        static final byte TYPE_PING = 4;
        static final byte TYPE_PONG = 5;

        private UdpWire() {}

        static byte[] encode(byte type, String connectionId, String jsonBody) {
            UUID uuid = UUID.fromString(connectionId);
            byte[] body = jsonBody == null ? new byte[0] : jsonBody.getBytes(StandardCharsets.UTF_8);
            ByteBuffer buf = ByteBuffer.allocate(HEADER_SIZE + body.length);
            buf.putInt(0x4D555231); // 'MUR1'
            buf.put(type);
            buf.putLong(uuid.getMostSignificantBits());
            buf.putLong(uuid.getLeastSignificantBits());
            buf.put(body);
            return buf.array();
        }

        /** Returns the packet type (0 = not ours) and writes the connection id to out[0]. */
        static byte decodeType(byte[] datagram, int length, String[] out) {
            if (datagram == null || length < HEADER_SIZE) return 0;
            ByteBuffer buf = ByteBuffer.wrap(datagram, 0, length);
            if (buf.getInt() != 0x4D555231) return 0;
            byte type = buf.get();
            long hi = buf.getLong();
            long lo = buf.getLong();
            if (out != null && out.length > 0) {
                out[0] = new UUID(hi, lo).toString();
            }
            return type;
        }

        static String decodeBody(byte[] datagram, int length) {
            if (length <= HEADER_SIZE) return null;
            return new String(datagram, HEADER_SIZE, length - HEADER_SIZE, StandardCharsets.UTF_8);
        }
    }
}
