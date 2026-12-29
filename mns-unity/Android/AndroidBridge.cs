using System;
using UnityEngine;

namespace MICHITAI.MNS.Android
{
    // One instance for the default Firebase app. Call Tick from the Unity main thread.
    public sealed class AndroidBridge : IVault, IDisposable
    {
        readonly AndroidJavaClass service;
        readonly AndroidJavaObject activity;
        public MnsClient Client { get; }
        bool requested, fetched;
        int attempts;
        float nextFetch;

#pragma warning disable CS0649
        [Serializable] sealed class Packet
        {
            public string token, mns_type, challenge_id, device_id, proof_code, mns_category, mns_deep_link;
            public bool opened;
        }
#pragma warning restore CS0649

        public AndroidBridge(string publicAppId)
        {
            if (Application.platform != RuntimePlatform.Android) throw new PlatformNotSupportedException();
            using var player = new AndroidJavaClass("com.unity3d.player.UnityPlayer");
            activity = player.GetStatic<AndroidJavaObject>("currentActivity");
            service = new AndroidJavaClass("com.michitai.mns.MnsService");
            Client = new MnsClient(publicAppId, this);
        }

        string IVault.Read(string app) => service.CallStatic<string>("vault", activity, app, "");
        void IVault.Write(string app, string json) => service.CallStatic<string>("vault", activity, app, json);

        public void Ask()
        {
            if (Client.DeletionPending) return;
            requested = true;
            attempts = 0;
            nextFetch = 0;
            if (!Allowed) service.CallStatic("request", activity);
        }

        public bool Allowed => service.CallStatic<bool>("allowed", activity);

        public void Withdraw()
        {
            requested = fetched = false;
            Client.Withdraw();
            service.CallStatic("clear");
        }

        public void Tick(bool online)
        {
            if (!Allowed)
            {
                if (Client.Enabled) Withdraw();
                return;
            }
            if (requested)
            {
                requested = false;
                Client.GrantPermission();
            }
            if (!Client.Enabled) return;
            if (online && !fetched && attempts < 5 && Time.realtimeSinceStartup >= nextFetch)
            {
                nextFetch = Time.realtimeSinceStartup + (1 << ++attempts);
                service.CallStatic("fetch");
            }

            var json = service.CallStatic<string>("poll", activity);
            if (string.IsNullOrEmpty(json)) return;
            var packet = JsonUtility.FromJson<Packet>(json);
            if (!string.IsNullOrEmpty(packet.token))
            {
                fetched = true;
                Client.TokenChanged(packet.token);
            }
            else if (packet.mns_type == "enrollment_proof")
                Client.ReceiveProof(packet.device_id, packet.challenge_id, packet.proof_code);
            else Client.Message(packet.mns_category, packet.mns_deep_link, packet.opened);
        }

        public void Dispose()
        {
            Client.Dispose();
            service.Dispose();
            activity.Dispose();
        }
    }
}
