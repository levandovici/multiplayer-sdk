package com.michitai.mns;

import android.app.Activity;
import android.app.NotificationManager;
import android.content.Context;
import android.content.Intent;
import android.os.Build;
import android.security.keystore.KeyGenParameterSpec;
import android.security.keystore.KeyProperties;
import android.util.AtomicFile;
import com.google.firebase.messaging.FirebaseMessaging;
import com.google.firebase.messaging.FirebaseMessagingService;
import com.google.firebase.messaging.RemoteMessage;
import java.io.File;
import java.io.FileOutputStream;
import java.nio.charset.StandardCharsets;
import java.security.KeyStore;
import java.util.Map;
import javax.crypto.Cipher;
import javax.crypto.KeyGenerator;
import javax.crypto.SecretKey;
import javax.crypto.spec.GCMParameterSpec;
import org.json.JSONObject;

public final class MnsService extends FirebaseMessagingService {
    private static String token, proof, message;
    private static boolean fetching;
    private static int epoch;

    private static SecretKey key(String alias) throws Exception {
        KeyStore keys = KeyStore.getInstance("AndroidKeyStore");
        keys.load(null);
        if (keys.containsAlias(alias)) return (SecretKey) keys.getKey(alias, null);
        KeyGenerator generator = KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, "AndroidKeyStore");
        generator.init(new KeyGenParameterSpec.Builder(alias,
            KeyProperties.PURPOSE_ENCRYPT | KeyProperties.PURPOSE_DECRYPT)
            .setBlockModes(KeyProperties.BLOCK_MODE_GCM)
            .setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE).build());
        return generator.generateKey();
    }

    // Atomic, per-app, excluded from Android Backup. Never fall back to cleartext.
    public static synchronized String vault(Activity activity, String app, String value) throws Exception {
        AtomicFile file = new AtomicFile(new File(activity.getNoBackupFilesDir(), app));
        Cipher cipher = Cipher.getInstance("AES/GCM/NoPadding");
        if (value.isEmpty()) {
            if (!file.getBaseFile().exists()) return "";
            byte[] data = file.readFully();
            cipher.init(Cipher.DECRYPT_MODE, key(app), new GCMParameterSpec(128, data, 0, 12));
            return new String(cipher.doFinal(data, 12, data.length - 12), StandardCharsets.UTF_8);
        }
        cipher.init(Cipher.ENCRYPT_MODE, key(app));
        byte[] encrypted = cipher.doFinal(value.getBytes(StandardCharsets.UTF_8));
        FileOutputStream stream = file.startWrite();
        try {
            stream.write(cipher.getIV());
            stream.write(encrypted);
            file.finishWrite(stream);
        } catch (Exception error) {
            file.failWrite(stream);
            throw error;
        }
        return "";
    }

    public static boolean allowed(Activity activity) {
        return ((NotificationManager)activity.getSystemService(Context.NOTIFICATION_SERVICE))
            .areNotificationsEnabled();
    }

    public static void request(Activity activity) {
        if (Build.VERSION.SDK_INT >= 33)
            activity.runOnUiThread(() -> activity.requestPermissions(
                new String[]{"android.permission.POST_NOTIFICATIONS"}, 717));
    }

    public static synchronized void fetch() {
        if (fetching) return;
        FirebaseMessaging firebase = FirebaseMessaging.getInstance();
        int current = epoch;
        fetching = true;
        firebase.getToken().addOnCompleteListener(task -> {
            synchronized (MnsService.class) {
                if (current != epoch) return;
                fetching = false;
                if (task.isSuccessful()) token = task.getResult();
            }
        });
    }

    public static synchronized void clear() {
        epoch++;
        fetching = false;
        token = proof = message = null;
    }

    @Override public void onNewToken(String value) {
        synchronized (MnsService.class) { token = value; }
    }

    @Override public void onMessageReceived(RemoteMessage remote) {
        Map<String, String> data = remote.getData();
        synchronized (MnsService.class) {
            JSONObject fields = new JSONObject(data);
            fields.remove("token");
            fields.remove("opened");
            String json = fields.toString();
            if ("enrollment_proof".equals(data.get("mns_type"))) proof = json;
            else message = json;
        }
    }

    public static synchronized String poll(Activity activity) throws Exception {
        String result;
        if (token != null) {
            result = new JSONObject().put("token", token).toString();
            token = null;
        } else if (proof != null) {
            result = proof;
            proof = null;
        } else if (message != null) {
            result = message;
            message = null;
        } else {
            Intent intent = activity.getIntent();
            if (intent == null || !intent.hasExtra("mns_deep_link")) return "";
            result = new JSONObject().put("opened", true)
                .put("mns_category", intent.getStringExtra("mns_category"))
                .put("mns_deep_link", intent.getStringExtra("mns_deep_link")).toString();
            intent.removeExtra("mns_deep_link");
        }
        return result;
    }
}
