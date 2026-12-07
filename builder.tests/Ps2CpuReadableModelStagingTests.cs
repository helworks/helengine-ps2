using helengine;
using helengine.baseplatform.Definitions;
using helengine.baseplatform.Manifest;
using helengine.baseplatform.Profiles;
using helengine.baseplatform.Requests;
using helengine.baseplatform.Targets;

namespace helengine.ps2.builder.tests;

/// <summary>Exercises CPU model companions through actual staging, cache reuse and disc path mapping.</summary>
[Collection(ProcessWorkingDirectoryCollection.Name)]
public sealed class Ps2CpuReadableModelStagingTests : IDisposable {
    /// <summary>Fixed contained fixture directory follows the caller's temporary artifacts output.</summary>
    readonly string Root = Path.Combine(AppContext.BaseDirectory, "ps2-cpu-readable-models");

    /// <summary>CPU consumers retain generic geometry while GPU consumers receive the packed PS2 payload.</summary>
    [Theory]
    [InlineData("cooked/cpu-models/engine/cube.hasset")]
    [InlineData("cooked/cpu-models/filesystem/40000000000000000000000000000020.hasset")]
    public async Task AssetsOnlyBuildPreservesCpuModelsAndRemovesObsoleteGpuAliases(string cpuRelative) {
        string package = Path.Combine(Root, "package");
        string staging = Path.Combine(Root, "working", "ps2-staging");
        string gpuRelative = "cooked/engine/models/cube.hasset";
        string lookalikeRelative = "cooked/cpu-models-extra/cube.hasset";
        using ModelAsset model = ModelUtils.GenerateCubeMesh(float3.Zero, float3.One);
        model.Submeshes = [new ModelSubmeshAsset { MaterialSlotName = "surface", IndexStart = 0, IndexCount = model.Indices16.Length }];
        NumericPrecisionPolicy policy = new(16, 32);
        byte[] sourceBytes = global::helengine.files.AssetSerializer.SerializeToBytes(model, policy);
        foreach (string relative in new[] { cpuRelative, gpuRelative, lookalikeRelative }) {
            string path = Path.Combine(package, relative);
            Directory.CreateDirectory(Path.GetDirectoryName(path));
            File.WriteAllBytes(path, sourceBytes);
        }
        var manifest = new PlatformBuildManifest(3, "project", "1.0.0", "1.0.0", "ps2", "1.0.0", "",
            [], [], [new PlatformBuildArtifact(cpuRelative, "cpu", "source", "model", "shared"),
                new PlatformBuildArtifact(gpuRelative, "gpu", "source", "model", "shared"),
                new PlatformBuildArtifact(lookalikeRelative, "gpu-lookalike", "source", "model", "shared")],
            [], [], new PlatformContainerWritePlan("ps2-disc-layout", []), [], PlatformBuildRuntimeFeatureManifest.Empty);
        Dictionary<string, string> options = [];
        PlatformNumericPolicyResolver.ApplyToOptions(policy, options);
        var request = new PlatformBuildRequest(manifest,
            [new PlatformBuildTargetVariant("ps2-default", "ps2", "ps2", "ps2-default")],
            [new PlatformCookProfile("ps2-default", "PS2", new PlatformCookProfileCapabilities("ps2", "raw", "pcm", "ps2-scene-v1", PlatformSerializationEndianness.LittleEndian))],
            Path.Combine(Root, "output"), Path.Combine(Root, "working"),
            selectedBuildProfileId: "ps2-default", selectedGraphicsProfileId: Ps2TestGraphicsSelection.ProfileId,
            selectedCodegenProfileId: "default", selectedBuildOptionValues: null,
            selectedGraphicsOptionValues: Ps2TestGraphicsSelection.CreateOptionValues("ntsc-640x448i"),
            selectedCodegenOptionValues: options, executionScope: PlatformBuildExecutionScope.AssetsOnly);
        var executor = new CountingPs2NativeBuildExecutor();
        var builder = new Ps2PlatformAssetBuilder(executor);
        string cpuPath = Path.Combine(staging, cpuRelative);
        string obsoletePath = Path.ChangeExtension(cpuPath, ".phm");
        Directory.CreateDirectory(Path.GetDirectoryName(obsoletePath));
        DateTime cachedWriteTime = new(2000, 1, 1, 0, 0, 0, DateTimeKind.Utc);
        string previousDirectory = Directory.GetCurrentDirectory();
        try {
            Directory.SetCurrentDirectory(package);
            for (int pass = 0; pass < 2; pass++) {
                // Reproduce an old converted companion even when the raw output is already cached.
                File.WriteAllBytes(obsoletePath, Ps2AssetSerializer.SerializeToBytes(new Ps2ModelAsset { Id = "obsolete" }));
                var diagnostics = new RecordingDiagnosticReporter();
                var report = await builder.BuildAsync(request, new RecordingProgressReporter(), diagnostics, CancellationToken.None);
                Assert.True(report.Succeeded, string.Join(Environment.NewLine, diagnostics.Diagnostics.Select(item => item.Message)));
                Assert.Empty(diagnostics.Diagnostics);
                Assert.True(File.Exists(cpuPath), "CPU companion must retain its generic .hasset path.");
                Assert.Equal(sourceBytes, File.ReadAllBytes(cpuPath));
                Assert.False(File.Exists(obsoletePath), "A stale .phm must not alias over the raw CPU model on disc.");
                using (FileStream stream = File.OpenRead(cpuPath)) {
                    using ModelAsset staged = Assert.IsType<ModelAsset>(global::helengine.files.AssetSerializer.Deserialize(stream));
                    Assert.Equal(model.Positions, staged.Positions);
                    Assert.Equal(model.Normals, staged.Normals);
                    Assert.Equal(model.Indices16, staged.Indices16);
                    Assert.Equal(model.Submeshes.Length, staged.Submeshes.Length);
                    Assert.Equal("surface", staged.Submeshes[0].MaterialSlotName);
                    Assert.Equal(model.Indices16.Length, staged.Submeshes[0].IndexCount);
                }
                foreach (string gpu in new[] { gpuRelative, lookalikeRelative }) {
                    Assert.False(File.Exists(Path.Combine(staging, gpu)));
                    using FileStream stream = File.OpenRead(Path.Combine(staging, Path.ChangeExtension(gpu, ".phm")));
                    Assert.NotEmpty(Assert.IsType<Ps2ModelAsset>(Ps2AssetSerializer.Deserialize(stream)).PackedMeshBytes);
                }
                var workspace = new Ps2BuildWorkspace(Root, staging, Root, Root, Root, Path.Combine(Root, "game.elf"));
                IReadOnlyDictionary<string, string> map = new Ps2DiscLayoutWriter().BuildLogicalToPhysicalPathMap(workspace);
                Assert.Equal("\\" + Ps2DiscPathResolver.ResolveDiscRelativePath(cpuRelative).Replace('/', '\\') + ";1", map[cpuRelative]);
                Assert.Equal("\\" + Ps2DiscPathResolver.ResolveDiscRelativePath(Path.ChangeExtension(gpuRelative, ".phm")).Replace('/', '\\') + ";1", map[gpuRelative]);
                if (pass == 0) File.SetLastWriteTimeUtc(cpuPath, cachedWriteTime);
                else Assert.Equal(cachedWriteTime, File.GetLastWriteTimeUtc(cpuPath));
            }
        } finally {
            Directory.SetCurrentDirectory(previousDirectory);
        }
        Assert.Equal(0, executor.BuildCallCount);
        Assert.Equal(0, executor.PackageIsoCallCount);
        foreach (string relative in new[] { cpuRelative, gpuRelative, lookalikeRelative }) {
            Assert.Equal(sourceBytes, File.ReadAllBytes(Path.Combine(package, relative)));
        }
    }

    /// <summary>Deletes only the fixed fixture directory beneath the test artifacts output.</summary>
    public void Dispose() {
        string expected = Path.GetFullPath(Path.Combine(AppContext.BaseDirectory, "ps2-cpu-readable-models"));
        if (!Path.GetFullPath(Root).Equals(expected, StringComparison.OrdinalIgnoreCase)) throw new InvalidOperationException("Fixture cleanup escaped its root.");
        if (Directory.Exists(Root)) Directory.Delete(Root, true);
    }
}
