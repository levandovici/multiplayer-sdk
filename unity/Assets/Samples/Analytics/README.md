# Synthetic desktop session

Import the SDK into Assets and open Analytics.unity. Set Home Api to the trusted game home returned by discovery. Use HTTPS outside loopback. The Inspector checks the URL format. Verify the host yourself before entering credentials.

Use a test environment with analytics enabled and an existing synthetic player. In Play mode enter the public game key and the test player token. Never paste a private developer key. Confirm gameplay permission and choose **Send one session start**. The sample signs in and checks the home capability before collecting. Each click starts a separate synthetic session and can spend tokens. There is no automatic collection or retry.

For integration, call `client.Analytics.InitializeAsync(playerToken, permission, ct)` after sign-in. Pass explicit gameplay permission. An unavailable feature returns false. Call `TrackSessionStart()` once for a desktop session, then await `FlushAsync(ct)` independently of gameplay. Only a valid 202 removes an acknowledged batch. Check the result before attempting another flush. For a budget denial honor `RetryAfter` in seconds. An uncertain delivery keeps the same payload for retry and a validated replay can spend tokens. Invalid or expired batches are discarded. On `RefreshHome`, repeat trusted discovery and sign-in.

Use the Unity main thread. Pause and resume preserve the current identity's queue. Call `Shutdown()` immediately on sign-out, permission withdrawal, account change or teardown. It cancels active work and forgets queued data. Nothing is saved to disk. When injecting an HttpClient, disable automatic redirects.
