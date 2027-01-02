using System;
using System.IO;
using System.Text;

namespace Michitai.Multiplayer.Module.Dvs
{
    // BinaryReader/BinaryWriter specify little-endian integers on every platform.
    public sealed class CanonicalWriter
    {
        internal static readonly UTF8Encoding Utf8 = new UTF8Encoding(false, true);
        private readonly MemoryStream stream = new MemoryStream();
        private readonly BinaryWriter writer;

        public CanonicalWriter() { writer = new BinaryWriter(stream); }

        public void WriteInt32(int value) { writer.Write(value); }
        public void WriteUInt64(ulong value) { writer.Write(value); }

        public void WriteBytes(byte[] value)
        {
            if (value == null) throw new ArgumentNullException(nameof(value));
            WriteInt32(value.Length);
            writer.Write(value);
        }

        public void WriteString(string value) { WriteBytes(Utf8.GetBytes(value)); }
        internal void WriteRaw(byte[] value) { writer.Write(value); }
        public byte[] ToArray() { return stream.ToArray(); }
        internal long Length { get { return stream.Length; } }
    }

    public sealed class CanonicalReader
    {
        private readonly MemoryStream stream;
        private readonly BinaryReader reader;

        public CanonicalReader(byte[] bytes)
        {
            stream = new MemoryStream(bytes, false);
            reader = new BinaryReader(stream);
        }

        public int ReadInt32() { return reader.ReadInt32(); }
        public ulong ReadUInt64() { return reader.ReadUInt64(); }

        public byte[] ReadBytes(int maxLength)
        {
            int length = ReadInt32();
            if (length < 0 || length > maxLength || length > stream.Length - stream.Position)
                throw new InvalidDataException("Invalid canonical field length.");
            return reader.ReadBytes(length);
        }

        public string ReadString(int maxBytes)
        {
            return CanonicalWriter.Utf8.GetString(ReadBytes(maxBytes));
        }

        public void RequireEnd()
        {
            if (stream.Position != stream.Length) throw new InvalidDataException("Unexpected trailing bytes.");
        }
    }
}
