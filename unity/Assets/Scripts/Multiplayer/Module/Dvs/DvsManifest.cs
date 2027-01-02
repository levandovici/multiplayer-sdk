using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;

namespace Michitai.Multiplayer.Module.Dvs
{
    [Serializable]
    public sealed class DvsManifestField
    {
        public string name, type;
        public int min, max;
    }

    [Serializable]
    public sealed class DvsManifestCommand
    {
        public int id;
        public DvsManifestField[] fields;
    }

    [Serializable]
    public sealed class DvsManifestLimits
    {
        public int ticks, interval, commands, bytes;
    }

    /// <summary>Closed DVS 2.0 data manifest. Canonicalization is local and never involves code download.</summary>
    [Serializable]
    public sealed class DvsManifest
    {
        public const int Protocol = 2;
        public const string OutcomeOnlyPolicy = "outcome-only-v1";

        public int protocol;
        public string simulation;
        public int version;
        public string build;
        public DvsManifestField[] initial;
        public DvsManifestCommand[] commands;
        public DvsManifestField[] result;
        public DvsManifestLimits limits;
        public string policy;

        internal static bool IsDigest(string value)
        {
            if (value == null || value.Length != 64) return false;
            foreach (char c in value)
                if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
            return true;
        }

        static bool LowerName(string value, bool dotted)
        {
            if (string.IsNullOrEmpty(value) || value.Length > (dotted ? 64 : 32) || value[0] < 'a' || value[0] > 'z') return false;
            foreach (char c in value)
            {
                bool valid = c >= 'a' && c <= 'z' || c >= '0' && c <= '9' || c == '_' || dotted && (c == '.' || c == '-');
                if (!valid) return false;
            }
            return true;
        }

        internal static bool IsSimulation(string value) => LowerName(value, true);
        internal static bool IsFieldName(string value) => LowerName(value, false);

        static void CheckFields(DvsManifestField[] fields, string kind, bool required)
        {
            if (fields == null || fields.Length > 32 || required && fields.Length == 0)
                throw new InvalidDataException("Invalid " + kind + " field list.");
            var names = new HashSet<string>(StringComparer.Ordinal);
            foreach (var field in fields)
            {
                if (field == null || !IsFieldName(field.name) || field.type != "i32" || field.min > field.max || !names.Add(field.name))
                    throw new InvalidDataException("Invalid " + kind + " field.");
            }
        }

        public void Validate()
        {
            if (protocol != Protocol || policy != OutcomeOnlyPolicy || !IsSimulation(simulation) || version < 1 || !IsDigest(build))
                throw new InvalidDataException("Invalid replay manifest identity, protocol or policy.");
            if (limits == null || limits.ticks < 1 || limits.ticks > 65535 || limits.interval < 1 || limits.interval > limits.ticks ||
                limits.commands < 1 || limits.commands > 256 || limits.bytes < 1 || limits.bytes > 32768)
                throw new InvalidDataException("Invalid replay manifest limits.");
            CheckFields(initial, "initial state", false);
            CheckFields(result, "result", true);
            if (commands == null || commands.Length < 1 || commands.Length > 32)
                throw new InvalidDataException("Invalid replay command list.");
            var ids = new HashSet<int>();
            foreach (var command in commands)
            {
                if (command == null || command.id < 1 || command.id > 65535 || !ids.Add(command.id))
                    throw new InvalidDataException("Invalid replay command.");
                CheckFields(command.fields, "command", false);
            }
        }

        /// <summary>Encode one ordered i32 record exactly as it appears inside initial state or a command payload.</summary>
        public static byte[] EncodeInt32Record(DvsManifestField[] fields, int[] values)
        {
            if (fields == null || values == null || values.Length != fields.Length)
                throw new ArgumentException("Values must exactly match the manifest field order.");
            var writer = new CanonicalWriter();
            for (int i = 0; i < fields.Length; i++)
            {
                if (values[i] < fields[i].min || values[i] > fields[i].max)
                    throw new ArgumentOutOfRangeException(nameof(values), fields[i].name + " is outside its manifest bounds.");
                writer.WriteInt32(values[i]);
            }
            return writer.ToArray();
        }

        internal static void CheckInt32Record(byte[] record, DvsManifestField[] fields, string kind)
        {
            if (record == null || fields == null || record.Length != fields.Length * sizeof(int))
                throw new InvalidDataException("Invalid " + kind + " encoding.");
            var reader = new CanonicalReader(record);
            CheckInt32Payload(reader, fields, kind);
            reader.RequireEnd();
        }

        internal static void CheckInt32Payload(CanonicalReader reader, DvsManifestField[] fields, string kind)
        {
            foreach (var field in fields)
            {
                int value = reader.ReadInt32();
                if (value < field.min || value > field.max)
                    throw new InvalidDataException(kind + " field " + field.name + " is outside its manifest bounds.");
            }
        }

        static void Quote(StringBuilder output, string value)
        {
            output.Append('"');
            foreach (char c in value)
            {
                if (c == '"' || c == '\\') output.Append('\\').Append(c);
                else if (c < ' ') output.Append("\\u").Append(((int)c).ToString("x4"));
                else output.Append(c);
            }
            output.Append('"');
        }

        static void AppendField(StringBuilder output, DvsManifestField field)
        {
            output.Append("{\"name\":"); Quote(output, field.name);
            output.Append(",\"type\":"); Quote(output, field.type);
            output.Append(",\"min\":").Append(field.min);
            output.Append(",\"max\":").Append(field.max).Append('}');
        }

        static void AppendFields(StringBuilder output, DvsManifestField[] fields)
        {
            output.Append('[');
            for (int i = 0; i < fields.Length; i++)
            {
                if (i != 0) output.Append(',');
                AppendField(output, fields[i]);
            }
            output.Append(']');
        }

        /// <summary>Returns the byte-exact canonical JSON descriptor whose SHA-256 is the registered manifest digest.</summary>
        public string CanonicalJson()
        {
            Validate();
            var output = new StringBuilder(1024);
            output.Append("{\"protocol\":").Append(protocol);
            output.Append(",\"simulation\":"); Quote(output, simulation);
            output.Append(",\"version\":").Append(version);
            output.Append(",\"build\":"); Quote(output, build);
            output.Append(",\"initial\":"); AppendFields(output, initial);
            output.Append(",\"commands\":[");
            var ordered = commands.OrderBy(command => command.id).ToArray();
            for (int i = 0; i < ordered.Length; i++)
            {
                if (i != 0) output.Append(',');
                output.Append("{\"id\":").Append(ordered[i].id).Append(",\"fields\":");
                AppendFields(output, ordered[i].fields);
                output.Append('}');
            }
            output.Append("],\"result\":"); AppendFields(output, result);
            output.Append(",\"limits\":{\"ticks\":").Append(limits.ticks);
            output.Append(",\"interval\":").Append(limits.interval);
            output.Append(",\"commands\":").Append(limits.commands);
            output.Append(",\"bytes\":").Append(limits.bytes).Append('}');
            output.Append(",\"policy\":"); Quote(output, policy);
            output.Append('}');
            return output.ToString();
        }

        public string Digest() => DvsProtocol.Hex(DvsProtocol.Hash(Encoding.UTF8.GetBytes(CanonicalJson())));
    }

    public sealed class DvsManifestInfo
    {
        public long Revision { get; }
        public string Digest { get; }
        public DvsManifest Manifest { get; }
        public string Target { get; }
        public long Generation { get; }

        internal DvsManifestInfo(long revision, string digest, DvsManifest manifest, string target, long generation)
        {
            Revision = revision;
            Digest = digest;
            Manifest = manifest;
            Target = target;
            Generation = generation;
        }
    }

    /// <summary>One replay implementation bundled in this installed build. The factory is invoked again before replay.</summary>
    public sealed class DvsReplayImplementation
    {
        readonly Func<IDVSSimulation> factory;
        public string SimulationId { get; }
        public int SimulationVersion { get; }
        public string BuildDigest { get; }

        internal DvsReplayImplementation(Func<IDVSSimulation> factory, string buildDigest)
        {
            this.factory = factory ?? throw new ArgumentNullException(nameof(factory));
            if (!DvsManifest.IsDigest(buildDigest)) throw new ArgumentException("Expected a lowercase SHA-256 replay build digest.", nameof(buildDigest));
            BuildDigest = buildDigest;
            var probe = factory();
            if (probe == null || !DvsManifest.IsSimulation(probe.SimulationId) || probe.SimulationVersion < 1)
                throw new ArgumentException("The replay factory did not return a valid simulation.");
            SimulationId = probe.SimulationId;
            SimulationVersion = probe.SimulationVersion;
        }

        public bool Matches(DvsManifest manifest)
        {
            return manifest != null && manifest.simulation == SimulationId && manifest.version == SimulationVersion && manifest.build == BuildDigest;
        }

        public void RequireMatch(DvsManifest manifest)
        {
            if (manifest == null) throw new ArgumentNullException(nameof(manifest));
            manifest.Validate();
            if (!Matches(manifest)) throw new InvalidDataException("No installed replay implementation matches the pinned manifest.");
        }

        public IDVSSimulation CreateFor(DvsManifest manifest)
        {
            RequireMatch(manifest);
            var simulation = factory();
            if (simulation == null || simulation.SimulationId != SimulationId || simulation.SimulationVersion != SimulationVersion)
                throw new InvalidDataException("Replay factory returned a different simulation identity.");
            return simulation;
        }
    }

    /// <summary>Client-local registry of replay code already bundled with the running game.</summary>
    public sealed class DvsImplementationRegistry
    {
        readonly List<DvsReplayImplementation> implementations = new List<DvsReplayImplementation>();

        public DvsReplayImplementation Register(Func<IDVSSimulation> factory, string buildDigest)
        {
            var registration = new DvsReplayImplementation(factory, buildDigest);
            var existing = implementations.FirstOrDefault(candidate => candidate.SimulationId == registration.SimulationId &&
                candidate.SimulationVersion == registration.SimulationVersion && candidate.BuildDigest == registration.BuildDigest);
            if (existing != null) return existing;
            implementations.Add(registration);
            return registration;
        }

        public bool TryMatch(DvsManifest manifest, out DvsReplayImplementation implementation)
        {
            implementation = null;
            if (manifest == null) return false;
            try { manifest.Validate(); }
            catch (InvalidDataException) { return false; }
            implementation = implementations.FirstOrDefault(candidate => candidate.Matches(manifest));
            return implementation != null;
        }

        public DvsReplayImplementation Match(DvsManifest manifest)
        {
            if (manifest == null) throw new ArgumentNullException(nameof(manifest));
            manifest.Validate();
            if (!TryMatch(manifest, out var implementation))
                throw new InvalidDataException("No installed replay implementation matches the pinned manifest.");
            return implementation;
        }
    }

    /// <summary>A server-registered manifest bound to replay code already installed in this client.</summary>
    public sealed class DvsManifestBinding
    {
        public DvsManifestInfo Info { get; }
        public DvsReplayImplementation Implementation { get; }

        internal DvsManifestBinding(DvsManifestInfo info, DvsReplayImplementation implementation)
        {
            Info = info ?? throw new ArgumentNullException(nameof(info));
            Implementation = implementation ?? throw new ArgumentNullException(nameof(implementation));
        }

        public IDVSSimulation CreateSimulation() => Implementation.CreateFor(Info.Manifest);
    }
}
