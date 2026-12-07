using helengine;
using helengine.baseplatform.Manifest;
using helengine.baseplatform.Definitions;
using helengine.baseplatform.Profiles;
using helengine.baseplatform.Reporting;
using helengine.baseplatform.Requests;
using helengine.baseplatform.Results;
using helengine.baseplatform.Targets;
using helengine.editor;
using helengine.files;
using helengine.ps2.builder;
using System.Reflection;
using Xunit;

namespace helengine.ps2.builder.tests;

public class Ps2PlatformAssetBuilderTests {
    [Fact]
    public void Descriptor_and_definition_return_ps2_metadata() {
        Ps2PlatformAssetBuilder builder = new();

        Assert.Equal("helengine.ps2.builder", builder.Descriptor.BuilderId);
        Assert.Equal("ps2", builder.Descriptor.TargetPlatformId);
        Assert.Contains("ps2", builder.Descriptor.SupportedRuntimeBackendIds);
        Assert.Equal("ps2", builder.Definition.PlatformId);
        Assert.Contains(builder.Definition.BuildProfiles, profile => profile.ProfileId == "ps2-default");
        Assert.Contains(builder.Definition.StorageProfiles, profile =>
            profile.ProfileId == "disc-layout" &&
            profile.RuntimeSpecializationId == "ps2-disc-layout");
        Assert.Contains(builder.Definition.ComponentSupportRules, supportRule =>
            supportRule.ComponentTypeId == "helengine.fpscomponent" &&
            supportRule.SupportKind == PlatformComponentSupportKind.Transform);
        Assert.Contains(builder.Definition.ComponentSupportRules, supportRule =>
            supportRule.ComponentTypeId == "helengine.meshcomponent" &&
            supportRule.SupportKind == PlatformComponentSupportKind.Transform);
        Assert.Contains(builder.Definition.GraphicsProfiles, profile => profile.ProfileId == "ps2-standard-forward");
        Assert.Contains(builder.Definition.GraphicsProfiles, profile => profile.ProfileId == "ps2-showcase-forward");
        Assert.Contains(builder.Definition.MaterialSchemas, schema => schema.SchemaId == "ps2-unlit-textured");
        Assert.Contains(builder.Definition.MaterialSchemas, schema => schema.SchemaId == "ps2-simple-lit-textured");
        Assert.Contains(builder.Definition.MaterialSchemas, schema => schema.SchemaId == "ps2-showcase-lit-textured");
        Assert.Equal(RuntimeMaterialResolutionMode.CookedPlatformOwned, builder.Definition.RuntimeGenerationContract.MaterialResolutionMode);
        Assert.False(builder.Definition.RuntimeGenerationContract.SupportsRenderManager2DTextureReleaseFlush);
        Assert.Equal(PackagedPathPolicy.RootedOrContentRelative, builder.Definition.RuntimeGenerationContract.PackagedPathPolicy);
        Assert.True(builder.Definition.HostDebugCapability.SupportsHostDebug);
        Assert.Equal(PlatformHostDebugRunnerKind.NativeExecutable, builder.Definition.HostDebugCapability.RunnerKind);
        Assert.True(builder.Definition.HostDebugCapability.RequiresPackagedExportArtifacts);
        Assert.True(builder.Definition.HostDebugCapability.SupportsSingleStepSceneLoad);
        Assert.False(builder.Definition.HostDebugCapability.SupportsSingleStepDraw);
        Assert.Equal("ps2-host-debugger", builder.Definition.HostDebugCapability.RunnerId);
    }

    /// <summary>
    /// Verifies that ordinary PS2 builds remain profiler-free while the dedicated profiling profile explicitly opts into generated runtime metrics.
    /// </summary>
    [Fact]
    public void Definition_exposes_runtime_profiler_only_through_explicit_profiling_profile() {
        Ps2PlatformAssetBuilder builder = new();

        PlatformBuildProfileDefinition defaultBuildProfile = Assert.Single(
            builder.Definition.BuildProfiles,
            profile => profile.ProfileId == "ps2-default");
        PlatformBuildProfileDefinition profilingBuildProfile = Assert.Single(
            builder.Definition.BuildProfiles,
            profile => profile.ProfileId == "ps2-profiling");
        PlatformCodegenProfileDefinition defaultCodegenProfile = Assert.Single(
            builder.Definition.CodegenProfiles,
            profile => profile.ProfileId == "default");
        PlatformCodegenProfileDefinition profilingCodegenProfile = Assert.Single(
            builder.Definition.CodegenProfiles,
            profile => profile.ProfileId == "profiling");

        Assert.Equal("default", defaultBuildProfile.CodegenProfileId);
        Assert.Equal("profiling", profilingBuildProfile.CodegenProfileId);
        Assert.DoesNotContain(
            defaultCodegenProfile.Settings,
            setting => setting.SettingId == PlatformCodegenSettingIds.EnabledFeatures);
        PlatformSettingDefinition enabledFeaturesSetting = Assert.Single(
            profilingCodegenProfile.Settings,
            setting => setting.SettingId == PlatformCodegenSettingIds.EnabledFeatures);
        Assert.Equal("runtime_profiler", enabledFeaturesSetting.DefaultValue);
    }

    /// <summary>
    /// Verifies that the PS2 builder publishes builder-owned texture cook capabilities with default serialized settings.
    /// </summary>
    [Fact]
    public void Definition_when_ps2_builder_owned_texture_capabilities_are_published_exposes_texture_and_font_atlas_defaults() {
        Ps2PlatformAssetBuilder builder = new();

        PlatformAssetCookCapabilityDefinition[] capabilities = builder.Definition.AssetCookCapabilities
            .OrderBy(capability => capability.SourceAssetKind, StringComparer.Ordinal)
            .ToArray();

        Assert.Collection(
            capabilities,
            fontAtlasCapability => {
                Assert.Equal("font-atlas-texture", fontAtlasCapability.SourceAssetKind);
                Assert.Equal("runtime-texture", fontAtlasCapability.TargetArtifactKind);
                Assert.Equal(PlatformAssetCookOwnershipKind.BuilderOwned, fontAtlasCapability.OwnershipKind);
                Assert.Equal("ps2-font-atlas-texture", fontAtlasCapability.SettingsContractId);
                Assert.Equal("{\"maxResolution\":512,\"colorFormat\":\"Indexed8\",\"alphaPrecision\":\"A8\",\"indexingMethod\":\"QuantizedIndexed\"}", fontAtlasCapability.DefaultSerializedPlatformSettings);
            },
            textureCapability => {
                Assert.Equal("texture", textureCapability.SourceAssetKind);
                Assert.Equal("runtime-texture", textureCapability.TargetArtifactKind);
                Assert.Equal(PlatformAssetCookOwnershipKind.BuilderOwned, textureCapability.OwnershipKind);
                Assert.Equal("ps2-texture", textureCapability.SettingsContractId);
                Assert.Equal("{\"maxResolution\":512,\"colorFormat\":\"Rgba32\",\"alphaPrecision\":\"A8\",\"indexingMethod\":\"\"}", textureCapability.DefaultSerializedPlatformSettings);
            });
    }

    /// <summary>
    /// Verifies that the PS2 builder publishes generic texture-format capability metadata for both image textures and font atlas textures.
    /// </summary>
    [Fact]
    public void Definition_when_ps2_builder_owned_texture_capabilities_are_published_exposes_generic_texture_format_metadata() {
        Ps2PlatformAssetBuilder builder = new();

        Assert.Collection(
            builder.Definition.AssetCookCapabilities.OrderBy(capability => capability.SourceAssetKind, StringComparer.Ordinal),
            capability => {
                Assert.Equal("font-atlas-texture", capability.SourceAssetKind);
                Assert.Equal("runtime-texture", capability.TargetArtifactKind);
                Assert.Equal(PlatformAssetCookOwnershipKind.BuilderOwned, capability.OwnershipKind);
                Assert.Equal("ps2-font-atlas-texture", capability.SettingsContractId);
                Assert.Equal("{\"maxResolution\":512,\"colorFormat\":\"Indexed8\",\"alphaPrecision\":\"A8\",\"indexingMethod\":\"QuantizedIndexed\"}", capability.DefaultSerializedPlatformSettings);
                AssertPs2TextureFormatCapabilities(capability.TextureFormatCapabilities);
            },
            capability => {
                Assert.Equal("texture", capability.SourceAssetKind);
                Assert.Equal("runtime-texture", capability.TargetArtifactKind);
                Assert.Equal(PlatformAssetCookOwnershipKind.BuilderOwned, capability.OwnershipKind);
                Assert.Equal("ps2-texture", capability.SettingsContractId);
                Assert.Equal("{\"maxResolution\":512,\"colorFormat\":\"Rgba32\",\"alphaPrecision\":\"A8\",\"indexingMethod\":\"\"}", capability.DefaultSerializedPlatformSettings);
                AssertPs2TextureFormatCapabilities(capability.TextureFormatCapabilities);
            });
    }

    /// <summary>
    /// Verifies that the PS2 builder executes one texture work item and writes the runtime payload to the declared output path.
    /// </summary>
    [Fact]
    public async Task BuildAsync_WhenTextureCookWorkItemIsPresent_WritesPs2RuntimeTextureToDeclaredOutputPath() {
        string workingRoot = Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString("N"));
        string outputRoot = Path.Combine(workingRoot, "out");
        string stagingRoot = Path.Combine(workingRoot, "staging");
        string generatedCoreRoot = Path.Combine(workingRoot, "generated-core");
        string sceneOutputPath = Path.Combine(stagingRoot, "cooked", "scenes", "main.hasset");
        string sourceTexturePath = Path.Combine(workingRoot, "source", "logo.png");
        string outputRelativePath = "cooked/textures/logo.hasset";

        Directory.CreateDirectory(Path.GetDirectoryName(sourceTexturePath)!);
        Directory.CreateDirectory(Path.GetDirectoryName(sceneOutputPath)!);
        Directory.CreateDirectory(stagingRoot);
        Directory.CreateDirectory(generatedCoreRoot);
        File.WriteAllBytes(sceneOutputPath, helengine.files.AssetSerializer.SerializeToBytes(new SceneAsset()));
        File.WriteAllBytes(sourceTexturePath, CreateSinglePixelPngBytes());
        File.WriteAllText(Path.Combine(generatedCoreRoot, "helengine_core_amalgamated.cpp"), "// generated");

        string previousDirectory = Directory.GetCurrentDirectory();
        try {
            Directory.SetCurrentDirectory(stagingRoot);

            FakePs2NativeBuildExecutor nativeBuildExecutor = new();
            Ps2PlatformAssetBuilder builder = new(nativeBuildExecutor);
            PlatformBuildManifest manifest = CreateManifestWithTextureWorkItem(
                sourceTexturePath,
                "texture",
                outputRelativePath,
                "runtime-texture:logo",
                Ps2TextureCookSettingsSerializer.Serialize(new TextureAssetProcessorSettings {
                    MaxResolution = 32,
                    ColorFormat = TextureAssetColorFormat.Rgba32,
                    AlphaPrecision = TextureAssetAlphaPrecision.A8
                }));
            PlatformBuildRequest request = CreateBuildRequest(manifest, outputRoot, workingRoot, generatedCoreRoot);
            RecordingProgressReporter progressReporter = new();
            RecordingDiagnosticReporter diagnosticReporter = new();

            PlatformBuildReport report = await builder.BuildAsync(request, progressReporter, diagnosticReporter, CancellationToken.None);

            Assert.True(report.Succeeded);
            Assert.Equal(
                Path.Combine(workingRoot, "native-cache", "helengine_ps2.elf"),
                nativeBuildExecutor.LastWorkspace.NativeExecutablePath);
            string stagedTexturePath = Path.Combine(request.WorkingRoot, "ps2-staging", "cooked", "textures", "logo.hasset");
            Assert.True(File.Exists(stagedTexturePath));
            using FileStream textureStream = File.OpenRead(stagedTexturePath);
            Ps2TextureAsset textureAsset = Assert.IsType<Ps2TextureAsset>(Ps2AssetSerializer.Deserialize(textureStream));
            Assert.True(textureAsset.Width > 0);
            Assert.True(textureAsset.Height > 0);
            Assert.Equal(Ps2TextureFormat.Rgba32, textureAsset.Format);
            Assert.Equal(Ps2TextureAlphaMode.Full, textureAsset.AlphaMode);
            Assert.NotNull(textureAsset.PixelData);
            Assert.NotEmpty(textureAsset.PixelData);
        } finally {
            Directory.SetCurrentDirectory(previousDirectory);

            if (Directory.Exists(workingRoot)) {
                Directory.Delete(workingRoot, true);
            }
        }
    }

    /// <summary>
    /// Verifies one PS2 texture cook capability advertises the expected supported formats and valid combinations.
    /// </summary>
    /// <param name="textureFormatCapabilities">Texture capability metadata to validate.</param>
    static void AssertPs2TextureFormatCapabilities(PlatformTextureFormatCapabilityDefinition textureFormatCapabilities) {
        Assert.NotNull(textureFormatCapabilities);
        Assert.Equal(
            new[] {
                TextureAssetColorFormat.Rgba32.ToString(),
                TextureAssetColorFormat.Indexed4.ToString(),
                TextureAssetColorFormat.Indexed8.ToString()
            }.Concat(Ps2GsTextureFormatCatalog.Formats.Select(format => format.Id)),
            textureFormatCapabilities.SupportedColorFormatIds);
        Assert.Equal(
            Ps2GsTextureFormatCatalog.Formats.SelectMany(format => format.SupportedAlphaPrecisions).Distinct().OrderBy(alpha => alpha),
            textureFormatCapabilities.SupportedAlphaPrecisions);
        Assert.Collection(
            textureFormatCapabilities.SupportedCombinations.Where(combination => !combination.ColorFormatId.StartsWith("PS2.", StringComparison.Ordinal)).OrderBy(combination => combination.ColorFormatId, StringComparer.Ordinal),
            combination => {
                Assert.Equal(TextureAssetColorFormat.Indexed4.ToString(), combination.ColorFormatId);
                Assert.Equal(TextureAssetAlphaPrecision.A8, combination.AlphaPrecision);
            },
            combination => {
                Assert.Equal(TextureAssetColorFormat.Indexed8.ToString(), combination.ColorFormatId);
                Assert.Equal(TextureAssetAlphaPrecision.A8, combination.AlphaPrecision);
            },
            combination => {
                Assert.Equal(TextureAssetColorFormat.Rgba32.ToString(), combination.ColorFormatId);
                Assert.Equal(TextureAssetAlphaPrecision.Opaque, combination.AlphaPrecision);
            },
            combination => {
                Assert.Equal(TextureAssetColorFormat.Rgba32.ToString(), combination.ColorFormatId);
                Assert.Equal(TextureAssetAlphaPrecision.A8, combination.AlphaPrecision);
            });
        foreach (Ps2GsTextureFormatDefinition format in Ps2GsTextureFormatCatalog.Formats) {
            Assert.Equal(format.SupportedAlphaPrecisions,
                textureFormatCapabilities.SupportedCombinations.Where(combination => combination.ColorFormatId == format.Id).Select(combination => combination.AlphaPrecision));
        }
    }

    /// <summary>
    /// Verifies that the PS2 builder can execute one texture work item using the published capability default settings payload.
    /// </summary>
    [Fact]
    public async Task BuildAsync_WhenTextureCookWorkItemUsesCapabilityDefaults_WritesPs2RuntimeTextureWithDefaultSettings() {
        string workingRoot = Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString("N"));
        string outputRoot = Path.Combine(workingRoot, "out");
        string stagingRoot = Path.Combine(workingRoot, "staging");
        string generatedCoreRoot = Path.Combine(workingRoot, "generated-core");
        string sceneOutputPath = Path.Combine(stagingRoot, "cooked", "scenes", "main.hasset");
        string sourceTexturePath = Path.Combine(workingRoot, "source", "default-logo.png");
        string outputRelativePath = "cooked/textures/default-logo.hasset";

        Directory.CreateDirectory(Path.GetDirectoryName(sourceTexturePath)!);
        Directory.CreateDirectory(Path.GetDirectoryName(sceneOutputPath)!);
        Directory.CreateDirectory(stagingRoot);
        Directory.CreateDirectory(generatedCoreRoot);
        File.WriteAllBytes(sceneOutputPath, helengine.files.AssetSerializer.SerializeToBytes(new SceneAsset()));
        File.WriteAllBytes(sourceTexturePath, CreateSinglePixelPngBytes());
        File.WriteAllText(Path.Combine(generatedCoreRoot, "helengine_core_amalgamated.cpp"), "// generated");

        string previousDirectory = Directory.GetCurrentDirectory();
        try {
            Directory.SetCurrentDirectory(stagingRoot);

            Ps2PlatformAssetBuilder builder = new(new FakePs2NativeBuildExecutor());
            PlatformAssetCookCapabilityDefinition textureCapability = Assert.Single(
                builder.Definition.AssetCookCapabilities,
                capability => capability.SourceAssetKind == "texture");
            PlatformBuildManifest manifest = CreateManifestWithTextureWorkItem(
                sourceTexturePath,
                "texture",
                outputRelativePath,
                "runtime-texture:logo",
                textureCapability.DefaultSerializedPlatformSettings);
            PlatformBuildRequest request = CreateBuildRequest(manifest, outputRoot, workingRoot, generatedCoreRoot);
            RecordingProgressReporter progressReporter = new();
            RecordingDiagnosticReporter diagnosticReporter = new();

            PlatformBuildReport report = await builder.BuildAsync(request, progressReporter, diagnosticReporter, CancellationToken.None);

            Assert.True(report.Succeeded);
            string stagedTexturePath = Path.Combine(request.WorkingRoot, "ps2-staging", "cooked", "textures", "default-logo.hasset");
            Assert.True(File.Exists(stagedTexturePath));
            using FileStream textureStream = File.OpenRead(stagedTexturePath);
            Ps2TextureAsset textureAsset = Assert.IsType<Ps2TextureAsset>(Ps2AssetSerializer.Deserialize(textureStream));
            Assert.Equal(Ps2TextureFormat.Rgba32, textureAsset.Format);
            Assert.Equal(Ps2TextureAlphaMode.Full, textureAsset.AlphaMode);
        } finally {
            Directory.SetCurrentDirectory(previousDirectory);

            if (Directory.Exists(workingRoot)) {
                Directory.Delete(workingRoot, true);
            }
        }
    }

    /// <summary>
    /// Verifies that the PS2 builder preserves scene references that the editor already emitted in rooted PS2 runtime form.
    /// </summary>
    [Fact]
    public async Task BuildAsync_WhenSceneReferencesRootedRuntimePath_PreservesIt() {
        string workingRoot = Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString("N"));
        string outputRoot = Path.Combine(workingRoot, "out");
        string stagingRoot = Path.Combine(workingRoot, "staging");
        string generatedCoreRoot = Path.Combine(workingRoot, "generated-core");
        string sceneOutputPath = Path.Combine(stagingRoot, "cooked", "scenes", "main.hasset");
        string rootedTexturePath = @"cdrom0:\COOKED\TEXTURES\LOGO.PS2TEX;1";

        Directory.CreateDirectory(Path.GetDirectoryName(sceneOutputPath)!);
        Directory.CreateDirectory(stagingRoot);
        Directory.CreateDirectory(generatedCoreRoot);

        SceneAsset sceneAsset = new() {
            AssetReferences = [
                CreateSceneReference(SceneAssetReferenceSourceKind.FileSystem, rootedTexturePath, string.Empty, string.Empty)
            ]
        };

        File.WriteAllBytes(sceneOutputPath, helengine.files.AssetSerializer.SerializeToBytes(sceneAsset));
        File.WriteAllText(Path.Combine(generatedCoreRoot, "helengine_core_amalgamated.cpp"), "// generated");

        string previousDirectory = Directory.GetCurrentDirectory();
        try {
            Directory.SetCurrentDirectory(stagingRoot);

            PlatformBuildManifest manifest = new(
                3,
                "project",
                "1.0.0",
                "1.0.0",
                "ps2",
                "1.0.0",
                "Scenes/Main.helen",
                [
                    new PlatformBuildScene(
                        "Scenes/Main.helen",
                        "Main",
                        "cooked/scenes/main.hasset",
                        [],
                        [
                            new KeyValuePair<string, string>("cooked-relative-path", "cooked/scenes/main.hasset")
                        ])
                ],
                Array.Empty<PlatformBuildAsset>(),
                [
                    new PlatformBuildArtifact("cooked/scenes/main.hasset", "scene:main", "sha256:scene", "scene", "shared")
                ],
                Array.Empty<PlatformBuildCodeModule>(),
                Array.Empty<PlatformArtifactPlacement>(),
                new PlatformContainerWritePlan("ps2-disc-layout", Array.Empty<PlatformContainerArtifact>()),
                Array.Empty<PlatformCookWorkItem>(),
                PlatformBuildRuntimeFeatureManifest.Empty);

            PlatformBuildRequest request = CreateBuildRequest(manifest, outputRoot, workingRoot, generatedCoreRoot);
            Ps2PlatformAssetBuilder builder = new(new FakePs2NativeBuildExecutor());
            RecordingProgressReporter progressReporter = new();
            RecordingDiagnosticReporter diagnosticReporter = new();

            PlatformBuildReport report = await builder.BuildAsync(request, progressReporter, diagnosticReporter, CancellationToken.None);

            Assert.True(report.Succeeded, string.Join(Environment.NewLine, report.Diagnostics.Select(diagnostic => diagnostic.Message)));
            string discScenePath = Path.Combine(outputRoot, "disc", Ps2DiscPathResolver.ResolveDiscRelativePath("cooked/scenes/main.hasset"));
            using FileStream sceneStream = File.OpenRead(discScenePath);
            SceneAsset packagedSceneAsset = Assert.IsType<SceneAsset>(AssetSerializer.Deserialize(sceneStream));
            SceneAssetReference packagedTextureReference = Assert.Single(packagedSceneAsset.AssetReferences);
            Assert.Equal(rootedTexturePath, packagedTextureReference.RelativePath);
        } finally {
            Directory.SetCurrentDirectory(previousDirectory);

            if (Directory.Exists(workingRoot)) {
                Directory.Delete(workingRoot, true);
            }
        }
    }

    /// <summary>
    /// Verifies that the PS2 builder executes one editor-owned font-atlas texture work item into the declared runtime output path.
    /// </summary>
    [Fact]
    public async Task BuildAsync_WhenFontAtlasTextureCookWorkItemIsPresent_WritesPs2RuntimeTextureToDeclaredOutputPath() {
        string workingRoot = Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString("N"));
        string outputRoot = Path.Combine(workingRoot, "out");
        string stagingRoot = Path.Combine(workingRoot, "staging");
        string generatedCoreRoot = Path.Combine(workingRoot, "generated-core");
        string sceneOutputPath = Path.Combine(stagingRoot, "cooked", "scenes", "main.hasset");
        string sourceTexturePath = Path.Combine(workingRoot, "source", "body-atlas.png");
        string outputRelativePath = "cooked/fonts/body-atlas.ps2tex";

        Directory.CreateDirectory(Path.GetDirectoryName(sourceTexturePath)!);
        Directory.CreateDirectory(Path.GetDirectoryName(sceneOutputPath)!);
        Directory.CreateDirectory(stagingRoot);
        Directory.CreateDirectory(generatedCoreRoot);
        File.WriteAllBytes(sceneOutputPath, helengine.files.AssetSerializer.SerializeToBytes(new SceneAsset()));
        File.WriteAllBytes(sourceTexturePath, CreateSinglePixelPngBytes());
        File.WriteAllText(Path.Combine(generatedCoreRoot, "helengine_core_amalgamated.cpp"), "// generated");

        string previousDirectory = Directory.GetCurrentDirectory();
        try {
            Directory.SetCurrentDirectory(stagingRoot);

            Ps2PlatformAssetBuilder builder = new(new FakePs2NativeBuildExecutor());
            PlatformAssetCookCapabilityDefinition textureCapability = Assert.Single(
                builder.Definition.AssetCookCapabilities,
                capability => capability.SourceAssetKind == "font-atlas-texture");
            PlatformBuildManifest manifest = CreateManifestWithTextureWorkItem(
                sourceTexturePath,
                "font-atlas-texture",
                outputRelativePath,
                "runtime-texture:body-atlas",
                textureCapability.DefaultSerializedPlatformSettings);
            PlatformBuildRequest request = CreateBuildRequest(manifest, outputRoot, workingRoot, generatedCoreRoot);
            RecordingProgressReporter progressReporter = new();
            RecordingDiagnosticReporter diagnosticReporter = new();

            PlatformBuildReport report = await builder.BuildAsync(request, progressReporter, diagnosticReporter, CancellationToken.None);

            Assert.True(report.Succeeded);
            string stagedTexturePath = Path.Combine(request.WorkingRoot, "ps2-staging", "cooked", "fonts", "body-atlas.ps2tex");
            Assert.True(File.Exists(stagedTexturePath));
            using FileStream textureStream = File.OpenRead(stagedTexturePath);
            Ps2TextureAsset textureAsset = Assert.IsType<Ps2TextureAsset>(Ps2AssetSerializer.Deserialize(textureStream));
            Assert.True(textureAsset.Width > 0);
            Assert.True(textureAsset.Height > 0);
            Assert.Equal(Ps2TextureFormat.Indexed8, textureAsset.Format);
            Assert.Equal(Ps2TextureAlphaMode.Full, textureAsset.AlphaMode);
        } finally {
            Directory.SetCurrentDirectory(previousDirectory);

            if (Directory.Exists(workingRoot)) {
                Directory.Delete(workingRoot, true);
            }
        }
    }

    /// <summary>
    /// Verifies that the PS2 builder can resolve a font-atlas work item directly from a raw source font file.
    /// </summary>
    [Fact]
    public async Task BuildAsync_WhenFontAtlasTextureCookWorkItemUsesRawSourceFont_WritesPs2RuntimeTextureToDeclaredOutputPath() {
        string workingRoot = Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString("N"));
        string outputRoot = Path.Combine(workingRoot, "out");
        string stagingRoot = Path.Combine(workingRoot, "staging");
        string generatedCoreRoot = Path.Combine(workingRoot, "generated-core");
        string sceneOutputPath = Path.Combine(stagingRoot, "cooked", "scenes", "main.hasset");
        string sourceFontPath = ResolveInstalledWindowsFontPath();
        string outputRelativePath = "cooked/fonts/DemoDiscBody.ps2tex";

        Directory.CreateDirectory(Path.GetDirectoryName(sceneOutputPath)!);
        Directory.CreateDirectory(stagingRoot);
        Directory.CreateDirectory(generatedCoreRoot);
        File.WriteAllBytes(sceneOutputPath, helengine.files.AssetSerializer.SerializeToBytes(new SceneAsset()));
        File.WriteAllText(Path.Combine(generatedCoreRoot, "helengine_core_amalgamated.cpp"), "// generated");

        string previousDirectory = Directory.GetCurrentDirectory();
        try {
            Directory.SetCurrentDirectory(stagingRoot);

            Ps2PlatformAssetBuilder builder = new(new FakePs2NativeBuildExecutor());
            PlatformAssetCookCapabilityDefinition textureCapability = Assert.Single(
                builder.Definition.AssetCookCapabilities,
                capability => capability.SourceAssetKind == "font-atlas-texture");
            PlatformBuildManifest manifest = CreateManifestWithTextureWorkItem(
                sourceFontPath,
                "font-atlas-texture",
                outputRelativePath,
                "runtime-texture:body-atlas",
                textureCapability.DefaultSerializedPlatformSettings);
            PlatformBuildRequest request = CreateBuildRequest(manifest, outputRoot, workingRoot, generatedCoreRoot);
            RecordingProgressReporter progressReporter = new();
            RecordingDiagnosticReporter diagnosticReporter = new();

            PlatformBuildReport report = await builder.BuildAsync(request, progressReporter, diagnosticReporter, CancellationToken.None);

            Assert.True(report.Succeeded, string.Join(Environment.NewLine, report.Diagnostics.Select(diagnostic => diagnostic.Message)));
            string stagedTexturePath = Path.Combine(request.WorkingRoot, "ps2-staging", "cooked", "fonts", "DemoDiscBody.ps2tex");
            Assert.True(File.Exists(stagedTexturePath));
            using FileStream textureStream = File.OpenRead(stagedTexturePath);
            Ps2TextureAsset textureAsset = Assert.IsType<Ps2TextureAsset>(Ps2AssetSerializer.Deserialize(textureStream));
            Assert.True(textureAsset.Width > 0);
            Assert.True(textureAsset.Height > 0);
            Assert.Equal(Ps2TextureFormat.Indexed8, textureAsset.Format);
        } finally {
            Directory.SetCurrentDirectory(previousDirectory);

            if (Directory.Exists(workingRoot)) {
                Directory.Delete(workingRoot, true);
            }
        }
    }

    /// <summary>
    /// Verifies that the PS2 builder can resolve a font-atlas work item from one serialized generated texture asset staged by the editor.
    /// </summary>
    /// <param name="previousAuthoringFormat">Whether the source uses the supported version-25 authoring layout.</param>
    [Theory]
    [InlineData(false)]
    [InlineData(true)]
    public async Task BuildAsync_WhenFontAtlasTextureCookWorkItemUsesSerializedGeneratedTextureAsset_WritesPs2RuntimeTextureToDeclaredOutputPath(bool previousAuthoringFormat) {
        string workingRoot = Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString("N"));
        string outputRoot = Path.Combine(workingRoot, "out");
        string stagingRoot = Path.Combine(workingRoot, "staging");
        string generatedCoreRoot = Path.Combine(workingRoot, "generated-core");
        string sceneOutputPath = Path.Combine(stagingRoot, "cooked", "scenes", "main.hasset");
        string sourceTexturePath = Path.Combine(workingRoot, "source", "generated-font-atlas.hasset");
        string outputRelativePath = "cooked/fonts/default.ps2tex";

        Directory.CreateDirectory(Path.GetDirectoryName(sourceTexturePath)!);
        Directory.CreateDirectory(Path.GetDirectoryName(sceneOutputPath)!);
        Directory.CreateDirectory(stagingRoot);
        Directory.CreateDirectory(generatedCoreRoot);
        File.WriteAllBytes(sceneOutputPath, helengine.files.AssetSerializer.SerializeToBytes(new SceneAsset()));
        TextureAsset sourceTexture = new TextureAsset {
            Id = "generated/default-font-atlas",
            Width = 1,
            Height = 1,
            ColorFormat = TextureAssetColorFormat.Rgba32,
            AlphaPrecision = TextureAssetAlphaPrecision.Opaque,
            Colors = [255, 255, 255, 255],
            PaletteColors = Array.Empty<byte>()
        };
        if (previousAuthoringFormat) {
            using FileStream stream = File.Create(sourceTexturePath);
            helengine.files.EngineBinaryHeaderSerializer.Write(stream, new EngineBinaryHeader(EngineBinaryEndianness.LittleEndian, 25,
                helengine.files.EditorAssetBinarySerializer.FormatId, (ushort)EditorBinaryRecordKind.Asset, (ushort)EditorAssetBinaryValueKind.TextureAsset));
            using helengine.files.EngineBinaryWriter writer = helengine.files.EngineBinaryWriter.Create(stream, EngineBinaryEndianness.LittleEndian, true);
            writer.NumericPolicy = NumericPrecisionPolicy.Default;
            new helengine.files.TextureAssetPayloadSerializer().Write(writer, sourceTexture);
        } else {
            File.WriteAllBytes(sourceTexturePath, helengine.files.AssetSerializer.SerializeToBytes(sourceTexture));
        }
        File.WriteAllText(Path.Combine(generatedCoreRoot, "helengine_core_amalgamated.cpp"), "// generated");

        string previousDirectory = Directory.GetCurrentDirectory();
        try {
            Directory.SetCurrentDirectory(stagingRoot);

            Ps2PlatformAssetBuilder builder = new(new FakePs2NativeBuildExecutor());
            PlatformAssetCookCapabilityDefinition textureCapability = Assert.Single(
                builder.Definition.AssetCookCapabilities,
                capability => capability.SourceAssetKind == "font-atlas-texture");
            PlatformBuildManifest manifest = CreateManifestWithTextureWorkItem(
                sourceTexturePath,
                "font-atlas-texture",
                outputRelativePath,
                "runtime-texture:default-font-atlas",
                textureCapability.DefaultSerializedPlatformSettings);
            PlatformBuildRequest request = CreateBuildRequest(manifest, outputRoot, workingRoot, generatedCoreRoot);
            RecordingProgressReporter progressReporter = new();
            RecordingDiagnosticReporter diagnosticReporter = new();

            PlatformBuildReport report = await builder.BuildAsync(request, progressReporter, diagnosticReporter, CancellationToken.None);

            Assert.True(report.Succeeded, string.Join(Environment.NewLine, report.Diagnostics.Select(diagnostic => diagnostic.Message)));
            string stagedTexturePath = Path.Combine(request.WorkingRoot, "ps2-staging", "cooked", "fonts", "default.ps2tex");
            Assert.True(File.Exists(stagedTexturePath));
            using FileStream textureStream = File.OpenRead(stagedTexturePath);
            Ps2TextureAsset textureAsset = Assert.IsType<Ps2TextureAsset>(Ps2AssetSerializer.Deserialize(textureStream));
            Assert.True(textureAsset.Width > 0);
            Assert.True(textureAsset.Height > 0);
            Assert.Equal(Ps2TextureFormat.Indexed8, textureAsset.Format);
        } finally {
            Directory.SetCurrentDirectory(previousDirectory);

            if (Directory.Exists(workingRoot)) {
                Directory.Delete(workingRoot, true);
            }
        }
    }

    /// <summary>
    /// Verifies that one real editor-owned PS2 manifest emits texture work items and that the PS2 builder consumes them into PS2-native packaged outputs.
    /// </summary>
    [Fact]
    public async Task BuildAsync_WhenManifestComesFromEditorCookService_ConsumesPs2TextureWorkItemsAndPackagesPs2NativeOutputs() {
        string workingRoot = Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString("N"));
        string projectRoot = Path.Combine(workingRoot, "project");
        string buildRoot = Path.Combine(workingRoot, "editor-build");
        string outputRoot = Path.Combine(workingRoot, "out");
        string generatedCoreRoot = Path.Combine(workingRoot, "generated-core");
        string sceneId = "Scenes/Main.helen";
        string textureRelativePath = "Textures/Cube00.png";
        string fontRelativePath = "Fonts/Body.hefont";

        Directory.CreateDirectory(Path.Combine(projectRoot, "assets"));
        Directory.CreateDirectory(Path.Combine(projectRoot, "cache", "shader-cache"));
        Directory.CreateDirectory(buildRoot);
        Directory.CreateDirectory(generatedCoreRoot);
        File.WriteAllText(Path.Combine(generatedCoreRoot, "helengine_core_amalgamated.cpp"), "// generated");

        string textureSourcePath = ResolveProjectAssetPath(projectRoot, textureRelativePath);
        Directory.CreateDirectory(Path.GetDirectoryName(textureSourcePath)!);
        File.WriteAllBytes(textureSourcePath, CreateSinglePixelPngBytes());
        WritePackagedSourceFontAsset(projectRoot, fontRelativePath);
        WriteSceneAssetWithSpriteAndFont(projectRoot, sceneId, textureRelativePath, fontRelativePath);

        Ps2PlatformAssetBuilder builder = new(new FakePs2NativeBuildExecutor());
        PlatformBuildManifest manifest = InvokeEditorPlatformAssetCookServiceCook(projectRoot, buildRoot, builder.Definition, builder);
        PlatformCookWorkItem textureWorkItem = Assert.Single(
            manifest.PlatformCookWorkItems,
            workItem => string.Equals(workItem.SourceAssetKind, "texture", StringComparison.OrdinalIgnoreCase));
        PlatformCookWorkItem fontAtlasWorkItem = Assert.Single(
            manifest.PlatformCookWorkItems,
            workItem => string.Equals(workItem.SourceAssetKind, "font-atlas-texture", StringComparison.OrdinalIgnoreCase));

        string previousDirectory = Directory.GetCurrentDirectory();
        try {
            Directory.SetCurrentDirectory(buildRoot);

            PlatformBuildRequest request = CreateBuildRequest(manifest, outputRoot, workingRoot, generatedCoreRoot);
            RecordingProgressReporter progressReporter = new();
            RecordingDiagnosticReporter diagnosticReporter = new();

            PlatformBuildReport report = await builder.BuildAsync(request, progressReporter, diagnosticReporter, CancellationToken.None);

            Assert.True(report.Succeeded, string.Join(Environment.NewLine, report.Diagnostics.Select(diagnostic => diagnostic.Message)));

            using FileStream textureStream = File.OpenRead(ResolveRelativeOutputPathInDirectory(Path.Combine(workingRoot, "ps2-staging"), textureWorkItem.OutputRelativePath));
            Ps2TextureAsset runtimeTexture = Assert.IsType<Ps2TextureAsset>(Ps2AssetSerializer.Deserialize(textureStream));
            Assert.Equal(Ps2TextureFormat.Rgba32, runtimeTexture.Format);

            using FileStream fontAtlasStream = File.OpenRead(ResolveRelativeOutputPathInDirectory(Path.Combine(workingRoot, "ps2-staging"), fontAtlasWorkItem.OutputRelativePath));
            Ps2TextureAsset fontAtlasTexture = Assert.IsType<Ps2TextureAsset>(Ps2AssetSerializer.Deserialize(fontAtlasStream));
            Assert.Equal(Ps2TextureFormat.Indexed8, fontAtlasTexture.Format);

            PlatformBuildArtifact cookedFontArtifact = Assert.Single(
                manifest.CookedArtifacts,
                artifact => artifact.RelativePath.EndsWith(".hefont", StringComparison.OrdinalIgnoreCase));
            using FileStream cookedFontStream = File.OpenRead(ResolveRelativeOutputPathInDirectory(buildRoot, cookedFontArtifact.RelativePath));
            FontAsset cookedFont = helengine.files.FontAssetBinarySerializer.Deserialize(cookedFontStream);
            string expectedAtlasRuntimePath = helengine.baseplatform.Paths.PlatformPackagedAssetPathResolver.ResolveRuntimeReferencePath(
                builder.Definition.PlatformId,
                builder.Definition.RuntimeGenerationContract,
                fontAtlasWorkItem.OutputRelativePath);
            Assert.Equal(expectedAtlasRuntimePath, cookedFont.CookedAtlasTextureRelativePath);
            Assert.Null(cookedFont.SourceTextureAsset);

            string phaseMarkerPath = Path.Combine(outputRoot, "ps2-build-phase.txt");
            Assert.True(File.Exists(phaseMarkerPath));
            string phaseMarkers = File.ReadAllText(phaseMarkerPath);
            Assert.DoesNotContain("cooked asset paths rewritten", phaseMarkers, StringComparison.Ordinal);
        } finally {
            Directory.SetCurrentDirectory(previousDirectory);

            if (Directory.Exists(workingRoot)) {
                Directory.Delete(workingRoot, true);
            }
        }
    }

    /// <summary>
    /// Verifies that the PS2 lit material schemas expose one authored base-color field for project-side standard materials.
    /// </summary>
    [Fact]
    public void Definition_when_ps2_lit_material_schemas_are_exposed_includes_base_color_field() {
        Ps2PlatformAssetBuilder builder = new();

        PlatformMaterialSchemaDefinition simpleLitSchema = Assert.Single(
            builder.Definition.MaterialSchemas,
            schema => schema.SchemaId == Ps2MaterialSchemaIds.SimpleLitTextured);
        PlatformMaterialSchemaDefinition showcaseLitSchema = Assert.Single(
            builder.Definition.MaterialSchemas,
            schema => schema.SchemaId == Ps2MaterialSchemaIds.ShowcaseLitTextured);

        PlatformMaterialFieldDefinition simpleLitBaseColorField = Assert.Single(
            simpleLitSchema.Fields,
            field => field.FieldId == "base-color");
        PlatformMaterialFieldDefinition showcaseLitBaseColorField = Assert.Single(
            showcaseLitSchema.Fields,
            field => field.FieldId == "base-color");

        Assert.Equal(PlatformMaterialFieldKind.Color, simpleLitBaseColorField.FieldKind);
        Assert.Equal("#ffffff", simpleLitBaseColorField.DefaultValue);
        Assert.Equal(PlatformMaterialFieldKind.Color, showcaseLitBaseColorField.FieldKind);
        Assert.Equal("#ffffff", showcaseLitBaseColorField.DefaultValue);
    }

    [Fact]
    public void CookMaterial_when_using_ps2_simple_lit_schema_returns_ps2_material_asset() {
        Ps2PlatformAssetBuilder builder = new();

        PlatformMaterialCookResult result = builder.CookMaterial(new PlatformMaterialCookRequest(
            "Materials/Test.helmat",
            "Materials/Test.helmat",
            "ps2",
            "ps2-default",
            "ps2-standard-forward",
            "ps2-simple-lit-textured",
            new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase) {
                ["texture-relative-path"] = "cooked/textures/test.hasset",
                ["alpha-mode"] = "opaque",
                ["double-sided"] = "false",
                ["cast-shadows"] = "false",
                ["vertex-color-mode"] = "multiply"
            }, numericPolicy: global::helengine.NumericPrecisionPolicy.Default));

        Ps2MaterialAsset materialAsset = Assert.IsType<Ps2MaterialAsset>(Ps2AssetSerializer.DeserializeFromBytes(result.CookedMaterialBytes));
        Assert.Equal("ps2-standard-forward", materialAsset.RendererFamilyId);
        Assert.Equal(Ps2MaterialLightingMode.SimpleLit, materialAsset.LightingMode);
        Assert.Equal(Ps2MaterialAlphaMode.Opaque, materialAsset.AlphaMode);
        Assert.Equal(Ps2RenderClass.Opaque, materialAsset.RenderClass);
        Assert.Equal("cooked/textures/test.hasset", materialAsset.TextureRelativePath);
        Assert.False(materialAsset.DoubleSided);
        Assert.False(materialAsset.CastShadows);
        Assert.True(materialAsset.UseVertexColor);
        Assert.False(materialAsset.ExpensiveModeAllowed);
        Assert.Empty(result.ReferencedShaderDependencies);
    }

    /// <summary>
    /// Verifies that PS2 cooked lit materials preserve the authored base-color channels used by project-side standard materials.
    /// </summary>
    [Fact]
    public void CookMaterial_when_ps2_material_includes_base_color_persists_cooked_channels() {
        Ps2PlatformAssetBuilder builder = new();

        PlatformMaterialCookResult result = builder.CookMaterial(new PlatformMaterialCookRequest(
            "Materials/Test.helmat",
            "Materials/Test.helmat",
            "ps2",
            "ps2-default",
            "ps2-standard-forward",
            "ps2-simple-lit-textured",
            new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase) {
                ["texture-relative-path"] = "cooked/textures/test.hasset",
                ["alpha-mode"] = "opaque",
                ["double-sided"] = "false",
                ["cast-shadows"] = "false",
                ["vertex-color-mode"] = "multiply",
                ["base-color"] = "#FF4040FF"
            }, numericPolicy: global::helengine.NumericPrecisionPolicy.Default));

        Ps2MaterialAsset materialAsset = Assert.IsType<Ps2MaterialAsset>(Ps2AssetSerializer.DeserializeFromBytes(result.CookedMaterialBytes));
        Assert.Equal((byte)255, ReadByteField(materialAsset, "BaseColorR"));
        Assert.Equal((byte)64, ReadByteField(materialAsset, "BaseColorG"));
        Assert.Equal((byte)64, ReadByteField(materialAsset, "BaseColorB"));
        Assert.Equal((byte)255, ReadByteField(materialAsset, "BaseColorA"));
    }

    /// <summary>
    /// Verifies that textured PS2 materials rewrite generic imported cooked texture paths into PS2-safe disc-relative paths that the runtime texture loader can open directly.
    /// </summary>
    [Fact]
    public void CookMaterial_when_ps2_material_uses_imported_texture_rewrites_texture_path_to_ps2_disc_relative_path() {
        Ps2PlatformAssetBuilder builder = new();

        const string logicalImportedTexturePath = "cooked/imported/ff8a0f1fafe1f1c4989f73f39db8b800512e09e26439b011cb7afb0fed44dd5a";
        PlatformMaterialCookResult result = builder.CookMaterial(new PlatformMaterialCookRequest(
            "Materials/Test.helmat",
            "Materials/Test.helmat",
            "ps2",
            "ps2-default",
            "ps2-standard-forward",
            "ps2-simple-lit-textured",
            new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase) {
                ["texture-relative-path"] = logicalImportedTexturePath,
                ["alpha-mode"] = "opaque",
                ["double-sided"] = "false",
                ["cast-shadows"] = "false",
                ["vertex-color-mode"] = "multiply"
            }, numericPolicy: global::helengine.NumericPrecisionPolicy.Default));

        Ps2MaterialAsset materialAsset = Assert.IsType<Ps2MaterialAsset>(Ps2AssetSerializer.DeserializeFromBytes(result.CookedMaterialBytes));
        Assert.Equal(Ps2DiscPathResolver.ResolveDiscRelativePath(logicalImportedTexturePath), materialAsset.TextureRelativePath);
    }

    /// <summary>
    /// Verifies that standard-shader compatibility cooks preserve the builder-owned imported texture runtime path instead of the authored diffuse texture asset id field.
    /// </summary>
    [Fact]
    public void CookMaterial_when_standard_shader_uses_builder_owned_texture_relative_path_preserves_runtime_texture_path() {
        Ps2PlatformAssetBuilder builder = new();

        const string logicalImportedTexturePath = "cooked/imported/ff8a0f1fafe1f1c4989f73f39db8b800512e09e26439b011cb7afb0fed44dd5a";
        PlatformMaterialCookResult result = builder.CookMaterial(new PlatformMaterialCookRequest(
            "Materials/Test.helmat",
            "Materials/Test.helmat",
            "ps2",
            "ps2-default",
            "ps2-standard-forward",
            "standard-shader",
            new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase) {
                ["texture-id"] = string.Empty,
                ["texture-relative-path"] = logicalImportedTexturePath,
                ["casts-shadow"] = "true",
                ["receives-shadow"] = "true",
                ["base-color"] = "#FFFFFFFF"
            }, numericPolicy: global::helengine.NumericPrecisionPolicy.Default));

        Ps2MaterialAsset materialAsset = Assert.IsType<Ps2MaterialAsset>(Ps2AssetSerializer.DeserializeFromBytes(result.CookedMaterialBytes));
        Assert.Equal(Ps2DiscPathResolver.ResolveDiscRelativePath(logicalImportedTexturePath), materialAsset.TextureRelativePath);
    }

    /// <summary>
    /// Verifies that the PS2 cooker preserves the double-sided material flag and maps translucent materials into the transparent render class.
    /// </summary>
    [Fact]
    public void CookMaterial_when_using_ps2_showcase_schema_preserves_double_sided_flag() {
        Ps2PlatformAssetBuilder builder = new();

        PlatformMaterialCookResult result = builder.CookMaterial(new PlatformMaterialCookRequest(
            "Materials/Test.helmat",
            "Materials/Test.helmat",
            "ps2",
            "ps2-default",
            "ps2-standard-forward",
            "ps2-showcase-lit-textured",
            new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase) {
                ["texture-relative-path"] = "cooked/textures/test.hasset",
                ["alpha-mode"] = "alpha-blend",
                ["double-sided"] = "true",
                ["cast-shadows"] = "true",
                ["vertex-color-mode"] = "multiply",
                ["expensive-mode-allowed"] = "true",
                ["roughness"] = "0.22",
                ["specular-strength"] = "0.88",
                ["emissive-strength"] = "0.15"
            }, numericPolicy: global::helengine.NumericPrecisionPolicy.Default));

        Ps2MaterialAsset materialAsset = Assert.IsType<Ps2MaterialAsset>(Ps2AssetSerializer.DeserializeFromBytes(result.CookedMaterialBytes));
        Assert.Equal(Ps2MaterialAlphaMode.AlphaBlend, materialAsset.AlphaMode);
        Assert.Equal(Ps2RenderClass.Transparent, materialAsset.RenderClass);
        Assert.True(materialAsset.DoubleSided);
        Assert.True(materialAsset.CastShadows);
        Assert.True(materialAsset.ExpensiveModeAllowed);
        Assert.Equal(0.22f, materialAsset.Roughness);
        Assert.Equal(0.88f, materialAsset.SpecularStrength);
        Assert.Equal(0.15f, materialAsset.EmissiveStrength);
    }

    /// <summary>
    /// Verifies that alpha-test materials remain classified as a dedicated PS2 render class during cooking.
    /// </summary>
    [Fact]
    public void CookMaterial_when_using_ps2_simple_lit_schema_with_alpha_test_maps_to_alpha_test_render_class() {
        Ps2PlatformAssetBuilder builder = new();

        PlatformMaterialCookResult result = builder.CookMaterial(new PlatformMaterialCookRequest(
            "Materials/Test.helmat",
            "Materials/Test.helmat",
            "ps2",
            "ps2-default",
            "ps2-standard-forward",
            "ps2-simple-lit-textured",
            new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase) {
                ["texture-relative-path"] = "cooked/textures/test.hasset",
                ["alpha-mode"] = "alpha-test",
                ["double-sided"] = "false",
                ["cast-shadows"] = "false",
                ["vertex-color-mode"] = "multiply"
            }, numericPolicy: global::helengine.NumericPrecisionPolicy.Default));

        Ps2MaterialAsset materialAsset = Assert.IsType<Ps2MaterialAsset>(Ps2AssetSerializer.DeserializeFromBytes(result.CookedMaterialBytes));
        Assert.Equal(Ps2MaterialAlphaMode.AlphaTest, materialAsset.AlphaMode);
        Assert.Equal(Ps2RenderClass.AlphaTest, materialAsset.RenderClass);
        Assert.False(materialAsset.DoubleSided);
        Assert.False(materialAsset.CastShadows);
    }

    /// <summary>
    /// Verifies that the packed PS2 VU mesh payload expands indexed cube geometry into one qword-aligned triangle stream with position, normal, and texture-coordinate blocks.
    /// </summary>
    [Fact]
    public void CookPackedMesh_when_model_uses_indexed_cube_geometry_expands_triangle_stream_blocks() {
        ModelAsset cubeModelAsset = ModelUtils.GenerateCubeMesh(
            new float3(0f, 0f, 0f),
            new float3(1f, 1f, 1f));
        Ps2PackedMeshCooker cooker = new();

        byte[] packedBytes = cooker.Cook(cubeModelAsset);
        int expectedTriangleVertexCount;
        if (cubeModelAsset.Indices32 != null && cubeModelAsset.Indices32.Length > 0) {
            expectedTriangleVertexCount = cubeModelAsset.Indices32.Length;
        } else if (cubeModelAsset.Indices16 != null && cubeModelAsset.Indices16.Length > 0) {
            expectedTriangleVertexCount = cubeModelAsset.Indices16.Length;
        } else {
            expectedTriangleVertexCount = 0;
        }

        Assert.NotEmpty(packedBytes);
        Assert.Equal(0, packedBytes.Length % Ps2PackedMeshLayout.QwordSize);
        Assert.Equal(Ps2PackedMeshLayout.Version, BitConverter.ToUInt32(packedBytes, 0));

        int triangleVertexCount = BitConverter.ToInt32(packedBytes, 4);
        int positionBlockQwordOffset = BitConverter.ToInt32(packedBytes, 8);
        int normalBlockQwordOffset = BitConverter.ToInt32(packedBytes, 12);
        int texCoordBlockQwordOffset = BitConverter.ToInt32(packedBytes, 16);

        Assert.Equal(expectedTriangleVertexCount, triangleVertexCount);
        Assert.Equal(2, positionBlockQwordOffset);
        Assert.Equal(
            2 + triangleVertexCount,
            normalBlockQwordOffset);
        Assert.Equal(
            2 + (triangleVertexCount * 2),
            texCoordBlockQwordOffset);
    }

    /// <summary>
    /// Keeps position, normal and UV lanes at IEEE32 width when source vectors use configurable Real storage.
    /// </summary>
    [Fact]
    public void CookPackedMesh_WhenVectorsUseReal_PreservesIeee32QwordLanes() {
        using ModelAsset model = new() {
            Positions = [new float3(1.5, -2.25, 4)],
            Normals = [new float3(0.5, -1, 0)],
            TexCoords = [new float2(0.25, 0.75)],
            Indices16 = [0, 0, 0]
        };

        byte[] bytes = new Ps2PackedMeshCooker().Cook(model);

        Assert.Equal(176, bytes.Length);
        Assert.Equal(Convert.FromHexString("0000C03F000010C0000080400000803F"), bytes[32..48]);
        Assert.Equal(Convert.FromHexString("0000003F000080BF0000000000000000"), bytes[80..96]);
        Assert.Equal(Convert.FromHexString("0000803E0000403F0000000000000000"), bytes[128..144]);
    }

    [Fact]
    public async Task BuildAsync_WhenGivenGeneratedCoreAndCookedArtifacts_ProducesElfAndCookedTree() {
        string workingRoot = Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString("N"));
        string outputRoot = Path.Combine(workingRoot, "out");
        string stagingRoot = Path.Combine(workingRoot, "staging");
        string generatedCoreRoot = Path.Combine(workingRoot, "generated-core");
        string sceneOutputPath = Path.Combine(stagingRoot, "cooked", "scenes", "main.hasset");
        string secondSceneOutputPath = Path.Combine(stagingRoot, "cooked", "scenes", "rendering", "directional_shadow_plaza.hasset");
        string modelOutputPath = Path.Combine(stagingRoot, "cooked", "imported", "box_a.hasset");

        Directory.CreateDirectory(Path.GetDirectoryName(sceneOutputPath)!);
        Directory.CreateDirectory(Path.GetDirectoryName(secondSceneOutputPath)!);
        Directory.CreateDirectory(Path.GetDirectoryName(modelOutputPath)!);
        Directory.CreateDirectory(generatedCoreRoot);
        File.WriteAllBytes(sceneOutputPath, helengine.files.AssetSerializer.SerializeToBytes(new SceneAsset()));
        File.WriteAllBytes(secondSceneOutputPath, helengine.files.AssetSerializer.SerializeToBytes(new SceneAsset()));
        File.WriteAllBytes(modelOutputPath, BuildSerializedCubeModelBytes());
        File.WriteAllText(Path.Combine(generatedCoreRoot, "helengine_core_amalgamated.cpp"), "// generated");

        string previousDirectory = Directory.GetCurrentDirectory();
        try {
            Directory.SetCurrentDirectory(stagingRoot);

            PlatformBuildManifest manifest = new(
                3,
                "project",
                "1.0.0",
                "1.0.0",
                "ps2",
                "1.0.0",
                "Scenes/Main.helen",
                [
                    new PlatformBuildScene(
                        "Scenes/Main.helen",
                        "Main",
                        "cooked/scenes/main.hasset",
                        [],
                        [
                            new KeyValuePair<string, string>("cooked-relative-path", "cooked/scenes/main.hasset")
                        ]),
                    new PlatformBuildScene(
                        "Scenes/Rendering/DirectionalShadowPlaza.helen",
                        "DirectionalShadowPlaza",
                        "cooked/scenes/rendering/directional_shadow_plaza.hasset",
                        [],
                        [
                            new KeyValuePair<string, string>("cooked-relative-path", "cooked/scenes/rendering/directional_shadow_plaza.hasset")
                        ])
                ],
                Array.Empty<PlatformBuildAsset>(),
                [
                    new PlatformBuildArtifact("cooked/scenes/main.hasset", "scene:main", "sha256:scene", "scene", "shared"),
                    new PlatformBuildArtifact("cooked/scenes/rendering/directional_shadow_plaza.hasset", "scene:plaza", "sha256:scene2", "scene", "shared"),
                    new PlatformBuildArtifact("cooked/imported/box_a.hasset", "model:box_a", "sha256:model", "model", "shared")
                ],
                Array.Empty<PlatformBuildCodeModule>(),
                Array.Empty<PlatformArtifactPlacement>(),
                new PlatformContainerWritePlan("ps2-disc-layout", Array.Empty<PlatformContainerArtifact>()),
                Array.Empty<PlatformCookWorkItem>(),
                PlatformBuildRuntimeFeatureManifest.Empty);

            PlatformBuildRequest request = new(
                manifest,
                [new PlatformBuildTargetVariant("ps2-default", "ps2", "ps2", "ps2-default")],
                [new PlatformCookProfile(
                    "ps2-default",
                    "PS2 Default",
                    new PlatformCookProfileCapabilities(
                        "ps2",
                        "raw",
                        "pcm",
                        "ps2-scene-v1",
                        PlatformSerializationEndianness.LittleEndian))],
                outputRoot,
                Path.Combine(workingRoot, "tmp"),
                selectedBuildProfileId: "ps2-default",
                selectedGraphicsProfileId: Ps2TestGraphicsSelection.ProfileId,
                selectedCodegenProfileId: "default",
                selectedBuildOptionValues: new Dictionary<string, string>(),
                selectedGraphicsOptionValues: Ps2TestGraphicsSelection.CreateOptionValues("ntsc-640x448i"),
                selectedCodegenOptionValues: new Dictionary<string, string>(),
                generatedCoreCppRootPath: generatedCoreRoot,
                selectedMediaProfileId: "ps2-install-tree",
                selectedStorageProfileId: "disc-layout");

            FakePs2NativeBuildExecutor nativeBuildExecutor = new();
            Ps2PlatformAssetBuilder builder = new(nativeBuildExecutor);
            RecordingProgressReporter progressReporter = new();
            RecordingDiagnosticReporter diagnosticReporter = new();

            PlatformBuildReport report = await builder.BuildAsync(request, progressReporter, diagnosticReporter, CancellationToken.None);

            Assert.True(report.Succeeded);
            Assert.Empty(diagnosticReporter.Diagnostics);
            Assert.Equal(3, progressReporter.Updates.Count);
            Assert.True(File.Exists(Path.Combine(outputRoot, "disc", "SYSTEM.CNF")));
            Assert.True(File.Exists(Path.Combine(outputRoot, "disc", Ps2BuildWorkspace.DiscExecutableFileName)));
            Assert.True(File.Exists(Path.Combine(outputRoot, "disc", Ps2DiscPathResolver.ResolveDiscRelativePath("cooked/scenes/main.hasset"))));
            Assert.True(File.Exists(Path.Combine(outputRoot, "disc", Ps2DiscPathResolver.ResolveDiscRelativePath("cooked/scenes/rendering/directional_shadow_plaza.hasset"))));
            Assert.True(File.Exists(Path.Combine(outputRoot, "disc", Ps2DiscPathResolver.ResolveDiscRelativePath("cooked/imported/box_a.phm"))));
            Assert.True(File.Exists(Path.Combine(outputRoot, "game.iso")));
            Assert.True(File.Exists(Path.Combine(generatedCoreRoot, "runtime", "runtime_ps2_asset_path_manifest.hpp")));
            Assert.True(File.Exists(Path.Combine(generatedCoreRoot, "runtime", "runtime_ps2_asset_path_manifest.cpp")));
            Assert.True(File.Exists(Path.Combine(generatedCoreRoot, "runtime", "runtime_scene_catalog_manifest.hpp")));
            Assert.True(File.Exists(Path.Combine(generatedCoreRoot, "runtime", "runtime_scene_catalog_manifest.cpp")));
            Assert.True(File.Exists(Path.Combine(generatedCoreRoot, "runtime", Ps2RuntimePlatformInfoHeaderWriter.HeaderFileName)));
            Assert.False(File.Exists(Path.Combine(workingRoot, "tmp", "ps2-build-manifest.json")));
            string runtimeManifestSource = File.ReadAllText(Path.Combine(generatedCoreRoot, "runtime", "runtime_ps2_asset_path_manifest.cpp"));
            string runtimeSceneCatalogSource = File.ReadAllText(Path.Combine(generatedCoreRoot, "runtime", "runtime_scene_catalog_manifest.cpp"));
            Assert.Contains("he_get_runtime_ps2_startup_scene_path", runtimeManifestSource, StringComparison.Ordinal);
            Assert.Contains("he_get_runtime_ps2_asset_physical_path", runtimeManifestSource, StringComparison.Ordinal);
            Assert.Contains("RuntimePs2LogicalPathsEqual", runtimeManifestSource, StringComparison.Ordinal);
            Assert.Contains("cdrom0:\\\\COOKED\\\\SCENES\\\\MAIN.HAS;1", runtimeManifestSource, StringComparison.Ordinal);
            Assert.Contains("\"cooked/imported/box_a.phm\"", runtimeManifestSource, StringComparison.Ordinal);
            Assert.Contains("he_runtime_scene_catalog_entries", runtimeSceneCatalogSource, StringComparison.Ordinal);
            Assert.Contains("\"Scenes/Rendering/DirectionalShadowPlaza.helen\"", runtimeSceneCatalogSource, StringComparison.Ordinal);
            Assert.Equal(2, runtimeSceneCatalogSource.Split(new[] { "cdrom0:\\\\COOKED\\\\SCENES\\\\" }, StringSplitOptions.None).Length - 1);
            Assert.Equal(generatedCoreRoot, nativeBuildExecutor.LastWorkspace.GeneratedCoreRootPath);
            Assert.True(nativeBuildExecutor.PackageIsoCalled);
        } finally {
            try {
                Directory.SetCurrentDirectory(previousDirectory);
            } catch {
            }

            try {
                if (Directory.Exists(workingRoot)) {
                    Directory.Delete(workingRoot, recursive: true);
                }
            } catch {
            }
        }
    }

    /// <summary>
    /// Verifies that PS2 builds emit one PS2-owned cooked model asset containing the qword-aligned packed mesh payload without staging the generic model asset beside it.
    /// </summary>
    [Fact]
    public async Task BuildAsync_WhenSceneContainsOpaqueCube_EmbedsVuPackedMeshBytesInsideCookedModelAsset() {
        string workingRoot = Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString("N"));
        string outputRoot = Path.Combine(workingRoot, "out");
        string stagingRoot = Path.Combine(workingRoot, "staging");
        string generatedCoreRoot = Path.Combine(workingRoot, "generated-core");
        string sceneOutputPath = Path.Combine(stagingRoot, "cooked", "scenes", "main.hasset");
        string modelOutputPath = Path.Combine(stagingRoot, "cooked", "engine", "models", "cube.hasset");

        Directory.CreateDirectory(Path.GetDirectoryName(sceneOutputPath)!);
        Directory.CreateDirectory(Path.GetDirectoryName(modelOutputPath)!);
        Directory.CreateDirectory(generatedCoreRoot);

        SceneAsset sceneAsset = new() {
            RootEntities = [
                new SceneEntityAsset {
                    Components = [
                        new SceneComponentAssetRecord {
                            ComponentTypeId = "helengine.MeshComponent",
                            ComponentIndex = 0,
                            Payload = BuildMeshComponentPayloadVersion2("cooked/engine/models/cube.hasset", Array.Empty<string>())
                        }
                    ]
                }
            ]
        };
        ModelAsset cubeModelAsset = ModelUtils.GenerateCubeMesh(
            new float3(0f, 0f, 0f),
            new float3(1f, 1f, 1f));

        File.WriteAllBytes(sceneOutputPath, helengine.files.AssetSerializer.SerializeToBytes(sceneAsset));
        File.WriteAllBytes(modelOutputPath, helengine.files.AssetSerializer.SerializeToBytes(cubeModelAsset));
        File.WriteAllText(Path.Combine(generatedCoreRoot, "helengine_core_amalgamated.cpp"), "// generated");

        string previousDirectory = Directory.GetCurrentDirectory();
        try {
            Directory.SetCurrentDirectory(stagingRoot);

            PlatformBuildManifest manifest = new(
                3,
                "project",
                "1.0.0",
                "1.0.0",
                "ps2",
                "1.0.0",
                "Scenes/Main.helen",
                [
                    new PlatformBuildScene(
                        "Scenes/Main.helen",
                        "Main",
                        "cooked/scenes/main.hasset",
                        [],
                        [
                            new KeyValuePair<string, string>("cooked-relative-path", "cooked/scenes/main.hasset")
                        ])
                ],
                Array.Empty<PlatformBuildAsset>(),
                [
                    new PlatformBuildArtifact("cooked/scenes/main.hasset", "scene:main", "sha256:scene", "scene", "shared"),
                    new PlatformBuildArtifact("cooked/engine/models/cube.hasset", "model:cube", "sha256:model", "model", "shared")
                ],
                Array.Empty<PlatformBuildCodeModule>(),
                Array.Empty<PlatformArtifactPlacement>(),
                new PlatformContainerWritePlan("ps2-disc-layout", Array.Empty<PlatformContainerArtifact>()),
                Array.Empty<PlatformCookWorkItem>(),
                PlatformBuildRuntimeFeatureManifest.Empty);

            PlatformBuildRequest request = new(
                manifest,
                [new PlatformBuildTargetVariant("ps2-default", "ps2", "ps2", "ps2-default")],
                [new PlatformCookProfile(
                    "ps2-default",
                    "PS2 Default",
                    new PlatformCookProfileCapabilities(
                        "ps2",
                        "raw",
                        "pcm",
                        "ps2-scene-v1",
                        PlatformSerializationEndianness.LittleEndian))],
                outputRoot,
                Path.Combine(workingRoot, "tmp"),
                selectedBuildProfileId: "ps2-default",
                selectedGraphicsProfileId: Ps2TestGraphicsSelection.ProfileId,
                selectedCodegenProfileId: "default",
                selectedBuildOptionValues: new Dictionary<string, string>(),
                selectedGraphicsOptionValues: Ps2TestGraphicsSelection.CreateOptionValues("ntsc-640x448i"),
                selectedCodegenOptionValues: new Dictionary<string, string>(),
                generatedCoreCppRootPath: generatedCoreRoot,
                selectedMediaProfileId: "ps2-install-tree",
                selectedStorageProfileId: "disc-layout");

            FakePs2NativeBuildExecutor nativeBuildExecutor = new();
            Ps2PlatformAssetBuilder builder = new(nativeBuildExecutor);
            RecordingProgressReporter progressReporter = new();
            RecordingDiagnosticReporter diagnosticReporter = new();

            PlatformBuildReport report = await builder.BuildAsync(request, progressReporter, diagnosticReporter, CancellationToken.None);

            Assert.True(report.Succeeded);
            Assert.Empty(diagnosticReporter.Diagnostics);

            string stagedSourceModelPath = Path.Combine(request.WorkingRoot, "ps2-staging", "cooked", "engine", "models", "cube.hasset");
            string stagedModelPath = Path.Combine(request.WorkingRoot, "ps2-staging", "cooked", "engine", "models", "cube.phm");
            Assert.True(File.Exists(stagedModelPath));
            Assert.False(File.Exists(stagedSourceModelPath));

            Ps2ModelAsset stagedModelAsset;
            using (FileStream modelStream = File.OpenRead(stagedModelPath)) {
                stagedModelAsset = Assert.IsType<Ps2ModelAsset>(Ps2AssetSerializer.Deserialize(modelStream));
            }
            Assert.NotNull(stagedModelAsset.PackedMeshBytes);
            Assert.NotEmpty(stagedModelAsset.PackedMeshBytes);
            Assert.Equal(0, stagedModelAsset.PackedMeshBytes.Length % 16);

            string discSourceModelPath = Path.Combine(outputRoot, "disc", Ps2DiscPathResolver.ResolveDiscRelativePath("cooked/engine/models/cube.hasset"));
            string discModelPath = Path.Combine(outputRoot, "disc", Ps2DiscPathResolver.ResolveDiscRelativePath("cooked/engine/models/cube.phm"));
            Assert.True(File.Exists(discModelPath));
            Assert.False(File.Exists(discSourceModelPath));

            Ps2ModelAsset discModelAsset;
            using (FileStream discModelStream = File.OpenRead(discModelPath)) {
                discModelAsset = Assert.IsType<Ps2ModelAsset>(Ps2AssetSerializer.Deserialize(discModelStream));
            }
            Assert.NotNull(discModelAsset.PackedMeshBytes);
            Assert.NotEmpty(discModelAsset.PackedMeshBytes);
            Assert.Equal(0, discModelAsset.PackedMeshBytes.Length % 16);
        } finally {
            try {
                Directory.SetCurrentDirectory(previousDirectory);
            } catch {
            }

            try {
                if (Directory.Exists(workingRoot)) {
                    Directory.Delete(workingRoot, recursive: true);
                }
            } catch {
            }
        }
    }

    /// <summary>
    /// Verifies that the ISO packaging command opts into ISO9660 level 2 so the staged boot filename remains addressable by the PS2 BIOS.
    /// </summary>
    [Fact]
    public void CreatePackageIsoArguments_WhenUsingHelengineBootFilename_UsesIsoLevel2() {
        string outputRootPath = Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString("N"));
        Ps2BuildWorkspace workspace = new(
            "C:\\repo",
            "C:\\repo\\staging",
            "C:\\generated-core",
            outputRootPath,
            "C:\\private-artifacts",
            "C:\\repo\\build\\helengine_ps2.elf");

        IReadOnlyList<string> arguments = Ps2NativeBuildExecutor.CreatePackageIsoArguments(workspace);

        Assert.Contains("-iso-level", arguments);
        Assert.Contains("2", arguments);
        Assert.Equal("/export/disc", arguments[^1]);
    }

    [Fact]
    public async Task BuildAsync_WhenPackagedSceneAndMaterialUseRootedRuntimePaths_PreservesThem() {
        string workingRoot = Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString("N"));
        string outputRoot = Path.Combine(workingRoot, "out");
        string stagingRoot = Path.Combine(workingRoot, "staging");
        string generatedCoreRoot = Path.Combine(workingRoot, "generated-core");
        string sceneOutputPath = Path.Combine(stagingRoot, "cooked", "scenes", "main.hasset");
        string fontOutputPath = Path.Combine(stagingRoot, "cooked", "fonts", "DemoDiscBody.hefont");
        string materialOutputPath = Path.Combine(stagingRoot, "cooked", "materials", "menu.hasset");
        string textureOutputPath = Path.Combine(stagingRoot, "cooked", "textures", "test.hasset");
        string modelOutputPath = Path.Combine(stagingRoot, "cooked", "imported", "box_a.hasset");

        Directory.CreateDirectory(Path.GetDirectoryName(sceneOutputPath)!);
        Directory.CreateDirectory(Path.GetDirectoryName(fontOutputPath)!);
        Directory.CreateDirectory(Path.GetDirectoryName(materialOutputPath)!);
        Directory.CreateDirectory(Path.GetDirectoryName(textureOutputPath)!);
        Directory.CreateDirectory(Path.GetDirectoryName(modelOutputPath)!);
        Directory.CreateDirectory(generatedCoreRoot);

        string rootedFontPath = @"cdrom0:\COOKED\FONTS\DEMODISCBODY.HEFONT;1";
        string rootedMaterialPath = @"cdrom0:\COOKED\MATERIALS\MENU.HAS;1";
        string rootedModelPath = @"cdrom0:\COOKED\IMPORTED\BOX_A.PHM;1";
        string rootedTexturePath = @"cdrom0:\COOKED\TEXTURES\TEST.HAS;1";

        SceneAsset sceneAsset = new() {
            RootEntities = [
                new SceneEntityAsset {
                    Components = [
                        new SceneComponentAssetRecord {
                            ComponentTypeId = "helengine.TextComponent",
                            ComponentIndex = 0,
                            Payload = BuildTextComponentPayload(rootedFontPath)
                        },
                        new SceneComponentAssetRecord {
                            ComponentTypeId = "helengine.MeshComponent",
                            ComponentIndex = 1,
                            Payload = BuildMeshComponentPayloadVersion2(
                                rootedModelPath,
                                [rootedMaterialPath])
                        }
                    ]
                }
            ],
            AssetReferences = [
                CreateSceneReference(SceneAssetReferenceSourceKind.FileSystem, rootedFontPath, string.Empty, string.Empty),
                CreateSceneReference(SceneAssetReferenceSourceKind.FileSystem, rootedMaterialPath, string.Empty, string.Empty)
            ]
        };
        Ps2MaterialAsset materialAsset = new() {
            TextureRelativePath = rootedTexturePath
        };

        File.WriteAllBytes(sceneOutputPath, helengine.files.AssetSerializer.SerializeToBytes(sceneAsset));
        File.WriteAllText(fontOutputPath, "font payload");
        File.WriteAllBytes(materialOutputPath, Ps2AssetSerializer.SerializeToBytes(materialAsset));
        File.WriteAllBytes(textureOutputPath, BuildSerializedPs2TextureAssetBytes());
        File.WriteAllBytes(modelOutputPath, BuildSerializedCubeModelBytes());
        File.WriteAllText(Path.Combine(generatedCoreRoot, "helengine_core_amalgamated.cpp"), "// generated");

        string previousDirectory = Directory.GetCurrentDirectory();
        try {
            Directory.SetCurrentDirectory(stagingRoot);

            PlatformBuildManifest manifest = new(
                3,
                "project",
                "1.0.0",
                "1.0.0",
                "ps2",
                "1.0.0",
                "Scenes/Main.helen",
                [
                    new PlatformBuildScene(
                        "Scenes/Main.helen",
                        "Main",
                        "cooked/scenes/main.hasset",
                        [],
                        [
                            new KeyValuePair<string, string>("cooked-relative-path", "cooked/scenes/main.hasset")
                        ])
                ],
                Array.Empty<PlatformBuildAsset>(),
                [
                    new PlatformBuildArtifact("cooked/scenes/main.hasset", "scene:main", "sha256:scene", "scene", "shared"),
                    new PlatformBuildArtifact("cooked/fonts/DemoDiscBody.hefont", "font:body", "sha256:font", "font", "shared"),
                    new PlatformBuildArtifact("cooked/materials/menu.hasset", "material:menu", "sha256:material", "material", "shared"),
                    new PlatformBuildArtifact("cooked/textures/test.hasset", "texture:test", "sha256:texture", "asset", "shared"),
                    new PlatformBuildArtifact("cooked/imported/box_a.hasset", "model:box_a", "sha256:model", "model", "shared")
                ],
                Array.Empty<PlatformBuildCodeModule>(),
                Array.Empty<PlatformArtifactPlacement>(),
                new PlatformContainerWritePlan("ps2-disc-layout", Array.Empty<PlatformContainerArtifact>()),
                Array.Empty<PlatformCookWorkItem>(),
                PlatformBuildRuntimeFeatureManifest.Empty);

            PlatformBuildRequest request = new(
                manifest,
                [new PlatformBuildTargetVariant("ps2-default", "ps2", "ps2", "ps2-default")],
                [new PlatformCookProfile(
                    "ps2-default",
                    "PS2 Default",
                    new PlatformCookProfileCapabilities(
                        "ps2",
                        "raw",
                        "pcm",
                        "ps2-scene-v1",
                        PlatformSerializationEndianness.LittleEndian))],
                outputRoot,
                Path.Combine(workingRoot, "tmp"),
                selectedBuildProfileId: "ps2-default",
                selectedGraphicsProfileId: Ps2TestGraphicsSelection.ProfileId,
                selectedCodegenProfileId: "default",
                selectedBuildOptionValues: new Dictionary<string, string>(),
                selectedGraphicsOptionValues: Ps2TestGraphicsSelection.CreateOptionValues("ntsc-640x448i"),
                selectedCodegenOptionValues: new Dictionary<string, string>(),
                generatedCoreCppRootPath: generatedCoreRoot,
                selectedMediaProfileId: "ps2-install-tree",
                selectedStorageProfileId: "disc-layout");

            FakePs2NativeBuildExecutor nativeBuildExecutor = new();
            Ps2PlatformAssetBuilder builder = new(nativeBuildExecutor);
            RecordingProgressReporter progressReporter = new();
            RecordingDiagnosticReporter diagnosticReporter = new();

            PlatformBuildReport report = await builder.BuildAsync(request, progressReporter, diagnosticReporter, CancellationToken.None);

            Assert.True(report.Succeeded);
            Assert.Empty(diagnosticReporter.Diagnostics);

            string discScenePath = Path.Combine(outputRoot, "disc", Ps2DiscPathResolver.ResolveDiscRelativePath("cooked/scenes/main.hasset"));
            string discMaterialPath = Path.Combine(outputRoot, "disc", Ps2DiscPathResolver.ResolveDiscRelativePath("cooked/materials/menu.hasset"));
            SceneAsset packagedSceneAsset;
            using (FileStream sceneStream = File.OpenRead(discScenePath)) {
                packagedSceneAsset = Assert.IsType<SceneAsset>(AssetSerializer.Deserialize(sceneStream));
            }

            Assert.Equal(rootedFontPath, packagedSceneAsset.AssetReferences[0].RelativePath);
            Assert.Equal(rootedMaterialPath, packagedSceneAsset.AssetReferences[1].RelativePath);

            SceneAssetReference textFontReference = ReadTextFontReference(packagedSceneAsset.RootEntities[0].Components[0]);
            Assert.Equal(rootedFontPath, textFontReference.RelativePath);

            ReadMeshReferencesVersion2(packagedSceneAsset.RootEntities[0].Components[1], out SceneAssetReference modelReference, out SceneAssetReference[] meshMaterialReferences, out byte renderOrder3D);
            Assert.Equal(rootedModelPath, modelReference.RelativePath);
            SceneAssetReference meshMaterialReference = Assert.Single(meshMaterialReferences);
            Assert.Equal(rootedMaterialPath, meshMaterialReference.RelativePath);
            Assert.Equal(0, renderOrder3D);

            Ps2MaterialAsset packagedMaterialAsset;
            using (FileStream materialStream = File.OpenRead(discMaterialPath)) {
                packagedMaterialAsset = Assert.IsType<Ps2MaterialAsset>(Ps2AssetSerializer.Deserialize(materialStream));
            }

            Assert.Equal(rootedTexturePath, packagedMaterialAsset.TextureRelativePath);
        } finally {
            try {
                Directory.SetCurrentDirectory(previousDirectory);
            } catch {
            }

            try {
                if (Directory.Exists(workingRoot)) {
                    Directory.Delete(workingRoot, recursive: true);
                }
            } catch {
            }
        }
    }

    [Fact(Skip = "PS2 builder no longer rewrites packaged asset references. Editor packaging owns rooted runtime paths.")]
    public async Task BuildAsync_WhenGeneratedMeshReferencesUseLogicalPaths_RewritesGeneratedModelAndMaterialPathsToPhysicalDiscPaths() {
        string workingRoot = Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString("N"));
        string outputRoot = Path.Combine(workingRoot, "out");
        string stagingRoot = Path.Combine(workingRoot, "staging");
        string generatedCoreRoot = Path.Combine(workingRoot, "generated-core");
        string sceneOutputPath = Path.Combine(stagingRoot, "cooked", "scenes", "main.hasset");
        string materialOutputPath = Path.Combine(stagingRoot, "cooked", "engine", "materials", "standard.hasset");
        string modelOutputPath = Path.Combine(stagingRoot, "cooked", "engine", "models", "cube.hasset");

        Directory.CreateDirectory(Path.GetDirectoryName(sceneOutputPath)!);
        Directory.CreateDirectory(Path.GetDirectoryName(materialOutputPath)!);
        Directory.CreateDirectory(Path.GetDirectoryName(modelOutputPath)!);
        Directory.CreateDirectory(generatedCoreRoot);

        SceneAsset sceneAsset = new() {
            RootEntities = [
                new SceneEntityAsset {
                    Components = [
                        new SceneComponentAssetRecord {
                            ComponentTypeId = "helengine.MeshComponent",
                            ComponentIndex = 0,
                            Payload = BuildMeshComponentPayloadVersion2(
                                CreateSceneReference(
                                    SceneAssetReferenceSourceKind.Generated,
                                    "cooked/engine/models/cube.hasset",
                                    "engine",
                                    "engine:model:cube"),
                                [
                                    CreateSceneReference(
                                        SceneAssetReferenceSourceKind.Generated,
                                        "cooked/engine/materials/standard.hasset",
                                        "engine",
                                        "engine:material:standard")
                                ])
                        }
                    ]
                }
            ],
            AssetReferences = [
                CreateSceneReference(
                    SceneAssetReferenceSourceKind.Generated,
                    "cooked/engine/models/cube.hasset",
                    "engine",
                    "engine:model:cube"),
                CreateSceneReference(
                    SceneAssetReferenceSourceKind.Generated,
                    "cooked/engine/materials/standard.hasset",
                    "engine",
                    "engine:material:standard")
            ]
        };
        ModelAsset cubeModelAsset = ModelUtils.GenerateCubeMesh(
            new float3(0f, 0f, 0f),
            new float3(1f, 1f, 1f));
        Ps2MaterialAsset materialAsset = new() {
            RendererFamilyId = "ps2-standard-forward",
            AlphaMode = Ps2MaterialAlphaMode.Opaque,
            RenderClass = Ps2RenderClass.Opaque,
            LightingMode = Ps2MaterialLightingMode.SimpleLit,
            BaseColorR = 0xFF,
            BaseColorG = 0xFF,
            BaseColorB = 0xFF,
            BaseColorA = 0xFF,
            TextureRelativePath = string.Empty
        };

        File.WriteAllBytes(sceneOutputPath, helengine.files.AssetSerializer.SerializeToBytes(sceneAsset));
        File.WriteAllBytes(modelOutputPath, helengine.files.AssetSerializer.SerializeToBytes(cubeModelAsset));
        File.WriteAllBytes(materialOutputPath, Ps2AssetSerializer.SerializeToBytes(materialAsset));
        File.WriteAllText(Path.Combine(generatedCoreRoot, "helengine_core_amalgamated.cpp"), "// generated");

        string previousDirectory = Directory.GetCurrentDirectory();
        try {
            Directory.SetCurrentDirectory(stagingRoot);

            PlatformBuildManifest manifest = new(
                3,
                "project",
                "1.0.0",
                "1.0.0",
                "ps2",
                "1.0.0",
                "Scenes/Main.helen",
                [
                    new PlatformBuildScene(
                        "Scenes/Main.helen",
                        "Main",
                        "cooked/scenes/main.hasset",
                        [],
                        [
                            new KeyValuePair<string, string>("cooked-relative-path", "cooked/scenes/main.hasset")
                        ])
                ],
                Array.Empty<PlatformBuildAsset>(),
                [
                    new PlatformBuildArtifact("cooked/scenes/main.hasset", "scene:main", "sha256:scene", "scene", "shared"),
                    new PlatformBuildArtifact("cooked/engine/materials/standard.hasset", "material:standard", "sha256:material", "material", "shared"),
                    new PlatformBuildArtifact("cooked/engine/models/cube.hasset", "model:cube", "sha256:model", "model", "shared")
                ],
                Array.Empty<PlatformBuildCodeModule>(),
                Array.Empty<PlatformArtifactPlacement>(),
                new PlatformContainerWritePlan("ps2-disc-layout", Array.Empty<PlatformContainerArtifact>()),
                Array.Empty<PlatformCookWorkItem>(),
                PlatformBuildRuntimeFeatureManifest.Empty);

            PlatformBuildRequest request = new(
                manifest,
                [new PlatformBuildTargetVariant("ps2-default", "ps2", "ps2", "ps2-default")],
                [new PlatformCookProfile(
                    "ps2-default",
                    "PS2 Default",
                    new PlatformCookProfileCapabilities(
                        "ps2",
                        "raw",
                        "pcm",
                        "ps2-scene-v1",
                        PlatformSerializationEndianness.LittleEndian))],
                outputRoot,
                Path.Combine(workingRoot, "tmp"),
                selectedBuildProfileId: "ps2-default",
                selectedGraphicsProfileId: Ps2TestGraphicsSelection.ProfileId,
                selectedCodegenProfileId: "default",
                selectedBuildOptionValues: new Dictionary<string, string>(),
                selectedGraphicsOptionValues: Ps2TestGraphicsSelection.CreateOptionValues("ntsc-640x448i"),
                selectedCodegenOptionValues: new Dictionary<string, string>(),
                generatedCoreCppRootPath: generatedCoreRoot,
                selectedMediaProfileId: "ps2-install-tree",
                selectedStorageProfileId: "disc-layout");

            FakePs2NativeBuildExecutor nativeBuildExecutor = new();
            Ps2PlatformAssetBuilder builder = new(nativeBuildExecutor);
            RecordingProgressReporter progressReporter = new();
            RecordingDiagnosticReporter diagnosticReporter = new();

            PlatformBuildReport report = await builder.BuildAsync(request, progressReporter, diagnosticReporter, CancellationToken.None);

            Assert.True(report.Succeeded);
            Assert.Empty(diagnosticReporter.Diagnostics);

            string discScenePath = Path.Combine(outputRoot, "disc", Ps2DiscPathResolver.ResolveDiscRelativePath("cooked/scenes/main.hasset"));
            SceneAsset packagedSceneAsset;
            using (FileStream sceneStream = File.OpenRead(discScenePath)) {
                packagedSceneAsset = Assert.IsType<SceneAsset>(AssetSerializer.Deserialize(sceneStream));
            }

            string expectedModelPath = BuildExpectedRuntimePhysicalModelPath("cooked/engine/models/cube.hasset");
            string expectedMaterialPath = BuildExpectedRuntimePhysicalPath("cooked/engine/materials/standard.hasset");

            ReadMeshReferencesVersion2(packagedSceneAsset.RootEntities[0].Components[0], out SceneAssetReference modelReference, out SceneAssetReference[] meshMaterialReferences, out byte renderOrder3D);
            Assert.Equal(SceneAssetReferenceSourceKind.Generated, modelReference.SourceKind);
            Assert.Equal(expectedModelPath, modelReference.RelativePath);
            Assert.Equal("engine", modelReference.ProviderId);
            Assert.Equal("engine:model:cube", modelReference.AssetId);

            SceneAssetReference meshMaterialReference = Assert.Single(meshMaterialReferences);
            Assert.Equal(SceneAssetReferenceSourceKind.Generated, meshMaterialReference.SourceKind);
            Assert.Equal(expectedMaterialPath, meshMaterialReference.RelativePath);
            Assert.Equal("engine", meshMaterialReference.ProviderId);
            Assert.Equal("engine:material:standard", meshMaterialReference.AssetId);
            Assert.Equal(0, renderOrder3D);

            Assert.Equal(expectedModelPath, packagedSceneAsset.AssetReferences[0].RelativePath);
            Assert.Equal(expectedMaterialPath, packagedSceneAsset.AssetReferences[1].RelativePath);
        } finally {
            try {
                Directory.SetCurrentDirectory(previousDirectory);
            } catch {
            }

            try {
                if (Directory.Exists(workingRoot)) {
                    Directory.Delete(workingRoot, recursive: true);
                }
            } catch {
            }
        }
    }

    [Fact(Skip = "PS2 builder no longer rewrites packaged asset references. Editor packaging owns rooted runtime paths.")]
    public async Task BuildAsync_WhenPackagedEngineMatMaterialUsesImportedTexture_RewritesTexturePathToPhysicalDiscPath() {
        string workingRoot = Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString("N"));
        string outputRoot = Path.Combine(workingRoot, "out");
        string stagingRoot = Path.Combine(workingRoot, "staging");
        string generatedCoreRoot = Path.Combine(workingRoot, "generated-core");
        string sceneOutputPath = Path.Combine(stagingRoot, "cooked", "scenes", "main.hasset");
        string materialOutputPath = Path.Combine(stagingRoot, "cooked", "engine", "mat", "Cube00", "Cube00.hasset");
        string modelOutputPath = Path.Combine(stagingRoot, "cooked", "imported", "box_a.hasset");
        string importedTextureOutputPath = Path.Combine(stagingRoot, "imported", "52368b2561628cadf8662a7975820dcec0e2c0338ec130a4886537df258ff149", "52368b2561628cadf8662a7975820dcec0e2c0338ec130a4886537df258ff149.hasset");

        Directory.CreateDirectory(Path.GetDirectoryName(sceneOutputPath)!);
        Directory.CreateDirectory(Path.GetDirectoryName(materialOutputPath)!);
        Directory.CreateDirectory(Path.GetDirectoryName(modelOutputPath)!);
        Directory.CreateDirectory(Path.GetDirectoryName(importedTextureOutputPath)!);
        Directory.CreateDirectory(generatedCoreRoot);

        SceneAsset sceneAsset = new() {
            RootEntities = [
                new SceneEntityAsset {
                    Components = [
                        new SceneComponentAssetRecord {
                            ComponentTypeId = "helengine.MeshComponent",
                            ComponentIndex = 0,
                            Payload = BuildMeshComponentPayloadVersion2(
                                "cooked/imported/box_a.hasset",
                                ["cooked/engine/mat/Cube00/Cube00.hasset"])
                        }
                    ]
                }
            ],
            AssetReferences = [
                CreateSceneReference(SceneAssetReferenceSourceKind.FileSystem, "cooked/engine/mat/Cube00/Cube00.hasset", string.Empty, string.Empty)
            ]
        };
        Ps2MaterialAsset materialAsset = new() {
            TextureRelativePath = "imported/52368b2561628cadf8662a7975820dcec0e2c0338ec130a4886537df258ff149/52368b2561628cadf8662a7975820dcec0e2c0338ec130a4886537df258ff149.hasset"
        };

        File.WriteAllBytes(sceneOutputPath, helengine.files.AssetSerializer.SerializeToBytes(sceneAsset));
        File.WriteAllBytes(materialOutputPath, Ps2AssetSerializer.SerializeToBytes(materialAsset));
        File.WriteAllBytes(modelOutputPath, BuildSerializedCubeModelBytes());
        File.WriteAllBytes(importedTextureOutputPath, BuildSerializedPs2TextureAssetBytes());
        File.WriteAllText(Path.Combine(generatedCoreRoot, "helengine_core_amalgamated.cpp"), "// generated");

        string previousDirectory = Directory.GetCurrentDirectory();
        try {
            Directory.SetCurrentDirectory(stagingRoot);

            PlatformBuildManifest manifest = new(
                3,
                "project",
                "1.0.0",
                "1.0.0",
                "ps2",
                "1.0.0",
                "Scenes/Main.helen",
                [
                    new PlatformBuildScene(
                        "Scenes/Main.helen",
                        "Main",
                        "cooked/scenes/main.hasset",
                        [],
                        [
                            new KeyValuePair<string, string>("cooked-relative-path", "cooked/scenes/main.hasset")
                        ])
                ],
                Array.Empty<PlatformBuildAsset>(),
                [
                    new PlatformBuildArtifact("cooked/scenes/main.hasset", "scene:main", "sha256:scene", "scene", "shared"),
                    new PlatformBuildArtifact("cooked/engine/mat/Cube00/Cube00.hasset", "material:cube00", "sha256:material", "material", "shared"),
                    new PlatformBuildArtifact("cooked/imported/box_a.hasset", "model:box_a", "sha256:model", "model", "shared"),
                    new PlatformBuildArtifact("imported/52368b2561628cadf8662a7975820dcec0e2c0338ec130a4886537df258ff149/52368b2561628cadf8662a7975820dcec0e2c0338ec130a4886537df258ff149.hasset", "texture:cube00", "sha256:texture", "asset", "shared")
                ],
                Array.Empty<PlatformBuildCodeModule>(),
                Array.Empty<PlatformArtifactPlacement>(),
                new PlatformContainerWritePlan("ps2-disc-layout", Array.Empty<PlatformContainerArtifact>()),
                Array.Empty<PlatformCookWorkItem>(),
                PlatformBuildRuntimeFeatureManifest.Empty);

            PlatformBuildRequest request = new(
                manifest,
                [new PlatformBuildTargetVariant("ps2-default", "ps2", "ps2", "ps2-default")],
                [new PlatformCookProfile(
                    "ps2-default",
                    "PS2 Default",
                    new PlatformCookProfileCapabilities(
                        "ps2",
                        "raw",
                        "pcm",
                        "ps2-scene-v1",
                        PlatformSerializationEndianness.LittleEndian))],
                outputRoot,
                Path.Combine(workingRoot, "tmp"),
                selectedBuildProfileId: "ps2-default",
                selectedGraphicsProfileId: Ps2TestGraphicsSelection.ProfileId,
                selectedCodegenProfileId: "default",
                selectedBuildOptionValues: new Dictionary<string, string>(),
                selectedGraphicsOptionValues: Ps2TestGraphicsSelection.CreateOptionValues("ntsc-640x448i"),
                selectedCodegenOptionValues: new Dictionary<string, string>(),
                generatedCoreCppRootPath: generatedCoreRoot,
                selectedMediaProfileId: "ps2-install-tree",
                selectedStorageProfileId: "disc-layout");

            FakePs2NativeBuildExecutor nativeBuildExecutor = new();
            Ps2PlatformAssetBuilder builder = new(nativeBuildExecutor);
            RecordingProgressReporter progressReporter = new();
            RecordingDiagnosticReporter diagnosticReporter = new();

            PlatformBuildReport report = await builder.BuildAsync(request, progressReporter, diagnosticReporter, CancellationToken.None);

            Assert.True(report.Succeeded);
            Assert.Empty(diagnosticReporter.Diagnostics);

            string discMaterialPath = Path.Combine(outputRoot, "disc", Ps2DiscPathResolver.ResolveDiscRelativePath("cooked/engine/mat/Cube00/Cube00.hasset"));
            Ps2MaterialAsset packagedMaterialAsset;
            using (FileStream materialStream = File.OpenRead(discMaterialPath)) {
                packagedMaterialAsset = Assert.IsType<Ps2MaterialAsset>(Ps2AssetSerializer.Deserialize(materialStream));
            }

            string expectedTexturePath = BuildExpectedRuntimePhysicalPath("imported/52368b2561628cadf8662a7975820dcec0e2c0338ec130a4886537df258ff149/52368b2561628cadf8662a7975820dcec0e2c0338ec130a4886537df258ff149.hasset");
            Assert.Equal(expectedTexturePath, packagedMaterialAsset.TextureRelativePath);
        } finally {
            try {
                Directory.SetCurrentDirectory(previousDirectory);
            } catch {
            }

            try {
                if (Directory.Exists(workingRoot)) {
                    Directory.Delete(workingRoot, recursive: true);
                }
            } catch {
            }
        }
    }

    [Fact(Skip = "PS2 builder no longer rewrites packaged asset references. Editor packaging owns rooted runtime paths.")]
    public async Task BuildAsync_WhenPackagedSpriteComponentUsesImportedTexture_RewritesTexturePathToPhysicalDiscPath() {
        string workingRoot = Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString("N"));
        string outputRoot = Path.Combine(workingRoot, "out");
        string stagingRoot = Path.Combine(workingRoot, "staging");
        string generatedCoreRoot = Path.Combine(workingRoot, "generated-core");
        string sceneOutputPath = Path.Combine(stagingRoot, "cooked", "scenes", "main.hasset");
        string importedTextureLogicalPath = "cooked/imported/d2b1e56f270af0ff64134a0bdc2dfcfada7aa34e17aadf1d78eaccc1f33b0d3f";
        string importedTextureOutputPath = Path.Combine(
            stagingRoot,
            "cooked",
            "imported",
            "d2b1e56f270af0ff64134a0bdc2dfcfada7aa34e17aadf1d78eaccc1f33b0d3f");

        Directory.CreateDirectory(Path.GetDirectoryName(sceneOutputPath)!);
        Directory.CreateDirectory(Path.GetDirectoryName(importedTextureOutputPath)!);
        Directory.CreateDirectory(generatedCoreRoot);

        SceneAsset sceneAsset = new() {
            RootEntities = [
                new SceneEntityAsset {
                    Components = [
                        new SceneComponentAssetRecord {
                            ComponentTypeId = "helengine.SpriteComponent",
                            ComponentIndex = 0,
                            Payload = BuildTaggedSpriteComponentPayload(importedTextureLogicalPath)
                        }
                    ]
                }
            ]
        };

        File.WriteAllBytes(sceneOutputPath, helengine.files.AssetSerializer.SerializeToBytes(sceneAsset));
        File.WriteAllBytes(importedTextureOutputPath, BuildSerializedPs2TextureAssetBytes());
        File.WriteAllText(Path.Combine(generatedCoreRoot, "helengine_core_amalgamated.cpp"), "// generated");

        string previousDirectory = Directory.GetCurrentDirectory();
        try {
            Directory.SetCurrentDirectory(stagingRoot);

            PlatformBuildManifest manifest = new(
                3,
                "project",
                "1.0.0",
                "1.0.0",
                "ps2",
                "1.0.0",
                "Scenes/Main.helen",
                [
                    new PlatformBuildScene(
                        "Scenes/Main.helen",
                        "Main",
                        "cooked/scenes/main.hasset",
                        [],
                        [
                            new KeyValuePair<string, string>("cooked-relative-path", "cooked/scenes/main.hasset")
                        ])
                ],
                Array.Empty<PlatformBuildAsset>(),
                [
                    new PlatformBuildArtifact("cooked/scenes/main.hasset", "scene:main", "sha256:scene", "scene", "shared"),
                    new PlatformBuildArtifact(importedTextureLogicalPath, "runtime-texture:overlay", "sha256:texture", "asset", "shared")
                ],
                Array.Empty<PlatformBuildCodeModule>(),
                Array.Empty<PlatformArtifactPlacement>(),
                new PlatformContainerWritePlan("ps2-disc-layout", Array.Empty<PlatformContainerArtifact>()),
                Array.Empty<PlatformCookWorkItem>(),
                PlatformBuildRuntimeFeatureManifest.Empty);

            PlatformBuildRequest request = new(
                manifest,
                [new PlatformBuildTargetVariant("ps2-default", "ps2", "ps2", "ps2-default")],
                [new PlatformCookProfile(
                    "ps2-default",
                    "PS2 Default",
                    new PlatformCookProfileCapabilities(
                        "ps2",
                        "raw",
                        "pcm",
                        "ps2-scene-v1",
                        PlatformSerializationEndianness.LittleEndian))],
                outputRoot,
                Path.Combine(workingRoot, "tmp"),
                selectedBuildProfileId: "ps2-default",
                selectedGraphicsProfileId: Ps2TestGraphicsSelection.ProfileId,
                selectedCodegenProfileId: "default",
                selectedBuildOptionValues: new Dictionary<string, string>(),
                selectedGraphicsOptionValues: Ps2TestGraphicsSelection.CreateOptionValues("ntsc-640x448i"),
                selectedCodegenOptionValues: new Dictionary<string, string>(),
                generatedCoreCppRootPath: generatedCoreRoot,
                selectedMediaProfileId: "ps2-install-tree",
                selectedStorageProfileId: "disc-layout");

            FakePs2NativeBuildExecutor nativeBuildExecutor = new();
            Ps2PlatformAssetBuilder builder = new(nativeBuildExecutor);
            RecordingProgressReporter progressReporter = new();
            RecordingDiagnosticReporter diagnosticReporter = new();

            PlatformBuildReport report = await builder.BuildAsync(request, progressReporter, diagnosticReporter, CancellationToken.None);

            Assert.True(report.Succeeded);
            Assert.Empty(diagnosticReporter.Diagnostics);

            string discScenePath = Path.Combine(outputRoot, "disc", Ps2DiscPathResolver.ResolveDiscRelativePath("cooked/scenes/main.hasset"));
            SceneAsset packagedSceneAsset;
            using (FileStream sceneStream = File.OpenRead(discScenePath)) {
                packagedSceneAsset = Assert.IsType<SceneAsset>(AssetSerializer.Deserialize(sceneStream));
            }

            SceneAssetReference packagedTextureReference = ReadTaggedSpriteTextureReference(packagedSceneAsset.RootEntities[0].Components[0]);
            string expectedTexturePath = BuildExpectedRuntimePhysicalPath(importedTextureLogicalPath);
            Assert.Equal(expectedTexturePath, packagedTextureReference.RelativePath);
        } finally {
            try {
                Directory.SetCurrentDirectory(previousDirectory);
            } catch {
            }

            try {
                if (Directory.Exists(workingRoot)) {
                    Directory.Delete(workingRoot, recursive: true);
                }
            } catch {
            }
        }
    }

    [Fact(Skip = "PS2 builder no longer rewrites packaged asset references. Editor packaging owns rooted runtime paths.")]
    public async Task BuildAsync_WhenAutomaticRuntimeSpriteComponentUsesImportedTexture_RewritesTexturePathToPhysicalDiscPath() {
        string workingRoot = Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString("N"));
        string outputRoot = Path.Combine(workingRoot, "out");
        string stagingRoot = Path.Combine(workingRoot, "staging");
        string generatedCoreRoot = Path.Combine(workingRoot, "generated-core");
        string sceneOutputPath = Path.Combine(stagingRoot, "cooked", "scenes", "main.hasset");
        string importedTextureLogicalPath = "cooked/imported/d2b1e56f270af0ff64134a0bdc2dfcfada7aa34e17aadf1d78eaccc1f33b0d3f";
        string importedTextureOutputPath = Path.Combine(
            stagingRoot,
            "cooked",
            "imported",
            "d2b1e56f270af0ff64134a0bdc2dfcfada7aa34e17aadf1d78eaccc1f33b0d3f");

        Directory.CreateDirectory(Path.GetDirectoryName(sceneOutputPath)!);
        Directory.CreateDirectory(Path.GetDirectoryName(importedTextureOutputPath)!);
        Directory.CreateDirectory(generatedCoreRoot);

        SceneAsset sceneAsset = new() {
            RootEntities = [
                new SceneEntityAsset {
                    Components = [
                        new SceneComponentAssetRecord {
                            ComponentTypeId = "helengine.SpriteComponent",
                            ComponentIndex = 0,
                            Payload = BuildAutomaticRuntimeSpriteComponentPayload(importedTextureLogicalPath)
                        }
                    ]
                }
            ]
        };

        File.WriteAllBytes(sceneOutputPath, helengine.files.AssetSerializer.SerializeToBytes(sceneAsset));
        File.WriteAllBytes(importedTextureOutputPath, BuildSerializedPs2TextureAssetBytes());
        File.WriteAllText(Path.Combine(generatedCoreRoot, "helengine_core_amalgamated.cpp"), "// generated");

        string previousDirectory = Directory.GetCurrentDirectory();
        try {
            Directory.SetCurrentDirectory(stagingRoot);

            PlatformBuildManifest manifest = new(
                3,
                "project",
                "1.0.0",
                "1.0.0",
                "ps2",
                "1.0.0",
                "Scenes/Main.helen",
                [
                    new PlatformBuildScene(
                        "Scenes/Main.helen",
                        "Main",
                        "cooked/scenes/main.hasset",
                        [],
                        [
                            new KeyValuePair<string, string>("cooked-relative-path", "cooked/scenes/main.hasset")
                        ])
                ],
                Array.Empty<PlatformBuildAsset>(),
                [
                    new PlatformBuildArtifact("cooked/scenes/main.hasset", "scene:main", "sha256:scene", "scene", "shared"),
                    new PlatformBuildArtifact(importedTextureLogicalPath, "runtime-texture:overlay", "sha256:texture", "asset", "shared")
                ],
                Array.Empty<PlatformBuildCodeModule>(),
                Array.Empty<PlatformArtifactPlacement>(),
                new PlatformContainerWritePlan("ps2-disc-layout", Array.Empty<PlatformContainerArtifact>()),
                Array.Empty<PlatformCookWorkItem>(),
                PlatformBuildRuntimeFeatureManifest.Empty);

            PlatformBuildRequest request = new(
                manifest,
                [new PlatformBuildTargetVariant("ps2-default", "ps2", "ps2", "ps2-default")],
                [new PlatformCookProfile(
                    "ps2-default",
                    "PS2 Default",
                    new PlatformCookProfileCapabilities(
                        "ps2",
                        "raw",
                        "pcm",
                        "ps2-scene-v1",
                        PlatformSerializationEndianness.LittleEndian))],
                outputRoot,
                Path.Combine(workingRoot, "tmp"),
                selectedBuildProfileId: "ps2-default",
                selectedGraphicsProfileId: Ps2TestGraphicsSelection.ProfileId,
                selectedCodegenProfileId: "default",
                selectedBuildOptionValues: new Dictionary<string, string>(),
                selectedGraphicsOptionValues: Ps2TestGraphicsSelection.CreateOptionValues("ntsc-640x448i"),
                selectedCodegenOptionValues: new Dictionary<string, string>(),
                generatedCoreCppRootPath: generatedCoreRoot,
                selectedMediaProfileId: "ps2-install-tree",
                selectedStorageProfileId: "disc-layout");

            FakePs2NativeBuildExecutor nativeBuildExecutor = new();
            Ps2PlatformAssetBuilder builder = new(nativeBuildExecutor);
            RecordingProgressReporter progressReporter = new();
            RecordingDiagnosticReporter diagnosticReporter = new();

            PlatformBuildReport report = await builder.BuildAsync(request, progressReporter, diagnosticReporter, CancellationToken.None);

            Assert.True(report.Succeeded);
            Assert.Empty(diagnosticReporter.Diagnostics);

            string discScenePath = Path.Combine(outputRoot, "disc", Ps2DiscPathResolver.ResolveDiscRelativePath("cooked/scenes/main.hasset"));
            SceneAsset packagedSceneAsset;
            using (FileStream sceneStream = File.OpenRead(discScenePath)) {
                packagedSceneAsset = Assert.IsType<SceneAsset>(AssetSerializer.Deserialize(sceneStream));
            }

            SceneAssetReference packagedTextureReference = ReadAutomaticRuntimeSpriteTextureReference(packagedSceneAsset.RootEntities[0].Components[0]);
            string expectedTexturePath = BuildExpectedRuntimePhysicalPath(importedTextureLogicalPath);
            Assert.Equal(expectedTexturePath, packagedTextureReference.RelativePath);
        } finally {
            try {
                Directory.SetCurrentDirectory(previousDirectory);
            } catch {
            }

            try {
                if (Directory.Exists(workingRoot)) {
                    Directory.Delete(workingRoot, recursive: true);
                }
            } catch {
            }
        }
    }

    /// <summary>
    /// Verifies that the default PS2 build path fails when a packaged scene still requires fallback scene-reference rewriting.
    /// </summary>
    [Fact(Skip = "PS2 builder no longer rewrites packaged asset references. Editor packaging owns rooted runtime paths.")]
    public async Task BuildAsync_WhenPackagedSceneStillNeedsFallbackSceneRewrite_FailsBuildWithDiagnostic() {
        string workingRoot = Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString("N"));
        string outputRoot = Path.Combine(workingRoot, "out");
        string stagingRoot = Path.Combine(workingRoot, "staging");
        string generatedCoreRoot = Path.Combine(workingRoot, "generated-core");
        string sceneOutputPath = Path.Combine(stagingRoot, "cooked", "scenes", "main.hasset");
        string fontLogicalPath = "cooked/fonts/default.hefont";
        string fontOutputPath = Path.Combine(stagingRoot, "cooked", "fonts", "default.hefont");

        Directory.CreateDirectory(Path.GetDirectoryName(sceneOutputPath)!);
        Directory.CreateDirectory(Path.GetDirectoryName(fontOutputPath)!);
        Directory.CreateDirectory(generatedCoreRoot);

        SceneAsset sceneAsset = new() {
            RootEntities = [
                new SceneEntityAsset {
                    Components = [
                        new SceneComponentAssetRecord {
                            ComponentTypeId = "helengine.FPSComponent",
                            ComponentIndex = 0,
                            Payload = BuildAutomaticRuntimeFpsComponentPayload(fontLogicalPath)
                        }
                    ]
                }
            ]
        };

        File.WriteAllBytes(sceneOutputPath, helengine.files.AssetSerializer.SerializeToBytes(sceneAsset));
        File.WriteAllText(fontOutputPath, "font payload");
        File.WriteAllText(Path.Combine(generatedCoreRoot, "helengine_core_amalgamated.cpp"), "// generated");

        string previousDirectory = Directory.GetCurrentDirectory();
        try {
            Directory.SetCurrentDirectory(stagingRoot);

            PlatformBuildManifest manifest = new(
                3,
                "project",
                "1.0.0",
                "1.0.0",
                "ps2",
                "1.0.0",
                "Scenes/Main.helen",
                [
                    new PlatformBuildScene(
                        "Scenes/Main.helen",
                        "Main",
                        "cooked/scenes/main.hasset",
                        [],
                        [
                            new KeyValuePair<string, string>("cooked-relative-path", "cooked/scenes/main.hasset")
                        ])
                ],
                Array.Empty<PlatformBuildAsset>(),
                [
                    new PlatformBuildArtifact("cooked/scenes/main.hasset", "scene:main", "sha256:scene", "scene", "shared"),
                    new PlatformBuildArtifact(fontLogicalPath, "font:body", "sha256:font", "font", "shared")
                ],
                Array.Empty<PlatformBuildCodeModule>(),
                Array.Empty<PlatformArtifactPlacement>(),
                new PlatformContainerWritePlan("ps2-disc-layout", Array.Empty<PlatformContainerArtifact>()),
                Array.Empty<PlatformCookWorkItem>(),
                PlatformBuildRuntimeFeatureManifest.Empty);

            PlatformBuildRequest request = new(
                manifest,
                [new PlatformBuildTargetVariant("ps2-default", "ps2", "ps2", "ps2-default")],
                [new PlatformCookProfile(
                    "ps2-default",
                    "PS2 Default",
                    new PlatformCookProfileCapabilities(
                        "ps2",
                        "raw",
                        "pcm",
                        "ps2-scene-v1",
                        PlatformSerializationEndianness.LittleEndian))],
                outputRoot,
                Path.Combine(workingRoot, "tmp"),
                selectedBuildProfileId: "ps2-default",
                selectedGraphicsProfileId: Ps2TestGraphicsSelection.ProfileId,
                selectedCodegenProfileId: "default",
                selectedBuildOptionValues: new Dictionary<string, string>(),
                selectedGraphicsOptionValues: Ps2TestGraphicsSelection.CreateOptionValues("ntsc-640x448i"),
                selectedCodegenOptionValues: new Dictionary<string, string>(),
                generatedCoreCppRootPath: generatedCoreRoot,
                selectedMediaProfileId: "ps2-install-tree",
                selectedStorageProfileId: "disc-layout");

            FakePs2NativeBuildExecutor nativeBuildExecutor = new();
            Ps2PlatformAssetBuilder builder = new(nativeBuildExecutor);
            RecordingProgressReporter progressReporter = new();
            RecordingDiagnosticReporter diagnosticReporter = new();

            PlatformBuildReport report = await builder.BuildAsync(request, progressReporter, diagnosticReporter, CancellationToken.None);

            Assert.False(report.Succeeded);
            PlatformBuildDiagnostic diagnostic = Assert.Single(report.Diagnostics);
            Assert.Equal("PS2BUILD020", diagnostic.Code);
            Assert.Contains("cooked/scenes/main.hasset", diagnostic.Message, StringComparison.Ordinal);
            Assert.Null(nativeBuildExecutor.LastWorkspace);
            Assert.False(nativeBuildExecutor.PackageIsoCalled);
        } finally {
            try {
                Directory.SetCurrentDirectory(previousDirectory);
            } catch {
            }

            try {
                if (Directory.Exists(workingRoot)) {
                    Directory.Delete(workingRoot, true);
                }
            } catch {
            }
        }
    }

    [Fact(Skip = "PS2 builder no longer rewrites packaged asset references. Editor packaging owns rooted runtime paths.")]
    public async Task BuildAsync_WhenTaggedFpsComponentUsesPackagedFont_RewritesFontPathToPhysicalDiscPath() {
        string workingRoot = Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString("N"));
        string outputRoot = Path.Combine(workingRoot, "out");
        string stagingRoot = Path.Combine(workingRoot, "staging");
        string generatedCoreRoot = Path.Combine(workingRoot, "generated-core");
        string sceneOutputPath = Path.Combine(stagingRoot, "cooked", "scenes", "main.hasset");
        string fontLogicalPath = "cooked/fonts/DemoDiscBody.hefont";
        string fontOutputPath = Path.Combine(stagingRoot, "cooked", "fonts", "DemoDiscBody.hefont");

        Directory.CreateDirectory(Path.GetDirectoryName(sceneOutputPath)!);
        Directory.CreateDirectory(Path.GetDirectoryName(fontOutputPath)!);
        Directory.CreateDirectory(generatedCoreRoot);

        SceneAsset sceneAsset = new() {
            RootEntities = [
                new SceneEntityAsset {
                    Components = [
                        new SceneComponentAssetRecord {
                            ComponentTypeId = "helengine.FPSComponent",
                            ComponentIndex = 0,
                            Payload = BuildAutomaticTaggedFpsComponentPayload(fontLogicalPath)
                        }
                    ]
                }
            ]
        };

        File.WriteAllBytes(sceneOutputPath, helengine.files.AssetSerializer.SerializeToBytes(sceneAsset));
        File.WriteAllText(fontOutputPath, "font payload");
        File.WriteAllText(Path.Combine(generatedCoreRoot, "helengine_core_amalgamated.cpp"), "// generated");

        string previousDirectory = Directory.GetCurrentDirectory();
        try {
            Directory.SetCurrentDirectory(stagingRoot);

            PlatformBuildManifest manifest = new(
                3,
                "project",
                "1.0.0",
                "1.0.0",
                "ps2",
                "1.0.0",
                "Scenes/Main.helen",
                [
                    new PlatformBuildScene(
                        "Scenes/Main.helen",
                        "Main",
                        "cooked/scenes/main.hasset",
                        [],
                        [
                            new KeyValuePair<string, string>("cooked-relative-path", "cooked/scenes/main.hasset")
                        ])
                ],
                Array.Empty<PlatformBuildAsset>(),
                [
                    new PlatformBuildArtifact("cooked/scenes/main.hasset", "scene:main", "sha256:scene", "scene", "shared"),
                    new PlatformBuildArtifact(fontLogicalPath, "font:body", "sha256:font", "font", "shared")
                ],
                Array.Empty<PlatformBuildCodeModule>(),
                Array.Empty<PlatformArtifactPlacement>(),
                new PlatformContainerWritePlan("ps2-disc-layout", Array.Empty<PlatformContainerArtifact>()),
                Array.Empty<PlatformCookWorkItem>(),
                PlatformBuildRuntimeFeatureManifest.Empty);

            PlatformBuildRequest request = new(
                manifest,
                [new PlatformBuildTargetVariant("ps2-default", "ps2", "ps2", "ps2-default")],
                [new PlatformCookProfile(
                    "ps2-default",
                    "PS2 Default",
                    new PlatformCookProfileCapabilities(
                        "ps2",
                        "raw",
                        "pcm",
                        "ps2-scene-v1",
                        PlatformSerializationEndianness.LittleEndian))],
                outputRoot,
                Path.Combine(workingRoot, "tmp"),
                selectedBuildProfileId: "ps2-default",
                selectedGraphicsProfileId: Ps2TestGraphicsSelection.ProfileId,
                selectedCodegenProfileId: "default",
                selectedBuildOptionValues: new Dictionary<string, string>(),
                selectedGraphicsOptionValues: Ps2TestGraphicsSelection.CreateOptionValues("ntsc-640x448i"),
                selectedCodegenOptionValues: new Dictionary<string, string>(),
                generatedCoreCppRootPath: generatedCoreRoot,
                selectedMediaProfileId: "ps2-install-tree",
                selectedStorageProfileId: "disc-layout");

            FakePs2NativeBuildExecutor nativeBuildExecutor = new();
            Ps2PlatformAssetBuilder builder = new(nativeBuildExecutor);
            RecordingProgressReporter progressReporter = new();
            RecordingDiagnosticReporter diagnosticReporter = new();

            PlatformBuildReport report = await builder.BuildAsync(request, progressReporter, diagnosticReporter, CancellationToken.None);

            Assert.True(report.Succeeded);
            Assert.Empty(diagnosticReporter.Diagnostics);

            string discScenePath = Path.Combine(outputRoot, "disc", Ps2DiscPathResolver.ResolveDiscRelativePath("cooked/scenes/main.hasset"));
            SceneAsset packagedSceneAsset;
            using (FileStream sceneStream = File.OpenRead(discScenePath)) {
                packagedSceneAsset = Assert.IsType<SceneAsset>(AssetSerializer.Deserialize(sceneStream));
            }

            SceneAssetReference packagedFontReference = ReadTaggedFpsFontReference(packagedSceneAsset.RootEntities[0].Components[0]);
            string expectedFontPath = BuildExpectedRuntimePhysicalPath(fontLogicalPath);
            Assert.Equal(expectedFontPath, packagedFontReference.RelativePath);
        } finally {
            try {
                Directory.SetCurrentDirectory(previousDirectory);
            } catch {
            }

            try {
                if (Directory.Exists(workingRoot)) {
                    Directory.Delete(workingRoot, recursive: true);
                }
            } catch {
            }
        }
    }

    [Fact(Skip = "PS2 builder no longer rewrites packaged asset references. Editor packaging owns rooted runtime paths.")]
    public async Task BuildAsync_WhenAutomaticRuntimeFpsComponentUsesPackagedFont_RewritesFontPathToPhysicalDiscPath() {
        string workingRoot = Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString("N"));
        string outputRoot = Path.Combine(workingRoot, "out");
        string stagingRoot = Path.Combine(workingRoot, "staging");
        string generatedCoreRoot = Path.Combine(workingRoot, "generated-core");
        string sceneOutputPath = Path.Combine(stagingRoot, "cooked", "scenes", "main.hasset");
        string fontLogicalPath = "cooked/fonts/default.hefont";
        string fontOutputPath = Path.Combine(stagingRoot, "cooked", "fonts", "default.hefont");

        Directory.CreateDirectory(Path.GetDirectoryName(sceneOutputPath)!);
        Directory.CreateDirectory(Path.GetDirectoryName(fontOutputPath)!);
        Directory.CreateDirectory(generatedCoreRoot);

        SceneAsset sceneAsset = new() {
            RootEntities = [
                new SceneEntityAsset {
                    Components = [
                        new SceneComponentAssetRecord {
                            ComponentTypeId = "helengine.FPSComponent",
                            ComponentIndex = 0,
                            Payload = BuildAutomaticRuntimeFpsComponentPayload(fontLogicalPath)
                        }
                    ]
                }
            ]
        };

        File.WriteAllBytes(sceneOutputPath, helengine.files.AssetSerializer.SerializeToBytes(sceneAsset));
        File.WriteAllText(fontOutputPath, "font payload");
        File.WriteAllText(Path.Combine(generatedCoreRoot, "helengine_core_amalgamated.cpp"), "// generated");

        string previousDirectory = Directory.GetCurrentDirectory();
        try {
            Directory.SetCurrentDirectory(stagingRoot);

            PlatformBuildManifest manifest = new(
                3,
                "project",
                "1.0.0",
                "1.0.0",
                "ps2",
                "1.0.0",
                "Scenes/Main.helen",
                [
                    new PlatformBuildScene(
                        "Scenes/Main.helen",
                        "Main",
                        "cooked/scenes/main.hasset",
                        [],
                        [
                            new KeyValuePair<string, string>("cooked-relative-path", "cooked/scenes/main.hasset")
                        ])
                ],
                Array.Empty<PlatformBuildAsset>(),
                [
                    new PlatformBuildArtifact("cooked/scenes/main.hasset", "scene:main", "sha256:scene", "scene", "shared"),
                    new PlatformBuildArtifact(fontLogicalPath, "font:body", "sha256:font", "font", "shared")
                ],
                Array.Empty<PlatformBuildCodeModule>(),
                Array.Empty<PlatformArtifactPlacement>(),
                new PlatformContainerWritePlan("ps2-disc-layout", Array.Empty<PlatformContainerArtifact>()),
                Array.Empty<PlatformCookWorkItem>(),
                PlatformBuildRuntimeFeatureManifest.Empty);

            PlatformBuildRequest request = new(
                manifest,
                [new PlatformBuildTargetVariant("ps2-default", "ps2", "ps2", "ps2-default")],
                [new PlatformCookProfile(
                    "ps2-default",
                    "PS2 Default",
                    new PlatformCookProfileCapabilities(
                        "ps2",
                        "raw",
                        "pcm",
                        "ps2-scene-v1",
                        PlatformSerializationEndianness.LittleEndian))],
                outputRoot,
                Path.Combine(workingRoot, "tmp"),
                selectedBuildProfileId: "ps2-default",
                selectedGraphicsProfileId: Ps2TestGraphicsSelection.ProfileId,
                selectedCodegenProfileId: "default",
                selectedBuildOptionValues: new Dictionary<string, string>(),
                selectedGraphicsOptionValues: Ps2TestGraphicsSelection.CreateOptionValues("ntsc-640x448i"),
                selectedCodegenOptionValues: new Dictionary<string, string>(),
                generatedCoreCppRootPath: generatedCoreRoot,
                selectedMediaProfileId: "ps2-install-tree",
                selectedStorageProfileId: "disc-layout");

            FakePs2NativeBuildExecutor nativeBuildExecutor = new();
            Ps2PlatformAssetBuilder builder = new(nativeBuildExecutor);
            RecordingProgressReporter progressReporter = new();
            RecordingDiagnosticReporter diagnosticReporter = new();

            PlatformBuildReport report = await builder.BuildAsync(request, progressReporter, diagnosticReporter, CancellationToken.None);

            Assert.True(report.Succeeded);
            Assert.Empty(diagnosticReporter.Diagnostics);

            string discScenePath = Path.Combine(outputRoot, "disc", Ps2DiscPathResolver.ResolveDiscRelativePath("cooked/scenes/main.hasset"));
            SceneAsset packagedSceneAsset;
            using (FileStream sceneStream = File.OpenRead(discScenePath)) {
                packagedSceneAsset = Assert.IsType<SceneAsset>(AssetSerializer.Deserialize(sceneStream));
            }

            SceneComponentAssetRecord record = packagedSceneAsset.RootEntities[0].Components[0];
            string expectedFontPath = BuildExpectedRuntimePhysicalPath(fontLogicalPath);
            Assert.Equal(expectedFontPath, ReadAutomaticRuntimeFpsFontReference(record).RelativePath);
        } finally {
            try {
                Directory.SetCurrentDirectory(previousDirectory);
            } catch {
            }

            try {
                if (Directory.Exists(workingRoot)) {
                    Directory.Delete(workingRoot, recursive: true);
                }
            } catch {
            }
        }
    }

    static string BuildExpectedRuntimePhysicalPath(string logicalRelativePath) {
        string discRelativePath = Ps2DiscPathResolver.ResolveDiscRelativePath(logicalRelativePath).Replace('/', '\\');
        return "cdrom0:\\" + discRelativePath + ";1";
    }

    /// <summary>
    /// Resolves the runtime physical PS2 path for one authored model logical path after the PS2 builder converts it to the single-file PS2 model extension.
    /// </summary>
    /// <param name="logicalRelativePath">Authored logical model path stored by generic scene packaging.</param>
    /// <returns>Physical PS2 runtime path for the staged PS2-owned cooked model asset.</returns>
    static string BuildExpectedRuntimePhysicalModelPath(string logicalRelativePath) {
        if (string.IsNullOrWhiteSpace(logicalRelativePath)) {
            throw new ArgumentException("Logical relative path must be provided.", nameof(logicalRelativePath));
        }

        string ps2LogicalRelativePath = Path.ChangeExtension(logicalRelativePath.Replace('\\', '/'), ".phm").Replace('\\', '/');
        return BuildExpectedRuntimePhysicalPath(ps2LogicalRelativePath);
    }

    static byte ReadByteField(object instance, string fieldName) {
        if (instance == null) {
            throw new ArgumentNullException(nameof(instance));
        } else if (string.IsNullOrWhiteSpace(fieldName)) {
            throw new ArgumentException("Field name must be provided.", nameof(fieldName));
        }

        System.Reflection.FieldInfo field = instance.GetType().GetField(fieldName);
        Assert.NotNull(field);
        return Assert.IsType<byte>(field.GetValue(instance));
    }

    static byte[] BuildTextComponentPayload(string fontRelativePath) {
        using MemoryStream stream = new();
        using EngineBinaryWriter writer = EngineBinaryWriter.Create(stream, EngineBinaryEndianness.LittleEndian);
        writer.WriteByte(1);
        WriteOptionalReference(writer, CreateSceneReference(SceneAssetReferenceSourceKind.FileSystem, fontRelativePath, string.Empty, string.Empty));
        writer.WriteString("Demo Disc");
        writer.WriteByte(0);
        writer.WriteInt2(new int2(320, 64));
        writer.WriteByte(255);
        writer.WriteByte(255);
        writer.WriteByte(255);
        writer.WriteByte(255);
        writer.WriteFloat4(new float4(0f, 0f, 1f, 1f));
        writer.WriteSingle(0f);
        writer.WriteByte(1);
        writer.WriteByte(1);
        writer.WriteByte(0);
        return stream.ToArray();
    }

    static byte[] BuildTaggedTextComponentPayload(string fontRelativePath) {
        EditorTaggedSceneComponentFieldWriter writer = new();
        writer.WriteField("FontReference", fieldWriter => SceneComponentBinaryFieldEncoding.WriteOptionalReference(fieldWriter, CreateSceneReference(SceneAssetReferenceSourceKind.FileSystem, fontRelativePath, string.Empty, string.Empty)));
        writer.WriteField("Text", fieldWriter => fieldWriter.WriteString("Demo Disc"));
        writer.WriteField("WrapText", fieldWriter => fieldWriter.WriteByte(0));
        writer.WriteField("Size", fieldWriter => fieldWriter.WriteInt2(new int2(320, 64)));
        writer.WriteField("Color", fieldWriter => SceneComponentBinaryFieldEncoding.WriteByte4(fieldWriter, new byte4(255, 255, 255, 255)));
        writer.WriteField("SourceRect", fieldWriter => fieldWriter.WriteFloat4(new float4(0f, 0f, 1f, 1f)));
        writer.WriteField("Rotation", fieldWriter => fieldWriter.WriteSingle(0f));
        writer.WriteField("RenderOrder2D", fieldWriter => fieldWriter.WriteByte(1));
        writer.WriteField("LayerMask", fieldWriter => fieldWriter.WriteByte(1));
        writer.WriteField("SelectionEnabled", fieldWriter => fieldWriter.WriteByte(0));
        return writer.BuildPayload();
    }

    static byte[] BuildTaggedFpsComponentPayload(string fontRelativePath) {
        EditorTaggedSceneComponentFieldWriter writer = new();
        writer.WriteField("Font", fieldWriter => SceneComponentBinaryFieldEncoding.WriteOptionalReference(fieldWriter, CreateSceneReference(SceneAssetReferenceSourceKind.FileSystem, fontRelativePath, string.Empty, string.Empty)));
        writer.WriteField("RefreshIntervalSeconds", fieldWriter => fieldWriter.WriteInt64(BitConverter.DoubleToInt64Bits(0.5d)));
        writer.WriteField("Padding", fieldWriter => fieldWriter.WriteInt2(new int2(8, 6)));
        writer.WriteField("RenderOrder2D", fieldWriter => fieldWriter.WriteByte(250));
        return writer.BuildPayload();
    }

    static byte[] BuildTaggedSpriteComponentPayload(string textureRelativePath) {
        EditorTaggedSceneComponentFieldWriter writer = new();
        writer.WriteField("TextureReference", fieldWriter => SceneComponentBinaryFieldEncoding.WriteOptionalReference(fieldWriter, CreateSceneReference(SceneAssetReferenceSourceKind.FileSystem, textureRelativePath, string.Empty, string.Empty)));
        writer.WriteField("SourceRect", fieldWriter => fieldWriter.WriteFloat4(new float4(0f, 0f, 1f, 1f)));
        writer.WriteField("Size", fieldWriter => fieldWriter.WriteInt2(new int2(64, 64)));
        writer.WriteField("Color", fieldWriter => SceneComponentBinaryFieldEncoding.WriteByte4(fieldWriter, new byte4(255, 255, 255, 255)));
        writer.WriteField("Rotation", fieldWriter => fieldWriter.WriteSingle(0f));
        writer.WriteField("RenderOrder2D", fieldWriter => fieldWriter.WriteByte(0));
        writer.WriteField("LayerMask", fieldWriter => fieldWriter.WriteByte(1));
        return writer.BuildPayload();
    }

    static byte[] BuildAutomaticRuntimeSpriteComponentPayload(string textureRelativePath) {
        SpriteComponent spriteComponent = new() {
            Texture = new ManagedRuntimeTexture {
                Width = 128,
                Height = 128
            },
            SourceRect = new float4(0f, 0f, 1f, 1f),
            Size = new int2(320, 180),
            Color = new byte4(255, 255, 255, 255),
        };
        EntityComponentSaveState saveState = new();
        saveState.SetAssetReference("Texture", CreateSceneReference(SceneAssetReferenceSourceKind.FileSystem, textureRelativePath, string.Empty, string.Empty));

        ScriptComponentReflectionSchema schema = new ScriptComponentReflectionSchemaBuilder().Build(typeof(SpriteComponent));
        using MemoryStream stream = new();
        using EngineBinaryWriter writer = EngineBinaryWriter.Create(stream, EngineBinaryEndianness.LittleEndian);
        writer.WriteByte(AutomaticScriptComponentRuntimeDeserializer.CurrentVersion);
        writer.WriteInt32(schema.Members.Count);
        for (int memberIndex = 0; memberIndex < schema.Members.Count; memberIndex++) {
            WriteAutomaticSupportedMemberValue(writer, schema.Members[memberIndex], spriteComponent, saveState);
        }

        return stream.ToArray();
    }

    static byte[] BuildMeshComponentPayload(string modelRelativePath, string materialRelativePath) {
        using MemoryStream stream = new();
        using EngineBinaryWriter writer = EngineBinaryWriter.Create(stream, EngineBinaryEndianness.LittleEndian);
        writer.WriteByte(1);
        WriteOptionalReference(writer, CreateSceneReference(SceneAssetReferenceSourceKind.FileSystem, modelRelativePath, string.Empty, string.Empty));
        WriteOptionalReference(writer, CreateSceneReference(SceneAssetReferenceSourceKind.FileSystem, materialRelativePath, string.Empty, string.Empty));
        writer.WriteByte(0);
        return stream.ToArray();
    }

    static byte[] BuildMeshComponentPayloadVersion2(string modelRelativePath, IReadOnlyList<string> materialRelativePaths) {
        SceneAssetReference modelReference = CreateSceneReference(SceneAssetReferenceSourceKind.FileSystem, modelRelativePath, string.Empty, string.Empty);
        SceneAssetReference[] materialReferences = new SceneAssetReference[materialRelativePaths.Count];
        for (int materialIndex = 0; materialIndex < materialRelativePaths.Count; materialIndex++) {
            materialReferences[materialIndex] = CreateSceneReference(SceneAssetReferenceSourceKind.FileSystem, materialRelativePaths[materialIndex], string.Empty, string.Empty);
        }

        return BuildMeshComponentPayloadVersion2(modelReference, materialReferences);
    }

    static byte[] BuildMeshComponentPayloadVersion2(SceneAssetReference modelReference, IReadOnlyList<SceneAssetReference> materialReferences) {
        MeshComponent meshComponent = new() {
            RenderOrder3D = 0
        };
        if (modelReference != null) {
            meshComponent.Model = new TestRuntimeModel();
        }

        RuntimeMaterial[] runtimeMaterials = new RuntimeMaterial[materialReferences.Count];
        for (int materialIndex = 0; materialIndex < materialReferences.Count; materialIndex++) {
            runtimeMaterials[materialIndex] = new RuntimeMaterial();
        }

        meshComponent.SetMaterials(runtimeMaterials);

        EntityComponentSaveState saveState = new();
        if (modelReference != null) {
            saveState.SetAssetReference("Model", modelReference);
        }

        for (int materialIndex = 0; materialIndex < materialReferences.Count; materialIndex++) {
            saveState.SetAssetReference($"Materials[{materialIndex}]", materialReferences[materialIndex]);
        }

        ComponentPersistenceRegistry persistenceRegistry = new();
        return persistenceRegistry.GetDescriptor(meshComponent).SerializeComponent(meshComponent, 0, saveState).Payload;
    }

    /// <summary>
    /// Builds one serialized cube model payload that matches the staged PS2 model contract used by build tests.
    /// </summary>
    /// <returns>Serialized model asset bytes for a unit cube mesh.</returns>
    static byte[] BuildSerializedCubeModelBytes() {
        ModelAsset cubeModelAsset = ModelUtils.GenerateCubeMesh(
            new float3(0f, 0f, 0f),
            new float3(1f, 1f, 1f));
        return helengine.files.AssetSerializer.SerializeToBytes(cubeModelAsset);
    }

    /// <summary>
    /// Builds one serialized PS2-native texture payload that matches the staged runtime texture contract used by build tests.
    /// </summary>
    /// <returns>Serialized PS2 texture asset bytes for a single opaque white pixel.</returns>
    static byte[] BuildSerializedPs2TextureAssetBytes() {
        Ps2TextureAsset textureAsset = new() {
            Width = 1,
            Height = 1,
            Format = Ps2TextureFormat.Rgba32,
            AlphaMode = Ps2TextureAlphaMode.Full,
            PixelData = new byte[] { 255, 255, 255, 255 },
            PaletteData = Array.Empty<byte>()
        };
        return Ps2AssetSerializer.SerializeToBytes(textureAsset);
    }

    static SceneAssetReference CreateSceneReference(SceneAssetReferenceSourceKind sourceKind, string relativePath, string providerId, string assetId) {
        MethodInfo method = typeof(global::helengine.SceneAssetReferenceFactory).GetMethod(
            "Rehydrate",
            BindingFlags.Static | BindingFlags.NonPublic, null,
            [typeof(SceneAssetReferenceSourceKind), typeof(string), typeof(string), typeof(string)], null)
            ?? throw new InvalidOperationException("SceneAssetReferenceFactory.Rehydrate was not found.");
        return (SceneAssetReference)method.Invoke(null, [sourceKind, relativePath, providerId, assetId]);
    }

    static SceneAssetReference ReadTextFontReference(SceneComponentAssetRecord record) {
        using MemoryStream stream = new(record.Payload ?? Array.Empty<byte>(), false);
        using EngineBinaryReader reader = EngineBinaryReader.Create(stream, EngineBinaryEndianness.LittleEndian);
        Assert.Equal(1, reader.ReadByte());
        return ReadOptionalReference(reader);
    }

    static SceneAssetReference ReadTaggedSpriteTextureReference(SceneComponentAssetRecord record) {
        EditorTaggedSceneComponentFieldReader reader = new(record.Payload ?? Array.Empty<byte>());
        if (!reader.TryGetFieldReader("TextureReference", out EngineBinaryReader textureReferenceReader)) {
            throw new InvalidOperationException("Sprite payload did not contain a TextureReference field.");
        }

        using (textureReferenceReader) {
            return SceneComponentBinaryFieldEncoding.ReadOptionalReference(textureReferenceReader);
        }
    }

    static SceneAssetReference ReadAutomaticRuntimeSpriteTextureReference(SceneComponentAssetRecord record) {
        ScriptComponentReflectionSchema schema = new ScriptComponentReflectionSchemaBuilder().Build(typeof(SpriteComponent));
        using MemoryStream stream = new(record.Payload ?? Array.Empty<byte>(), false);
        using EngineBinaryReader reader = EngineBinaryReader.Create(stream, EngineBinaryEndianness.LittleEndian);
        Assert.Equal(AutomaticScriptComponentRuntimeDeserializer.CurrentVersion, reader.ReadByte());
        Assert.Equal(schema.Members.Count, reader.ReadInt32());
        for (int memberIndex = 0; memberIndex < schema.Members.Count; memberIndex++) {
            ScriptComponentReflectionMember member = schema.Members[memberIndex];
            if (AutomaticComponentAssetReferenceSupport.IsSupportedAssetReferenceType(member.ValueType)) {
                SceneAssetReference reference = ReadOptionalReference(reader);
                if (string.Equals(member.Name, "Texture", StringComparison.Ordinal)) {
                    return reference;
                }

                continue;
            }

            ReadAutomaticSupportedValue(reader, member.ValueType);
        }

        throw new InvalidOperationException("Automatic runtime sprite payload did not contain a Texture asset reference.");
    }

    static SceneAssetReference ReadTaggedFpsFontReference(SceneComponentAssetRecord record) {
        EditorTaggedSceneComponentFieldReader reader = new(record.Payload ?? Array.Empty<byte>());
        if (!reader.TryGetFieldReader("Font", out EngineBinaryReader fontReferenceReader)
            && !reader.TryGetFieldReader("FontReference", out fontReferenceReader)) {
            throw new InvalidOperationException("FPS payload did not contain a Font or FontReference field.");
        }

        using (fontReferenceReader) {
            return SceneComponentBinaryFieldEncoding.ReadOptionalReference(fontReferenceReader);
        }
    }

    static SceneAssetReference ReadAutomaticRuntimeFpsFontReference(SceneComponentAssetRecord record) {
        using MemoryStream stream = new(record.Payload ?? Array.Empty<byte>(), false);
        using EngineBinaryReader reader = EngineBinaryReader.Create(stream, EngineBinaryEndianness.LittleEndian);
        Assert.Equal(AutomaticScriptComponentRuntimeDeserializer.CurrentVersion, reader.ReadByte());
        Assert.Equal(7, reader.ReadInt32());
        Assert.Equal(string.Empty, reader.ReadString());
        return ReadOptionalReference(reader);
    }

    static byte[] BuildAutomaticTaggedFpsComponentPayload(string fontRelativePath) {
        AutomaticScriptComponentPersistenceDescriptor descriptor = new(new ScriptComponentReflectionSchemaBuilder());
        FPSComponent fpsComponent = new() {
            Font = CreateTestFontAsset(),
            RefreshIntervalSeconds = 0.5d,
            Padding = new int2(8, 6),
            FontScale = 1f,
            AdditionalText = "Return: Start"
        };
        EntityComponentSaveState saveState = new();
        saveState.SetAssetReference("Font", CreateSceneReference(SceneAssetReferenceSourceKind.FileSystem, fontRelativePath, string.Empty, string.Empty));

        return descriptor.SerializeComponent(fpsComponent, 0, saveState).Payload;
    }

    static byte[] BuildAutomaticRuntimeFpsComponentPayload(string fontRelativePath) {
        AutomaticScriptComponentPersistenceDescriptor descriptor = new(new ScriptComponentReflectionSchemaBuilder());
        FPSComponent fpsComponent = new() {
            Font = CreateTestFontAsset(),
            RefreshIntervalSeconds = 0.5d,
            Padding = new int2(8, 6),
            FontScale = 1f,
            AdditionalText = string.Empty
        };
        EntityComponentSaveState saveState = new();
        saveState.SetAssetReference("Font", CreateSceneReference(SceneAssetReferenceSourceKind.FileSystem, fontRelativePath, string.Empty, string.Empty));

        ScriptComponentReflectionSchema schema = new ScriptComponentReflectionSchemaBuilder().Build(typeof(FPSComponent));
        using MemoryStream stream = new();
        using EngineBinaryWriter writer = EngineBinaryWriter.Create(stream, EngineBinaryEndianness.LittleEndian);
        writer.WriteByte(AutomaticScriptComponentRuntimeDeserializer.CurrentVersion);
        writer.WriteInt32(schema.Members.Count);
        for (int memberIndex = 0; memberIndex < schema.Members.Count; memberIndex++) {
            WriteAutomaticSupportedMemberValue(writer, schema.Members[memberIndex], fpsComponent, saveState);
        }

        return stream.ToArray();
    }

    static FontAsset CreateTestFontAsset() {
        Dictionary<char, FontChar> characters = new() {
            ['A'] = new FontChar(new float4(0f, 0f, 8f, 12f), 0f, 8f, 0f, 0f)
        };
        return new FontAsset(
            new FontInfo("Test", 16, 4f),
            new ManagedRuntimeTexture {
                Width = 128,
                Height = 128
            },
            characters,
            16f,
            128,
            128);
    }

    static void WriteAutomaticSupportedMemberValue(
        EngineBinaryWriter writer,
        ScriptComponentReflectionMember member,
        Component component,
        EntityComponentSaveState saveState) {
        MethodInfo method = typeof(AutomaticScriptComponentPersistenceDescriptor).GetMethod(
            "WriteSupportedMemberValue",
            BindingFlags.Static | BindingFlags.NonPublic);
        Assert.NotNull(method);
        method.Invoke(null, [writer, member, component, saveState]);
    }

    static object ReadAutomaticSupportedValue(EngineBinaryReader reader, Type valueType) {
        MethodInfo method = typeof(AutomaticScriptComponentPersistenceDescriptor).GetMethod(
            "ReadSupportedValue",
            BindingFlags.Static | BindingFlags.NonPublic,
            null,
            [typeof(EngineBinaryReader), typeof(Type)],
            null);
        Assert.NotNull(method);
        return method.Invoke(null, [reader, valueType]);
    }


    static void ReadMeshReferencesVersion2(
        SceneComponentAssetRecord record,
        out SceneAssetReference modelReference,
        out SceneAssetReference[] materialReferences,
        out byte renderOrder3D) {
        using MemoryStream stream = new(record.Payload ?? Array.Empty<byte>(), false);
        using EngineBinaryReader reader = EngineBinaryReader.Create(stream, EngineBinaryEndianness.LittleEndian);
        modelReference = SceneComponentBinaryFieldEncoding.ReadOptionalReference(reader);
        materialReferences = SceneComponentBinaryFieldEncoding.ReadOptionalReferenceArray(reader);
        renderOrder3D = reader.ReadByte();
    }

    static SceneAssetReference ReadOptionalReference(EngineBinaryReader reader) {
        return global::helengine.SceneAssetReferenceFactory.ReadOptionalReference(reader);
    }

    static void WriteOptionalReference(EngineBinaryWriter writer, SceneAssetReference reference) {
        if (reference == null) {
            writer.WriteByte(0);
            return;
        }

        writer.WriteByte(1);
        writer.WriteInt32((int)reference.SourceKind);
        writer.WriteString(reference.RelativePath);
        writer.WriteString(reference.ProviderId);
        writer.WriteString(reference.AssetId);
    }

    /// <summary>
    /// Resolves one runtime-relative output path beneath one base directory.
    /// </summary>
    /// <param name="baseDirectory">Base directory that owns the runtime-relative file.</param>
    /// <param name="relativePath">Runtime-relative path stored in manifests and work items.</param>
    /// <returns>Absolute filesystem path for the runtime-relative file.</returns>
    static string ResolveRelativeOutputPathInDirectory(string baseDirectory, string relativePath) {
        if (string.IsNullOrWhiteSpace(baseDirectory)) {
            throw new ArgumentException("Base directory must be provided.", nameof(baseDirectory));
        }
        if (string.IsNullOrWhiteSpace(relativePath)) {
            throw new ArgumentException("Relative path must be provided.", nameof(relativePath));
        }

        return Path.Combine(baseDirectory, relativePath.Replace('/', Path.DirectorySeparatorChar));
    }

    /// <summary>
    /// Writes one minimal Wavefront OBJ source file that the editor cook service can import for mesh packaging.
    /// </summary>
    /// <param name="projectRoot">Project root that owns the source asset.</param>
    /// <param name="modelRelativePath">Project-relative model path to create.</param>
    static void WriteSourceModelAsset(string projectRoot, string modelRelativePath) {
        string sourceModelPath = ResolveProjectAssetPath(projectRoot, modelRelativePath);
        Directory.CreateDirectory(Path.GetDirectoryName(sourceModelPath)!);
        File.WriteAllText(sourceModelPath, "o Triangle\nv 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\nvt 1 0\nvt 0 1\nvn 0 0 1\nf 1/1/1 2/2/1 3/3/1\n");
    }

    /// <summary>
    /// Writes one packaged source font asset into the project assets root so the editor cook service can externalize its atlas through a PS2 work item.
    /// </summary>
    /// <param name="projectRoot">Project root that owns the source asset.</param>
    /// <param name="fontRelativePath">Project-relative source font path to create.</param>
    static void WritePackagedSourceFontAsset(string projectRoot, string fontRelativePath) {
        string fontSourcePath = ResolveProjectAssetPath(projectRoot, fontRelativePath);
        Directory.CreateDirectory(Path.GetDirectoryName(fontSourcePath)!);

        FontAsset fontAsset = new SingleGlyphFontImporter().ImportFont(new MemoryStream(new byte[] { 0x01 }), new FontAssetProcessorSettings());
        using FileStream stream = new(fontSourcePath, FileMode.Create, FileAccess.Write, FileShare.None);
        helengine.files.FontAssetBinarySerializer.Serialize(stream, fontAsset);
    }

    /// <summary>
    /// Resolves one installed Windows font file that can be used by PS2 builder tests requiring a real source font.
    /// </summary>
    /// <returns>Absolute source font path for a commonly installed Windows TrueType font.</returns>
    static string ResolveInstalledWindowsFontPath() {
        string windowsRootPath = Environment.GetFolderPath(Environment.SpecialFolder.Windows);
        string fontsRootPath = Path.Combine(windowsRootPath, "Fonts");
        string[] candidatePaths = [
            Path.Combine(fontsRootPath, "arial.ttf"),
            Path.Combine(fontsRootPath, "segoeui.ttf"),
            Path.Combine(fontsRootPath, "consola.ttf")
        ];

        for (int index = 0; index < candidatePaths.Length; index++) {
            string candidatePath = candidatePaths[index];
            if (File.Exists(candidatePath)) {
                return candidatePath;
            }
        }

        throw new InvalidOperationException("Could not locate a usable installed Windows TrueType font for the PS2 builder tests.");
    }

    /// <summary>
    /// Writes one material settings document that resolves through the PS2 builder's standard-shader translation path.
    /// </summary>
    /// <param name="projectRoot">Project root that owns the source asset.</param>
    /// <param name="materialRelativePath">Project-relative material path to write.</param>
    /// <param name="diffuseTextureAssetId">Imported texture asset id referenced by the material.</param>
    static void WritePs2StandardMaterialAsset(string projectRoot, string materialRelativePath, string diffuseTextureAssetId) {
        string materialPath = ResolveProjectAssetPath(projectRoot, materialRelativePath);
        Directory.CreateDirectory(Path.GetDirectoryName(materialPath)!);

        MaterialAssetImportSettings settings = new() {
            Importer = new AssetImporterSettings {
                ImporterId = "helengine.material",
                SourceChecksum = string.Empty,
                ProcessedAssetId = materialRelativePath
            },
            Processor = new MaterialAssetProcessorPlatformSettings()
        };
        settings.Processor.Platforms["ps2"] = new MaterialAssetProcessorSettings {
            SchemaId = "standard-shader",
            FieldValues = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase) {
                ["use-custom-shader"] = "false",
                ["texture-id"] = diffuseTextureAssetId ?? string.Empty,
                ["casts-shadow"] = "true",
                ["receives-shadow"] = "true",
                ["base-color"] = "#FFFFFFFF"
            }
        };

        MaterialAssetSettingsService settingsService = new(projectRoot);
        settingsService.Save(materialPath, settings);
    }

    /// <summary>
    /// Writes one scene asset that references a source texture and a packaged source font through tagged sprite and text component payloads.
    /// </summary>
    /// <param name="projectRoot">Project root that owns the source scene.</param>
    /// <param name="sceneId">Scene asset identifier to write.</param>
    /// <param name="textureRelativePath">Project-relative texture path referenced by the sprite component.</param>
    /// <param name="fontRelativePath">Project-relative font path referenced by the text component.</param>
    static void WriteSceneAssetWithSpriteAndFont(
        string projectRoot,
        string sceneId,
        string textureRelativePath,
        string fontRelativePath) {
        string scenePath = ResolveProjectAssetPath(projectRoot, sceneId);
        Directory.CreateDirectory(Path.GetDirectoryName(scenePath)!);

        SceneAsset sceneAsset = new() {
            Id = sceneId,
            RootEntities = [
                new SceneEntityAsset {
                    Id = 1u,
                    Name = "SpriteRoot",
                    LocalPosition = float3.Zero,
                    LocalScale = float3.One,
                    LocalOrientation = float4.Identity,
                    Components = [
                        new SceneComponentAssetRecord {
                            ComponentTypeId = "helengine.SpriteComponent",
                            ComponentIndex = 0,
                            Payload = BuildTaggedSpriteComponentPayload(textureRelativePath)
                        }
                    ],
                    Children = Array.Empty<SceneEntityAsset>()
                },
                new SceneEntityAsset {
                    Id = 2u,
                    Name = "TextRoot",
                    LocalPosition = float3.Zero,
                    LocalScale = float3.One,
                    LocalOrientation = float4.Identity,
                    Components = [
                        new SceneComponentAssetRecord {
                            ComponentTypeId = "helengine.TextComponent",
                            ComponentIndex = 0,
                            Payload = BuildTaggedTextComponentPayload(fontRelativePath)
                        }
                    ],
                    Children = Array.Empty<SceneEntityAsset>()
                }
            ]
        };

        File.WriteAllBytes(scenePath, helengine.files.AssetSerializer.SerializeToBytes(sceneAsset));
    }

    /// <summary>
    /// Writes one source texture file and returns the editor-generated imported texture asset id for the selected target platform.
    /// </summary>
    /// <param name="projectRoot">Project root that owns the source asset.</param>
    /// <param name="textureRelativePath">Project-relative texture path to create.</param>
    /// <param name="extension">Registered texture importer extension for the test asset.</param>
    /// <param name="platformId">Current target platform id used while generating import settings.</param>
    /// <returns>Importer-resolved texture asset id for the written source texture.</returns>
    static string WriteSourceTextureAssetAndReturnAssetId(string projectRoot, string textureRelativePath, string extension, string platformId) {
        string textureSourcePath = ResolveProjectAssetPath(projectRoot, textureRelativePath);
        Directory.CreateDirectory(Path.GetDirectoryName(textureSourcePath)!);
        File.WriteAllBytes(textureSourcePath, [1, 2, 3, 4]);

        ContentManager contentManager = new(new HostFileSystemContentStreamSource(projectRoot));
        AssetImportManager assetImportManager = new(projectRoot, contentManager);
        assetImportManager.CurrentPlatformId = platformId;
        assetImportManager.RegisterTextureImporter(new TextureImporterRegistration("test-texture", new SinglePixelTextureImporter(), [extension]));

        TextureAssetImportSettings settings;
        Assert.True(assetImportManager.TryLoadOrCreateTextureImportSettings(textureSourcePath, out settings));
        Assert.NotNull(settings);
        Assert.NotNull(settings.Importer);
        Assert.False(string.IsNullOrWhiteSpace(settings.Importer.ProcessedAssetId));
        return settings.Importer.ProcessedAssetId;
    }

    /// <summary>
    /// Invokes the editor-owned platform asset cook service through reflection so PS2 builder tests can verify the real manifest-to-builder flow without widening editor internals.
    /// </summary>
    /// <param name="projectRoot">Project root that owns the source assets.</param>
    /// <param name="buildRoot">Build root where the editor cook service writes cooked artifacts.</param>
    /// <param name="platformDefinition">Platform definition supplied to the cook service.</param>
    /// <param name="materialBuilder">Builder used when translating schema-driven material settings.</param>
    /// <returns>Editor-owned build manifest emitted by the cook service.</returns>
    static PlatformBuildManifest InvokeEditorPlatformAssetCookServiceCook(
        string projectRoot,
        string buildRoot,
        PlatformDefinition platformDefinition,
        helengine.baseplatform.Builders.IPlatformAssetBuilder materialBuilder) {
        Assembly editorAssembly = typeof(TextureImporterRegistration).Assembly;
        Type serviceType = editorAssembly.GetType("helengine.editor.EditorPlatformAssetCookService", true)
            ?? throw new InvalidOperationException("EditorPlatformAssetCookService type was not found.");
        object service = Activator.CreateInstance(
            serviceType,
            projectRoot,
            "1.0.0-engine",
            "game",
            "1.0.0",
            new IAssetImporterRegistration[] {
                new TextureImporterRegistration("test-texture", new SinglePixelTextureImporter(), [".png"]),
                new FontImporterRegistration("test-font", new SingleGlyphFontImporter(), [".hefont"])
            },
            new SingleGlyphFontImporter().ImportFont(new MemoryStream(new byte[] { 0x01 }), new FontAssetProcessorSettings()),
            null,
            null) ?? throw new InvalidOperationException("EditorPlatformAssetCookService could not be created.");
        MethodInfo cookMethod = serviceType.GetMethod("Cook", BindingFlags.Instance | BindingFlags.Public)
            ?? throw new InvalidOperationException("EditorPlatformAssetCookService.Cook was not found.");
        object manifest = cookMethod.Invoke(
            service,
            [
                platformDefinition,
                new[] { "Main" },
                buildRoot,
                new[] { "ps2" },
                materialBuilder,
                string.Empty,
                string.Empty
            ]) ?? throw new InvalidOperationException("EditorPlatformAssetCookService.Cook returned null.");

        return Assert.IsType<PlatformBuildManifest>(manifest);
    }

    /// <summary>
    /// Resolves one project-relative source asset path beneath the project `assets` directory.
    /// </summary>
    /// <param name="projectRoot">Project root that owns the source assets.</param>
    /// <param name="relativePath">Project-relative asset path.</param>
    /// <returns>Absolute path beneath the project `assets` directory.</returns>
    static string ResolveProjectAssetPath(string projectRoot, string relativePath) {
        if (string.IsNullOrWhiteSpace(projectRoot)) {
            throw new ArgumentException("Project root must be provided.", nameof(projectRoot));
        }
        if (string.IsNullOrWhiteSpace(relativePath)) {
            throw new ArgumentException("Relative path must be provided.", nameof(relativePath));
        }

        return Path.Combine(projectRoot, "assets", relativePath.Replace('/', Path.DirectorySeparatorChar));
    }

    /// <summary>
    /// Creates a manifest that carries one PS2 texture cook work item and no staged cooked artifacts.
    /// </summary>
    /// <param name="sourceTexturePath">Absolute source image path.</param>
    /// <param name="outputRelativePath">Runtime-relative output path the builder must write.</param>
    /// <param name="serializedSettings">Serialized PS2 texture settings payload.</param>
    /// <returns>Manifest configured for one texture work item.</returns>
    static PlatformBuildManifest CreateManifestWithTextureWorkItem(
        string sourceTexturePath,
        string sourceAssetKind,
        string outputRelativePath,
        string outputLogicalArtifactId,
        string serializedSettings) {
        return new PlatformBuildManifest(
            3,
            "project",
            "1.0.0",
            "1.0.0",
            "ps2",
            "1.0.0",
            "Scenes/Main.helen",
            [
                new PlatformBuildScene(
                    "Scenes/Main.helen",
                    "Main",
                    "cooked/scenes/main.hasset",
                    Array.Empty<PlatformBuildPayloadReference>(),
                    [
                        new KeyValuePair<string, string>("cooked-relative-path", "cooked/scenes/main.hasset")
                    ])
            ],
            Array.Empty<PlatformBuildAsset>(),
            [
                new PlatformBuildArtifact("cooked/scenes/main.hasset", "scene:main", "sha256:scene", "scene", "ps2-default")
            ],
            Array.Empty<PlatformBuildCodeModule>(),
            Array.Empty<PlatformArtifactPlacement>(),
            new PlatformContainerWritePlan("ps2-disc-layout", Array.Empty<PlatformContainerArtifact>()),
            [
                new PlatformCookWorkItem(
                    sourceAssetKind + ":logo",
                    sourceTexturePath,
                    sourceAssetKind,
                    "ps2",
                    "runtime-texture",
                    outputRelativePath,
                    outputLogicalArtifactId,
                    "sha256:source",
                    "sha256:settings",
                    serializedSettings,
                    Array.Empty<PlatformCookWorkItemMetadata>())
            ],
            PlatformBuildRuntimeFeatureManifest.Empty);
    }

    /// <summary>
    /// Creates the standard PS2 build request used by builder tests that operate on staged work-item outputs.
    /// </summary>
    /// <param name="manifest">Build manifest supplied to the builder.</param>
    /// <param name="outputRoot">Root output directory for the build.</param>
    /// <param name="workingRoot">Working directory used by the builder.</param>
    /// <param name="generatedCoreRoot">Generated core root supplied to the builder.</param>
    /// <returns>Configured PS2 build request.</returns>
    static PlatformBuildRequest CreateBuildRequest(
        PlatformBuildManifest manifest,
        string outputRoot,
        string workingRoot,
        string generatedCoreRoot) {
        return new PlatformBuildRequest(
            manifest,
            [
                new PlatformBuildTargetVariant("ps2-default", "ps2", "ps2", "ps2-default")
            ],
            [
                new PlatformCookProfile(
                    "ps2-default",
                    "PS2 Default",
                    new PlatformCookProfileCapabilities(
                        "ps2",
                        "raw",
                        "pcm",
                        "ps2-scene-v1",
                        PlatformSerializationEndianness.LittleEndian))
            ],
            outputRoot,
            workingRoot,
            "ps2-default",
            Ps2TestGraphicsSelection.ProfileId,
            "default",
            new Dictionary<string, string>(),
            Ps2TestGraphicsSelection.CreateOptionValues("ntsc-640x448i"),
            new Dictionary<string, string>(),
            generatedCoreRoot,
            "ps2-install-tree",
            "disc-layout",
            nativeObjectCacheRoot: Path.Combine(workingRoot, "native-cache"));
    }

    /// <summary>
    /// Creates a one-pixel PNG payload used by work-item execution tests.
    /// </summary>
    /// <returns>One-pixel PNG file bytes.</returns>
    static byte[] CreateSinglePixelPngBytes() {
        return Convert.FromBase64String("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVQIHWP4////fwAJ+wP9KobjigAAAABJRU5ErkJggg==");
    }

    /// <summary>
    /// Provides one concrete runtime-model placeholder so mesh payload persistence can follow the current editor contract.
    /// </summary>
    sealed class TestRuntimeModel : RuntimeModel {
    }

    sealed class FakePs2NativeBuildExecutor : IPs2NativeBuildExecutor {
        public Ps2BuildWorkspace LastWorkspace { get; private set; }
        public bool PackageIsoCalled { get; private set; }

        public void Build(Ps2BuildWorkspace workspace, CancellationToken cancellationToken) {
            LastWorkspace = workspace ?? throw new ArgumentNullException(nameof(workspace));
            string executableDirectoryPath = Path.GetDirectoryName(workspace.NativeExecutablePath)!;
            Directory.CreateDirectory(executableDirectoryPath);
            File.WriteAllText(workspace.NativeExecutablePath, "elf");
        }

        public void PackageIso(Ps2BuildWorkspace workspace, CancellationToken cancellationToken) {
            LastWorkspace = workspace ?? throw new ArgumentNullException(nameof(workspace));
            PackageIsoCalled = true;
            Directory.CreateDirectory(Path.GetDirectoryName(workspace.IsoOutputPath)!);
            File.WriteAllText(workspace.IsoOutputPath, "iso");
        }
    }
}





