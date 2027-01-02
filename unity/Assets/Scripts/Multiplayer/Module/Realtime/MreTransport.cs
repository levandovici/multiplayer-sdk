using System;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using UnityEngine;

namespace Michitai.Multiplayer.Module.Realtime
{
    public enum RoomSendMode { Reliable = 1, Sequenced = 2 }
    public enum MreProfile { Quic, TcpTls }
    public enum TransportError { Unsupported, Rejected, Connection, StateLost, Overflow, Protocol }
    public sealed class TransportException : Exception
    {
        public TransportError Code { get; }
        internal TransportException(TransportError code) : base(code.ToString()) { Code = code; }
    }

    public interface IRoomTransport : IDisposable
    {
        event Action<bool> RoomConnected;
        event Action<TransportError> Failed;
        event Action<ulong, RoomSendMode, uint, uint, byte[]> PlayerMessage;
        Task ConnectAsync(string ticket, CancellationToken cancellation = default);
        Task ResumeAsync(string freshTicket, CancellationToken cancellation = default);
        void Suspend();
        void Pump();
        bool Send(RoomSendMode mode, uint tick, byte[] payload);
        (long sent, long received, uint cursor, double rttMs) Stats { get; }
    }

    /// <summary>One private room and epoch. Construct and pump on Unity's main thread.</summary>
    public sealed class MreTransport : IRoomTransport
    {
        private const string Library = "michitai_mre";
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)] private static extern int MreVersion();
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)] private static extern int MreTCPVersion();
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)] private static extern ulong MreStart([MarshalAs(UnmanagedType.LPUTF8Str)] string config);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)] private static extern int MrePoll(ulong handle, [Out] byte[] buffer, int capacity);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)] private static extern int MreSend(ulong handle, int mode, uint seq, uint tick, byte[] data, int length);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)] private static extern void MreClose(ulong handle);

        [Serializable] private sealed class Config
        {
            public string Address, Room, Server, RootPEM, Ticket, Profile;
            public uint Epoch, Cursor;
        }
        [Serializable] private sealed class Packet
        {
            public string Kind, Reason, Data;
            public ulong Sender;
            public long RTTMicros;
            public uint Sequence, Tick;
        }

        public static bool Available
        {
            get
            {
#if UNITY_EDITOR_WIN || UNITY_STANDALONE_WIN
                try { return IntPtr.Size == 8 && MreVersion() == 1; }
                catch (Exception e) when (e is DllNotFoundException || e is EntryPointNotFoundException || e is BadImageFormatException) { }
#endif
                return false;
            }
        }

        public static bool TcpAvailable
        {
            get
            {
                try { return Available && MreTCPVersion() == 1; }
                catch (EntryPointNotFoundException) { return false; }
            }
        }

        // Decide before creation only. Never switch an admitted room to the relay.
        public static bool UseForNewMatch(bool optIn, GameCapabilities home, string region)
            => optIn && home != null && home.SupportsPrivateMre(region) && Available;

        private readonly int owner = Thread.CurrentThread.ManagedThreadId;
        private readonly Config config;
        private readonly byte[] buffer = new byte[8192];
        private TaskCompletionSource<bool> pending;
        private CancellationToken token;
        private ulong handle;
        private bool disposed, admitted, lost;
        private uint sequence;
        private byte[] unresolved;
        private uint unresolvedTick;
        public bool CommandPending => unresolved != null;
        internal bool Admitted => admitted;
        public MreProfile Profile { get; }
        private long sent, received;
        private double rttMs;
        public (long sent, long received, uint cursor, double rttMs) Stats => (sent, received, config.Cursor, rttMs);
        public event Action<bool> RoomConnected;
        public event Action<TransportError> Failed;
        public event Action<ulong, RoomSendMode, uint, uint, byte[]> PlayerMessage;

        public MreTransport(string address, string room, string server, uint epoch, string trustedRootPem = null)
            : this(address, room, server, epoch, MreProfile.Quic, trustedRootPem) { }

        public MreTransport(string address, string room, string server, uint epoch, MreProfile profile, string trustedRootPem = null)
        {
            if (profile != MreProfile.Quic && profile != MreProfile.TcpTls) throw new ArgumentOutOfRangeException(nameof(profile));
            Profile = profile;
            if (string.IsNullOrWhiteSpace(address) || string.IsNullOrWhiteSpace(room)
                || string.IsNullOrWhiteSpace(server) || epoch == 0) throw new ArgumentException("Invalid placement");
            config = new Config { Address = address, Room = room, Server = server, Epoch = epoch, RootPEM = trustedRootPem };
            config.Profile = profile == MreProfile.TcpTls ? "tcp_tls" : "quic";
            Application.quitting += Dispose;
#if UNITY_EDITOR
            UnityEditor.AssemblyReloadEvents.beforeAssemblyReload += Dispose;
#endif
        }

        private void Check()
        {
            if (owner != Thread.CurrentThread.ManagedThreadId) throw new InvalidOperationException("Unity main thread required");
            if (disposed) throw new ObjectDisposedException(nameof(MreTransport));
        }

        public Task ConnectAsync(string ticket, CancellationToken cancellation = default)
            => Begin(false, ticket, cancellation);
        public Task ResumeAsync(string freshTicket, CancellationToken cancellation = default)
            => Begin(true, freshTicket, cancellation);

        private Task Begin(bool resume, string ticket, CancellationToken cancellation)
        {
            Check();
            if (handle != 0 || resume != admitted || lost) throw new InvalidOperationException("Invalid room state");
            if (string.IsNullOrWhiteSpace(ticket)) throw new ArgumentException(nameof(ticket));
            if (cancellation.IsCancellationRequested) return Task.FromCanceled(cancellation);
            if (!Available || (Profile == MreProfile.TcpTls && !TcpAvailable))
                return Task.FromException(new TransportException(TransportError.Unsupported));
            config.Ticket = ticket;
            try { handle = MreStart(JsonUtility.ToJson(config)); }
            finally { config.Ticket = null; }
            if (handle == 0) return Task.FromException(new TransportException(TransportError.Protocol));
            token = cancellation;
            pending = new TaskCompletionSource<bool>(TaskCreationOptions.RunContinuationsAsynchronously);
            return pending.Task;
        }

        public bool Send(RoomSendMode mode, uint tick, byte[] payload)
        {
            Check();
            if (mode != RoomSendMode.Reliable && mode != RoomSendMode.Sequenced) throw new ArgumentOutOfRangeException(nameof(mode));
            if (payload == null || payload.Length > 1024) throw new ArgumentException(nameof(payload));
            if (Profile == MreProfile.TcpTls && (mode != RoomSendMode.Reliable || CommandPending)) return false;
            if (handle == 0 || pending != null || MreSend(handle, (int)mode, sequence + 1, tick, payload, payload.Length) == 0) return false;
            sequence++;
            if (Profile == MreProfile.TcpTls)
            {
                unresolved = (byte[])payload.Clone();
                unresolvedTick = tick;
            }
            sent++;
            return true;
        }

        public void Pump()
        {
            Check();
            ulong current = handle;
            for (int i = 0; i < 64 && current != 0 && current == handle && !disposed; i++)
            {
                if (pending != null && token.IsCancellationRequested) { Suspend(); return; }
                int size = MrePoll(handle, buffer, buffer.Length);
                if (size == 0) return;
                if (size < 0) { Stop(TransportError.Protocol); return; }
                var p = JsonUtility.FromJson<Packet>(Encoding.UTF8.GetString(buffer, 0, size));
                if (p.RTTMicros > 0) rttMs = p.RTTMicros / 1000.0;
                switch (p.Kind)
                {
                    case "connected":
                        if (CommandPending && MreSend(handle, 1, sequence, unresolvedTick, unresolved, unresolved.Length) == 0)
                        { Stop(TransportError.Overflow); return; }
                        admitted = true;
                        var completion = pending;
                        pending = null;
                        completion.SetResult(true);
                        RoomConnected?.Invoke(true);
                        break;
                    case "command_ack":
                        if (!CommandPending || p.Sequence != sequence) { Stop(TransportError.Protocol); return; }
                        unresolved = null;
                        break;
                    case "input":
                    case "reliable":
                        bool reliable = p.Kind == "reliable";
                        if (reliable && p.Sequence != unchecked(config.Cursor + 1)) { Stop(TransportError.StateLost); return; }
                        received++;
                        try
                        {
                            PlayerMessage?.Invoke(p.Sender, reliable ? RoomSendMode.Reliable : RoomSendMode.Sequenced,
                                p.Sequence, p.Tick, Convert.FromBase64String(p.Data ?? ""));
                        }
                        catch { Suspend(); throw; }
                        if (reliable)
                        {
                            config.Cursor = p.Sequence;
                            if (current == handle && MreSend(handle, 0, p.Sequence, 0, Array.Empty<byte>(), 0) == 0)
                                Stop(TransportError.Overflow);
                        }
                        break;
                    default:
                        Stop(p.Reason switch {
                            "state_lost" or "session_lost" => TransportError.StateLost,
                            "overflow" => TransportError.Overflow,
                            "protocol" => TransportError.Protocol,
                            "datagrams_unsupported" => TransportError.Unsupported,
                            "connection" or "dial" or "send" or "handshake" => TransportError.Connection,
                            _ => TransportError.Rejected
                        });
                        return;
                }
            }
        }

        private void Stop(TransportError? error)
        {
            if (handle == 0) return;
            MreClose(handle);
            handle = 0;
            var completion = pending;
            pending = null;
            if (error == TransportError.StateLost) lost = true;
            if (error.HasValue) completion?.TrySetException(new TransportException(error.Value));
            else completion?.TrySetCanceled();
            if (completion == null) RoomConnected?.Invoke(false);
            if (error.HasValue) Failed?.Invoke(error.Value);
        }

        public void Suspend() { Check(); Stop(null); }
        public void Dispose()
        {
            if (disposed) return;
            Check();
            disposed = true;
            Application.quitting -= Dispose;
#if UNITY_EDITOR
            UnityEditor.AssemblyReloadEvents.beforeAssemblyReload -= Dispose;
#endif
            Stop(null);
        }
    }
}
