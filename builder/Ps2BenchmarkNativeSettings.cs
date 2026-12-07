using System.Globalization;
using System.Text.Json;
using System.Text.RegularExpressions;

namespace helengine.ps2.builder;

/// <summary>
/// Validates one explicit private benchmark request before any value reaches Make or its shell.
/// </summary>
internal static class Ps2BenchmarkNativeSettings {
    /// <summary>Limits this small build request independently of unreliable placeholder file-size metadata.</summary>
    const int MaximumConfigBytes = 65536;

    /// <summary>
    /// Returns no extra arguments for ordinary builds, or validated benchmark arguments for an explicit request.
    /// </summary>
    /// <returns>Ordered Make variables; the generated numeric and profiler policies remain authoritative.</returns>
    public static IReadOnlyList<string> ReadArguments() {
        string path = Environment.GetEnvironmentVariable("HELENGINE_PS2_BENCHMARK_CONFIG");
        if (string.IsNullOrEmpty(path)) {
            return [];
        }

        JsonDocument document;
        try {
            using FileStream stream = File.OpenRead(path);
            byte[] bytes = new byte[MaximumConfigBytes + 1];
            int count = 0;
            while (count < bytes.Length) {
                int read = stream.Read(bytes, count, bytes.Length - count);
                if (read == 0) { break; }
                count += read;
            }
            if (count > MaximumConfigBytes) {
                throw new InvalidOperationException("PS2 benchmark configuration exceeds its byte limit.");
            }
            int prefix = count >= 3 && bytes[0] == 239 && bytes[1] == 187 && bytes[2] == 191 ? 3 : 0;
            document = JsonDocument.Parse(new ReadOnlyMemory<byte>(bytes, prefix, count - prefix));
        } catch (Exception exception) when (exception is JsonException || exception is IOException || exception is UnauthorizedAccessException) {
            throw new InvalidOperationException("Cannot read the explicit PS2 benchmark configuration.", exception);
        }

        using (document) {
            JsonElement root = document.RootElement;
            if (root.ValueKind != JsonValueKind.Object) {
                throw new InvalidOperationException("PS2 benchmark configuration must be an object.");
            }
            HashSet<string> names = new HashSet<string>(StringComparer.Ordinal);
            foreach (JsonProperty property in root.EnumerateObject()) {
                if (!names.Add(property.Name)) {
                    throw new InvalidOperationException("Duplicate PS2 benchmark property: " + property.Name);
                }
            }

            foreach (string name in names) {
                if (name != "mode" && name != "scene" && name != "scene_guid" && name != "capture_id"
                    && name != "warmup_app_frames" && name != "requested_app_frames" && name != "iteration") {
                    throw new InvalidOperationException("Unknown PS2 benchmark property: " + name);
                }
            }

            string mode = GetToken(root, "mode");
            if (mode != "baseline" && mode != "trace") {
                throw new InvalidOperationException("PS2 benchmark mode must be baseline or trace.");
            }
            string scene = GetToken(root, "scene");
            string sceneId = GetToken(root, "scene_guid");
            string captureId = GetToken(root, "capture_id");
            uint warmup = GetUInt32(root, "warmup_app_frames");
            uint frames = GetUInt32(root, "requested_app_frames");
            uint iteration = GetUInt32(root, "iteration");
            if (warmup > 30 || frames == 0 || frames > (mode == "baseline" ? 30u : 3u)) {
                throw new InvalidOperationException("PS2 benchmark frame request exceeds its fixed storage.");
            }

            return [
                "PS2_BENCHMARK_BASELINE=" + (mode == "baseline" ? "1" : "0"),
                "PS2_BENCHMARK_TRACE=" + (mode == "trace" ? "1" : "0"),
                "PS2_BENCHMARK_SCENE=" + scene,
                "PS2_BENCHMARK_SCENE_GUID=" + sceneId,
                "PS2_BENCHMARK_CAPTURE_ID=" + captureId,
                "PS2_BENCHMARK_WARMUP_FRAMES=" + warmup.ToString(CultureInfo.InvariantCulture),
                "PS2_BENCHMARK_MEASURED_FRAMES=" + frames.ToString(CultureInfo.InvariantCulture),
                "PS2_BENCHMARK_ITERATION=" + iteration.ToString(CultureInfo.InvariantCulture),
                "PS2_MENU_BENCHMARK=0"
            ];
        }
    }

    /// <summary>Requires an immutable existing SDK image for benchmark builds without changing ordinary image behavior.</summary>
    /// <param name="benchmarkEnabled">Whether the validated benchmark request contains Make arguments.</param>
    /// <returns>The exact immutable image id for a benchmark, or an empty token for ordinary builds.</returns>
    public static string ReadSdkImage(bool benchmarkEnabled) {
        if (!benchmarkEnabled) {
            return string.Empty;
        }
        string image = Environment.GetEnvironmentVariable("HELENGINE_PS2_BENCHMARK_SDK_IMAGE");
        if (image == null || !Regex.IsMatch(image, "\\Asha256:[a-f0-9]{64}\\z", RegexOptions.CultureInvariant)) {
            throw new InvalidOperationException("HELENGINE_PS2_BENCHMARK_SDK_IMAGE must contain an exact immutable sha256 image id.");
        }
        return image;
    }

    /// <summary>Reads an ASCII token that is safe in the Make/compiler command flow.</summary>
    /// <param name="root">Configuration object.</param>
    /// <param name="name">Required property name.</param>
    /// <returns>The validated token.</returns>
    static string GetToken(JsonElement root, string name) {
        if (!root.TryGetProperty(name, out JsonElement value) || value.ValueKind != JsonValueKind.String) {
            throw new InvalidOperationException("Missing PS2 benchmark token: " + name);
        }
        string token = value.GetString();
        if (token == null || !Regex.IsMatch(token, "\\A[A-Za-z0-9_.-]{1,80}\\z", RegexOptions.CultureInvariant)) {
            throw new InvalidOperationException("Invalid PS2 benchmark token: " + name);
        }
        return token;
    }

    /// <summary>Reads an exact unsigned configuration integer without accepting floating point values.</summary>
    /// <param name="root">Configuration object.</param>
    /// <param name="name">Required property name.</param>
    /// <returns>The validated unsigned integer.</returns>
    static uint GetUInt32(JsonElement root, string name) {
        if (!root.TryGetProperty(name, out JsonElement value) || value.ValueKind != JsonValueKind.Number || !value.TryGetUInt32(out uint result)) {
            throw new InvalidOperationException("Invalid PS2 benchmark uint32: " + name);
        }
        return result;
    }
}
