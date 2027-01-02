# Offline Orchard · MICHITAI.MNS Android preview

This internal preview uses the central MNS v1 sandbox. A game account, player login and game SDK are unnecessary. The offline game works with a blank public app ID. Network access is optional. Do not enable production delivery.

## Import

1. Check the Standard ZIP checksum against the locked mns-unity catalog entry. Extract into a new Assets/MNS directory, retaining metadata. The Runtime assembly uses Unity JSON and System.Net.Http. Android adds JNI, an Android library and Firebase Messaging. The sample uses IMGUI. Remove Android and Samples together for a REST-only import.
2. Open a blank Unity 6 project with Android support, Android SDK 36 and minimum API 26 or newer. Use Google Maven, Maven Central and AndroidX. Keep the supplied Android library manifest and consumer rules. The library owns the default Firebase messaging service. Do not install a competing service. It disables automatic FCM initialization and analytics for this standalone sample.
3. Add OfflineOrchard to an empty GameObject, save the scene and include it in the build. Enter Play, pick apples, and simulate offline. The editor runs local gameplay. The separate editor harness drives the transport with fixtures.
4. For an authorized device test only, use a dedicated sandbox Firebase Android app matching the package and MNS assignment. Configure the launcher with the Google Services Gradle plugin and that app's client configuration. Verify the merged manifest, including POST_NOTIFICATIONS, the non-exported MnsService and disabled auto-init. Supply only the corresponding public mns_app_ identifier in the inspector. Provider authorization and sends stay on central. Never paste service-account material or backend keys into Unity.
5. Tap Allow notifications. If disabled in OS settings, enable them there and opt in again. Enable Reward reminders separately. Reconnect and wait for Synced before a separately authorized test. Change the test token through the provider lifecycle, then withdraw offline, restart and reconnect. Verify a 204 and suppression on central. Local withdrawal immediately gates callbacks. The server can still deliver until sync, and Android may present background notifications independently.

## Integration contract

Create one AndroidBridge on the main thread. Call Ask from a user gesture, Tick(online) and await Client.SyncAsync(online) periodically even while deletion is pending. Dispose after outstanding work. The bridge uses Android Keystore AES-GCM and a per-app atomic file excluded from backup. Storage errors stop sync. The server credential, proof and endpoint must never enter logs, URLs, PlayerPrefs or analytics. The provider fetch is bounded and renewed on startup. Foreground events use a single in-memory slot per kind. A lost proof needs another enrollment after expiry. Notification taps use the current activity intent. Verify cold and warm intent forwarding on the chosen launcher.

Use Client.Changed for status and Received for foreground reward notices. OrchardOpened is navigation only. The exact HTTPS route https://api.michitai.com/orchard selects a local screen. No browser launch, reward grant, automatic telemetry or arbitrary URL handling. Other categories and native platforms require separate integrations.

## REST fallback

For a custom transport, use HTTPS at https://api.michitai.com/api/module/mns/v1/devices/ with JSON, no cookies and no redirects. Use the public app header X-MNS-App for both enrollment calls.

- POST register with an opaque persistent installation_id, platform android, os_permission granted and the current push_token. Wait for 202 pending and proof_dispatched. Match device_id and challenge_id to the data-only enrollment_proof message. POST confirm with installation_id, challenge_id and proof_code within five minutes. Store the one-time installation_token securely after 200 active.
- Use only X-MNS-Installation with that credential for subsequent operations. POST register with provider fcm, environment sandbox and the replacement push_token. PUT preferences with {"categories":{"rewards":false}} to opt out of rewards. DELETE me erases the installation on 204. Unconfirmed registrations have no self-delete credential and must expire server-side.
- Keep only the latest desired settings. Sync makes one request at a time with a 12-second timeout. Transient failures back off for 2, 4, 8 and 16 seconds with longer numeric Retry-After honored. Retry manually after the fifth failure. A lost confirmation or lost secure store requires operator reconciliation. Do not substitute a new installation or infer erasure from a 401. No live transport, device display, background processing or support window is certified by this preview.
