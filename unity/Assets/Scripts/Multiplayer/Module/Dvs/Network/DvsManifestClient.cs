using System;
using System.IO;
using System.Net.Http;
using System.Threading;
using System.Threading.Tasks;

namespace Michitai.Multiplayer.Module.Dvs
{
    [Serializable] internal sealed class ManifestDigestRequest { public string action, digest; }
    [Serializable] internal sealed class ManifestTargetRequest { public string action, target; }

    [Serializable]
    internal sealed class ManifestResponse : ApiResponse
    {
        public long revision, generation;
        public string digest, target;
        public DvsManifest manifest;
    }

    /// <summary>Resolves public DVS 2.0 rule manifests for this game without fetching executable code.</summary>
    public sealed class DvsManifestClient
    {
        readonly Client client;

        public DvsManifestClient(Client client)
        {
            this.client = client ?? throw new ArgumentNullException(nameof(client));
        }

        static bool ValidTarget(string target)
        {
            if (string.IsNullOrEmpty(target) || target.Length > 32 || target[0] < 'a' || target[0] > 'z') return false;
            foreach (char c in target)
                if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) return false;
            return true;
        }

        async Task<T> Post<T>(object request, CancellationToken ct) where T : ApiResponse, new()
        {
            var response = await client.Send<T>(HttpMethod.Post, client.Url("/api/module/dvs"), request, ct);
            if (!response.success) throw new DvsRequestException(response.HttpStatusCode, response.error ?? "DVS manifest lookup failed.");
            return response;
        }

        static DvsManifestInfo Checked(ManifestResponse response, string digest, string target)
        {
            if (response.revision <= 0 || !DvsManifest.IsDigest(response.digest) || response.manifest == null ||
                digest != null && response.digest != digest || response.manifest.Digest() != response.digest)
                throw new InvalidDataException("Replay manifest digest does not match its canonical data.");
            if (target != null && (response.target != target || response.generation <= 0))
                throw new InvalidDataException("Replay manifest target state is invalid.");
            return new DvsManifestInfo(response.revision, response.digest, response.manifest, target, response.generation);
        }

        /// <summary>Looks up the exact manifest digest embedded in this installed build.</summary>
        public async Task<DvsManifestInfo> LookupManifestAsync(string digest, CancellationToken ct = default)
        {
            if (!DvsManifest.IsDigest(digest)) throw new ArgumentException("Expected a lowercase SHA-256 manifest digest.", nameof(digest));
            var response = await Post<ManifestResponse>(new ManifestDigestRequest { action = "lookup_manifest", digest = digest }, ct);
            return Checked(response, digest, null);
        }

        /// <summary>Looks up the manifest currently activated for a build target.</summary>
        public async Task<DvsManifestInfo> LookupTargetManifestAsync(string target, CancellationToken ct = default)
        {
            if (!ValidTarget(target)) throw new ArgumentException("Invalid build target.", nameof(target));
            var response = await Post<ManifestResponse>(new ManifestTargetRequest { action = "lookup_manifest", target = target }, ct);
            return Checked(response, null, target);
        }

        /// <summary>Returns null when the registered manifest has no matching implementation bundled in this build.</summary>
        public async Task<DvsManifestBinding> TryResolveManifestAsync(DvsImplementationRegistry registry, string digest, CancellationToken ct = default)
        {
            if (registry == null) throw new ArgumentNullException(nameof(registry));
            var info = await LookupManifestAsync(digest, ct);
            return registry.TryMatch(info.Manifest, out var implementation) ? new DvsManifestBinding(info, implementation) : null;
        }

        public async Task<DvsManifestBinding> ResolveManifestAsync(DvsImplementationRegistry registry, string digest, CancellationToken ct = default)
        {
            var binding = await TryResolveManifestAsync(registry, digest, ct);
            if (binding == null) throw new InvalidDataException("No installed replay implementation matches the pinned manifest.");
            return binding;
        }

        public async Task<DvsManifestBinding> TryResolveTargetManifestAsync(DvsImplementationRegistry registry, string target, CancellationToken ct = default)
        {
            if (registry == null) throw new ArgumentNullException(nameof(registry));
            var info = await LookupTargetManifestAsync(target, ct);
            return registry.TryMatch(info.Manifest, out var implementation) ? new DvsManifestBinding(info, implementation) : null;
        }

        public async Task<DvsManifestBinding> ResolveTargetManifestAsync(DvsImplementationRegistry registry, string target, CancellationToken ct = default)
        {
            var binding = await TryResolveTargetManifestAsync(registry, target, ct);
            if (binding == null) throw new InvalidDataException("No installed replay implementation matches the active target manifest.");
            return binding;
        }
    }
}
