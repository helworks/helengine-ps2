using helengine;
using helengine.baseplatform.Definitions;
using helengine.baseplatform.Manifest;
using helengine.baseplatform.Profiles;
using helengine.baseplatform.Requests;
using helengine.baseplatform.Targets;

namespace helengine.ps2.builder.tests;

/// <summary>Checks cross-precision cooked models are read as build inputs rather than native-host runtime payloads.</summary>
[Collection(ProcessWorkingDirectoryCollection.Name)]
public sealed class Ps2CookedModelNumericPolicyTests : IDisposable {
    /// <summary>Fixed scratch path follows the caller's temporary dotnet artifacts output.</summary>
    readonly string Root = Path.Combine(AppContext.BaseDirectory, "ps2-model-numeric-policy");

    /// <summary>A 64-bit authoring host must decode each input's declared policy without rewriting that input.</summary>
    [Theory]
    [InlineData(16, 16)]
    [InlineData(16, 32)]
    [InlineData(32, 32)]
    [InlineData(64, 64)]
    public async Task AssetsOnlyBuildStagesModelUsingDeclaredNumericPolicy(int storageBits, int arithmeticBits) {
        Assert.Equal(64, RealRepresentation.StorageBits);
        Assert.Equal(64, RealRepresentation.ArithmeticBits);
        NumericPrecisionPolicy policy = new(storageBits, arithmeticBits);
        string package = Path.Combine(Root, "package");
        Directory.CreateDirectory(Path.Combine(package, "models"));
        using ModelAsset model = ModelUtils.GenerateCubeMesh(new float3(0f, 0f, 0f), new float3(1.25f, 1.25f, 1.25f));
        byte[] sourceBytes = global::helengine.files.AssetSerializer.SerializeToBytes(model, policy);
        string sourcePath = Path.Combine(package, "models", "cube.hasset");
        File.WriteAllBytes(sourcePath, sourceBytes);
        var manifest = new PlatformBuildManifest(3, "project", "1.0.0", "1.0.0", "ps2", "1.0.0", "",
            [], [], [new PlatformBuildArtifact("models/cube.hasset", "cube", "source", "model", "shared")],
            [], [], new PlatformContainerWritePlan("ps2-disc-layout", []), [], PlatformBuildRuntimeFeatureManifest.Empty);
        Dictionary<string, string> codegenOptions = [];
        PlatformNumericPolicyResolver.ApplyToOptions(policy, codegenOptions);
        var request = new PlatformBuildRequest(manifest,
            [new PlatformBuildTargetVariant("ps2-default", "ps2", "ps2", "ps2-default")],
            [new PlatformCookProfile("ps2-default", "PS2", new PlatformCookProfileCapabilities("ps2", "raw", "pcm", "ps2-scene-v1", PlatformSerializationEndianness.LittleEndian))],
            Path.Combine(Root, "output"), Path.Combine(Root, "working"),
            selectedBuildProfileId: "ps2-default", selectedGraphicsProfileId: Ps2TestGraphicsSelection.ProfileId,
            selectedCodegenProfileId: "default",
            selectedBuildOptionValues: null,
            selectedGraphicsOptionValues: Ps2TestGraphicsSelection.CreateOptionValues("ntsc-640x448i"),
            selectedCodegenOptionValues: codegenOptions,
            executionScope: PlatformBuildExecutionScope.AssetsOnly);
        Assert.Equal(policy.Identity, request.NumericPolicy.Identity);
        var diagnostics = new RecordingDiagnosticReporter();
        var executor = new CountingPs2NativeBuildExecutor();
        string previousDirectory = Directory.GetCurrentDirectory();
        try {
            Directory.SetCurrentDirectory(package);
            var report = await new Ps2PlatformAssetBuilder(executor).BuildAsync(request,
                new RecordingProgressReporter(), diagnostics, CancellationToken.None);
            Assert.True(report.Succeeded, string.Join(Environment.NewLine, diagnostics.Diagnostics.Select(item => item.Message)));
        } finally {
            Directory.SetCurrentDirectory(previousDirectory);
        }
        Assert.Empty(diagnostics.Diagnostics);
        Assert.Equal(0, executor.BuildCallCount);
        Assert.Equal(0, executor.PackageIsoCallCount);
        Assert.Equal(sourceBytes, File.ReadAllBytes(sourcePath));
        using FileStream stagedStream = File.OpenRead(Path.Combine(Root, "working", "ps2-staging", "models", "cube.phm"));
        Ps2ModelAsset staged = Assert.IsType<Ps2ModelAsset>(Ps2AssetSerializer.Deserialize(stagedStream));
        Assert.Equal(model.Positions, staged.Positions);
        Assert.Equal(model.Indices16, staged.Indices16);
        Assert.NotEmpty(staged.PackedMeshBytes);
    }

    /// <summary>Deletes only the contained fixed fixture tree, never the caller's artifacts output.</summary>
    public void Dispose() {
        string expected = Path.GetFullPath(Path.Combine(AppContext.BaseDirectory, "ps2-model-numeric-policy"));
        if (!Path.GetFullPath(Root).Equals(expected, StringComparison.OrdinalIgnoreCase)) {
            throw new InvalidOperationException("Fixture cleanup escaped the test artifacts root.");
        }
        if (Directory.Exists(Root)) Directory.Delete(Root, true);
    }
}
