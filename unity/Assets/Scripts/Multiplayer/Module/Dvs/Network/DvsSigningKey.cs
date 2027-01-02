using System;
using System.ComponentModel;
using System.IO;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using Chaos.NaCl;

namespace Michitai.Multiplayer.Module.Dvs
{
    public sealed class DvsSigningKey : IDvsSigner, IDisposable
    {
        readonly byte[] publicKey;
        byte[] secret;

        DvsSigningKey(byte[] seed)
        {
            try
            {
                if (seed.Length != 32) throw new InvalidDataException("Invalid verifier key.");
                Ed25519.KeyPairFromSeed(out publicKey, out secret, seed);
            }
            finally { Array.Clear(seed, 0, seed.Length); }
        }

        public byte[] GetPublicKey() => (byte[])publicKey.Clone();
        public byte[] Sign(byte[] payload) => Ed25519.Sign(payload, secret ?? throw new ObjectDisposedException(nameof(DvsSigningKey)));

        public void Dispose()
        {
            if (secret == null) return;
            Array.Clear(secret, 0, secret.Length);
            secret = null;
        }

        /// <summary>Open a current-user DPAPI key. Use a stable scope unique to the service, game and player.</summary>
        public static DvsSigningKey OpenWindows(string directory, string scope)
        {
#if UNITY_EDITOR_WIN || UNITY_STANDALONE_WIN
            if (string.IsNullOrEmpty(scope)) throw new ArgumentException("Missing verifier key scope.");
            Directory.CreateDirectory(directory);
            string file = Path.Combine(directory, DvsProtocol.Hex(DvsProtocol.Hash(Encoding.UTF8.GetBytes(scope))) + ".key");
            if (!File.Exists(file))
            {
                byte[] seed = new byte[32];
                string tmp = file + "." + Guid.NewGuid().ToString("N");
                try
                {
                    using (var rng = RandomNumberGenerator.Create()) rng.GetBytes(seed);
                    File.WriteAllBytes(tmp, Transform(seed, true));
                    try { File.Move(tmp, file); }
                    catch (IOException) when (File.Exists(file)) { /* Another opener published the key. */ }
                }
                finally
                {
                    Array.Clear(seed, 0, seed.Length);
                    File.Delete(tmp);
                }
            }
            return new DvsSigningKey(Transform(File.ReadAllBytes(file), false));
#else
            throw new PlatformNotSupportedException("Supply an IDvsSigner backed by this platform's key store.");
#endif
        }

#if UNITY_EDITOR_WIN || UNITY_STANDALONE_WIN
        [StructLayout(LayoutKind.Sequential)]
        struct Blob { public int size; public IntPtr data; }

        [DllImport("crypt32.dll", SetLastError = true)]
        static extern bool CryptProtectData(ref Blob input, IntPtr description, IntPtr entropy, IntPtr reserved,
            IntPtr prompt, int flags, out Blob output);
        [DllImport("crypt32.dll", SetLastError = true)]
        static extern bool CryptUnprotectData(ref Blob input, IntPtr description, IntPtr entropy, IntPtr reserved,
            IntPtr prompt, int flags, out Blob output);
        [DllImport("kernel32.dll")]
        static extern IntPtr LocalFree(IntPtr memory);

        static byte[] Transform(byte[] input, bool protect)
        {
            var pin = GCHandle.Alloc(input, GCHandleType.Pinned);
            var output = new Blob();
            try
            {
                var source = new Blob { size = input.Length, data = pin.AddrOfPinnedObject() };
                var zero = IntPtr.Zero;
                bool ok = protect ? CryptProtectData(ref source, zero, zero, zero, zero, 1, out output)
                                  : CryptUnprotectData(ref source, zero, zero, zero, zero, 1, out output);
                if (!ok) throw new Win32Exception(Marshal.GetLastWin32Error());
                var bytes = new byte[output.size];
                Marshal.Copy(output.data, bytes, 0, bytes.Length);
                return bytes;
            }
            finally
            {
                if (output.data != IntPtr.Zero)
                {
                    if (!protect) for (int i = 0; i < output.size; i++) Marshal.WriteByte(output.data, i, 0);
                    LocalFree(output.data);
                }
                pin.Free();
            }
        }
#endif
    }
}
