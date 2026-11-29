using System.Runtime.Versioning;
using System.Security.Cryptography;
using Pkgsrv.Application.Interfaces.Artifacts;
using Pkgsrv.Domain.Packages;
using Pkgsrv.Infrastructure.Artifacts;
using Pkgsrv.TestSupport;

namespace Pkgsrv.Infrastructure.Tests;

[SupportedOSPlatform("linux")]
public sealed class ArtifactStoreTests
{
    private static readonly UnixFileMode PrivateMode =
        UnixFileMode.UserRead | UnixFileMode.UserWrite | UnixFileMode.UserExecute;

    [Fact]
    public async Task FileStore_RoundTripsContentAddressedBytes()
    {
        var root = CreatePrivateRoot();
        var store = new FileSystemArtifactStore(root);
        var package = TestPackages.CreatePackage();
        var bytes = "artifact-bytes"u8.ToArray();

        try
        {
            var stored = await store.StoreAsync(package.Key, bytes, CancellationToken.None);
            var found = await store.FindAsync(package.Key, stored.ContentHash, CancellationToken.None);

            Assert.Equal(bytes, found!.Bytes.ToArray());
            Assert.Equal(Convert.ToHexString(SHA256.HashData(bytes)).ToLowerInvariant(), stored.ContentHash.Value);
            Assert.Contains(
                Directory.EnumerateFiles(root, "*", SearchOption.AllDirectories),
                path => Path.GetFileName(path).Contains(stored.ContentHash.Value, StringComparison.Ordinal));
            Assert.All(
                Directory.EnumerateDirectories(root, "*", SearchOption.AllDirectories),
                directory => Assert.Equal(PrivateMode, File.GetUnixFileMode(directory)));
            Assert.All(
                Directory.EnumerateFiles(root, "*", SearchOption.AllDirectories),
                file => Assert.Equal(
                    UnixFileMode.UserRead | UnixFileMode.UserWrite,
                    File.GetUnixFileMode(file)));
        }
        finally
        {
            Directory.Delete(root, recursive: true);
        }
    }

    [Fact]
    public async Task FileStore_ReturnsNullWhenBytesNoLongerMatchHash()
    {
        var root = CreatePrivateRoot();
        var store = new FileSystemArtifactStore(root);
        var package = TestPackages.CreatePackage();
        var bytes = "artifact-bytes"u8.ToArray();

        try
        {
            var stored = await store.StoreAsync(package.Key, bytes, CancellationToken.None);
            var path = Directory.EnumerateFiles(root, "*.bin", SearchOption.AllDirectories).Single();
            await File.WriteAllBytesAsync(path, "tampered"u8.ToArray(), CancellationToken.None);

            Assert.Null(await store.FindAsync(package.Key, stored.ContentHash, CancellationToken.None));
        }
        finally
        {
            Directory.Delete(root, recursive: true);
        }
    }

    [Fact]
    public async Task FileStore_RewritesArtifactWhoseBytesNoLongerMatchHash()
    {
        var root = CreatePrivateRoot();
        var store = new FileSystemArtifactStore(root);
        var package = TestPackages.CreatePackage();
        var bytes = "artifact-bytes"u8.ToArray();
        var corrupted = bytes.ToArray();
        corrupted[0] ^= 0xFF;

        try
        {
            var stored = await store.StoreAsync(package.Key, bytes, CancellationToken.None);
            await File.WriteAllBytesAsync(
                ArtifactPath(root),
                corrupted,
                CancellationToken.None);

            Assert.Null(await store.FindAsync(package.Key, stored.ContentHash, CancellationToken.None));

            var restored = await store.StoreAsync(package.Key, bytes, CancellationToken.None);
            var found = await store.FindAsync(package.Key, restored.ContentHash, CancellationToken.None);

            Assert.Equal(stored.ContentHash, restored.ContentHash);
            Assert.Equal(bytes.LongLength, restored.Length);
            Assert.Equal(bytes, await File.ReadAllBytesAsync(ArtifactPath(root), CancellationToken.None));
            Assert.Equal(bytes, found!.Bytes.ToArray());
        }
        finally
        {
            Directory.Delete(root, recursive: true);
        }
    }

    [Fact]
    public async Task FileStore_RejectsTruncatedArtifactAndRepairsItOnStore()
    {
        var root = CreatePrivateRoot();
        var store = new FileSystemArtifactStore(root);
        var package = TestPackages.CreatePackage();
        var bytes = "artifact-bytes"u8.ToArray();

        try
        {
            var stored = await store.StoreAsync(package.Key, bytes, CancellationToken.None);

            await using (var stream = new FileStream(
                ArtifactPath(root),
                FileMode.Open,
                FileAccess.Write))
            {
                stream.SetLength(3);
            }

            Assert.Null(await store.FindAsync(package.Key, stored.ContentHash, CancellationToken.None));

            var restored = await store.StoreAsync(package.Key, bytes, CancellationToken.None);

            Assert.Equal(bytes.LongLength, restored.Length);
            Assert.Equal(bytes, await File.ReadAllBytesAsync(ArtifactPath(root), CancellationToken.None));
            Assert.NotNull(await store.FindAsync(package.Key, restored.ContentHash, CancellationToken.None));
        }
        finally
        {
            Directory.Delete(root, recursive: true);
        }
    }

    [Fact]
    public async Task FileStore_ReportsOnlyOnDiskVerifiedBytes()
    {
        var root = CreatePrivateRoot();
        var store = new FileSystemArtifactStore(root);
        var package = TestPackages.CreatePackage();
        var bytes = "artifact-bytes"u8.ToArray();
        var expectedHash = Convert.ToHexString(SHA256.HashData(bytes)).ToLowerInvariant();

        try
        {
            var stored = await store.StoreAsync(package.Key, bytes, CancellationToken.None);
            var onDisk = await File.ReadAllBytesAsync(ArtifactPath(root), CancellationToken.None);

            Assert.Equal(expectedHash, Convert.ToHexString(SHA256.HashData(onDisk)).ToLowerInvariant());
            Assert.Equal(onDisk.LongLength, stored.Length);
            Assert.Equal(expectedHash, stored.ContentHash.Value);
        }
        finally
        {
            Directory.Delete(root, recursive: true);
        }
    }

    [Fact]
    public async Task FileStore_LeavesVerifiedArtifactUntouchedOnRepeatedStore()
    {
        var root = CreatePrivateRoot();
        var store = new FileSystemArtifactStore(root);
        var package = TestPackages.CreatePackage();
        var bytes = "artifact-bytes"u8.ToArray();
        var untouchedSince = new DateTime(2000, 1, 1, 0, 0, 0, DateTimeKind.Utc);

        try
        {
            var stored = await store.StoreAsync(package.Key, bytes, CancellationToken.None);
            var path = ArtifactPath(root);
            File.SetLastWriteTimeUtc(path, untouchedSince);

            var repeated = await store.StoreAsync(package.Key, bytes, CancellationToken.None);

            Assert.Equal(stored.ContentHash, repeated.ContentHash);
            Assert.Equal(untouchedSince, File.GetLastWriteTimeUtc(path));
            Assert.Empty(Directory.EnumerateFiles(root, "*.tmp", SearchOption.AllDirectories));
        }
        finally
        {
            Directory.Delete(root, recursive: true);
        }
    }

    [Fact]
    public async Task FileStore_RepairsCorruptionWithoutPoisoningNewArtifacts()
    {
        var root = CreatePrivateRoot();
        var store = new FileSystemArtifactStore(root);
        var package = TestPackages.CreatePackage();
        var first = "first-artifact"u8.ToArray();
        var second = "second-artifact"u8.ToArray();
        var corrupted = first.ToArray();
        corrupted[^1] ^= 0xFF;

        try
        {
            await store.StoreAsync(package.Key, first, CancellationToken.None);
            await File.WriteAllBytesAsync(ArtifactPath(root), corrupted, CancellationToken.None);

            var repaired = await store.StoreAsync(package.Key, first, CancellationToken.None);
            var stored = await store.StoreAsync(package.Key, second, CancellationToken.None);

            Assert.Equal(first, (await store.FindAsync(package.Key, repaired.ContentHash, CancellationToken.None))!.Bytes.ToArray());
            Assert.Equal(second, (await store.FindAsync(package.Key, stored.ContentHash, CancellationToken.None))!.Bytes.ToArray());
        }
        finally
        {
            Directory.Delete(root, recursive: true);
        }
    }

    [Fact]
    public void FileStore_RequiresAbsoluteRoot()
    {
        Assert.Throws<ArgumentException>(() => new FileSystemArtifactStore("relative/path"));
    }

    [Fact]
    public void FileStore_RequiresPreprovisionedRoot()
    {
        var root = Path.Combine(Path.GetTempPath(), $"pkgsrv-missing-{Guid.NewGuid():N}");

        Assert.Throws<InvalidOperationException>(() => new FileSystemArtifactStore(root));
        Assert.False(Directory.Exists(root));
    }

    [Fact]
    public void FileStore_RejectsGroupOrOtherReadableRoot()
    {
        var root = CreatePrivateRoot();

        try
        {
            File.SetUnixFileMode(
                root,
                PrivateMode | UnixFileMode.GroupRead | UnixFileMode.OtherRead);

            Assert.Throws<InvalidOperationException>(() => new FileSystemArtifactStore(root));
        }
        finally
        {
            Directory.Delete(root, recursive: true);
        }
    }

    [Fact]
    public void FileStore_RejectsSymlinkedRootAndParentComponent()
    {
        var parent = Path.Combine(Path.GetTempPath(), $"pkgsrv-artifact-parent-{Guid.NewGuid():N}");
        var real = Path.Combine(parent, "real");
        var link = Path.Combine(parent, "link");
        Directory.CreateDirectory(parent);
        File.SetUnixFileMode(parent, PrivateMode);
        Directory.CreateDirectory(real);
        File.SetUnixFileMode(real, PrivateMode);
        Directory.CreateSymbolicLink(link, real);

        try
        {
            Assert.Throws<InvalidOperationException>(() => new FileSystemArtifactStore(link));
        }
        finally
        {
            Directory.Delete(parent, recursive: true);
        }
    }

    [Fact]
    public async Task FileStore_ReturnsNullForSymlinkedArtifactFile()
    {
        var root = CreatePrivateRoot();
        var store = new FileSystemArtifactStore(root);
        var package = TestPackages.CreatePackage();
        var bytes = "artifact-bytes"u8.ToArray();
        var external = Path.Combine(Path.GetTempPath(), $"pkgsrv-external-{Guid.NewGuid():N}");
        File.WriteAllBytes(external, bytes);

        try
        {
            var stored = await store.StoreAsync(package.Key, bytes, CancellationToken.None);
            var path = Directory.EnumerateFiles(root, "*.bin", SearchOption.AllDirectories).Single();
            File.Delete(path);
            File.CreateSymbolicLink(path, external);

            Assert.Null(await store.FindAsync(package.Key, stored.ContentHash, CancellationToken.None));
        }
        finally
        {
            File.Delete(external);
            Directory.Delete(root, recursive: true);
        }
    }

    [Fact]
    public async Task InMemoryStore_RoundTrips()
    {
        var store = new InMemoryArtifactStore();
        var package = TestPackages.CreatePackage();
        var bytes = "in-memory"u8.ToArray();

        var stored = await store.StoreAsync(package.Key, bytes, CancellationToken.None);
        var found = await store.FindAsync(package.Key, stored.ContentHash, CancellationToken.None);

        Assert.Equal(bytes, found!.Bytes.ToArray());
    }

    private static string ArtifactPath(string root) =>
        Directory.EnumerateFiles(root, "*.bin", SearchOption.AllDirectories).Single();

    private static string CreatePrivateRoot()
    {
        var root = Path.Combine(Path.GetTempPath(), $"pkgsrv-artifacts-{Guid.NewGuid():N}");
        Directory.CreateDirectory(root);
        File.SetUnixFileMode(root, PrivateMode);
        return root;
    }
}
