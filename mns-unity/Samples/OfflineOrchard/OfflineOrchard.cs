using System;
using MICHITAI.MNS;
using MICHITAI.MNS.Android;
using UnityEngine;

public sealed class OfflineOrchard : MonoBehaviour
{
    public string publicAppId;
    public bool simulateOffline;
    public int Apples { get; private set; }
    public void Harvest() => Apples++;

    AndroidBridge bridge;
    MnsClient client;
    string notice = "Local play";
    float next;
    bool pumping;

    void Start()
    {
        if (Application.platform != RuntimePlatform.Android || string.IsNullOrEmpty(publicAppId)) return;
        try
        {
            bridge = new AndroidBridge(publicAppId);
            Connect(bridge.Client);
        }
        catch (Exception) { notice = "Notifications unavailable"; }
    }

    public void Connect(MnsClient value)
    {
        client = value;
        client.Received += category => notice = "Reward reminder received";
        client.OrchardOpened += () => notice = "Welcome back to the orchard";
    }

    async void Update()
    {
        if (client == null || pumping || Time.realtimeSinceStartup < next) return;
        next = Time.realtimeSinceStartup + 0.5f;
        pumping = true;
        try
        {
            bool online = !simulateOffline && Application.internetReachability != NetworkReachability.NotReachable;
            bridge?.Tick(online);
            await client.SyncAsync(online);
        }
        catch (Exception) { notice = "Notifications unavailable"; client = null; }
        finally { pumping = false; }
    }

    void OnGUI()
    {
        var matrix = GUI.matrix;
        float scale = Mathf.Min(Screen.width / 360f, Screen.height / 500f);
        GUI.matrix = Matrix4x4.Scale(new Vector3(scale, scale, 1));
        GUILayout.BeginArea(new Rect(20, 20, 320, 460), GUI.skin.box);
        GUILayout.Label("Offline Orchard   /   " + Apples + " apples");
        if (GUILayout.Button("Pick an apple", GUILayout.Height(56))) Harvest();
        GUILayout.Label(notice);
        simulateOffline = GUILayout.Toggle(simulateOffline, "Simulate offline");
        if (bridge != null && client != null)
        {
            GUILayout.Label(client.Status);
            try
            {
                if (client.Enabled)
                {
                    client.SetRewards(GUILayout.Toggle(client.Rewards, "Reward reminders"));
                    if (GUILayout.Button("Withdraw and delete")) bridge.Withdraw();
                }
                else if (!client.DeletionPending)
                {
                    GUILayout.Label("Optional reminders. If permission was denied, check Android notification settings.");
                    if (GUILayout.Button("Allow notifications")) bridge.Ask();
                }
                if (GUILayout.Button("Retry sync")) client.Retry();
            }
            catch (Exception) { notice = "Notifications unavailable"; client = null; }
        }
        GUILayout.EndArea();
        GUI.matrix = matrix;
    }

    void OnDestroy() => bridge?.Dispose();
}
