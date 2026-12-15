using System.Text.Json;

namespace ObsImageSourceConverter;

internal enum ImageKind { Standard, Async }

internal sealed record ImageSource(
    string Name, string File, ImageKind Kind, TextToken Id, TextToken? VersionedId);

internal readonly record struct TextToken(string Value, int Offset, int Length);

internal sealed class SceneCollection
{
    private const string StandardId = "image_source";
    private const string AsyncId = "xObsAsyncImageSource";

    public byte[] Original { get; }
    public IReadOnlyList<ImageSource> Images { get; }

    private SceneCollection(byte[] original, List<ImageSource> images)
    {
        Original = original;
        Images = images;
    }

    public static SceneCollection Parse(byte[] original)
    {
        int bomLength = original.AsSpan().StartsWith("\uFEFF"u8) ? 3 : 0;
        var reader = new Utf8JsonReader(original.AsSpan(bomLength),
            new JsonReaderOptions { MaxDepth = 2048 });
        if (!reader.Read() || reader.TokenType != JsonTokenType.StartObject)
            throw new InvalidDataException("OBS 장면 모음 JSON 파일을 선택하세요.");

        List<ImageSource>? images = null;
        while (reader.Read() && reader.TokenType == JsonTokenType.PropertyName)
        {
            bool isSources = reader.ValueTextEquals("sources"u8);
            reader.Read();
            if (!isSources)
            {
                reader.Skip();
                continue;
            }

            if (images is not null || reader.TokenType != JsonTokenType.StartArray)
                throw new InvalidDataException("장면 모음의 sources 목록 형식이 올바르지 않습니다.");

            // OBS stores input definitions here. Scene items and filters reference other data.
            images = new List<ImageSource>();
            while (reader.Read() && reader.TokenType != JsonTokenType.EndArray)
            {
                if (reader.TokenType != JsonTokenType.StartObject)
                    throw new InvalidDataException("장면 모음의 소스 정의 형식이 올바르지 않습니다.");
                if (ReadSource(ref reader, bomLength) is { } source)
                    images.Add(source);
            }
        }

        if (reader.TokenType != JsonTokenType.EndObject || reader.Read() || images is null)
            throw new InvalidDataException("OBS 장면 모음의 sources 목록을 찾을 수 없습니다.");

        return new SceneCollection(original, images);
    }

    private static ImageSource? ReadSource(ref Utf8JsonReader reader, int bomLength)
    {
        string name = "";
        string file = "";
        TextToken? id = null;
        TextToken? versionedId = null;
        bool seenId = false;
        bool seenVersionedId = false;

        while (reader.Read() && reader.TokenType == JsonTokenType.PropertyName)
        {
            string property = reader.GetString()!;
            reader.Read();
            switch (property)
            {
                case "id":
                    if (seenId)
                        throw new InvalidDataException("중복된 소스 id가 있습니다.");
                    seenId = true;
                    id = ReadToken(ref reader, bomLength);
                    break;
                case "versioned_id":
                    if (seenVersionedId)
                        throw new InvalidDataException("중복된 소스 versioned_id가 있습니다.");
                    seenVersionedId = true;
                    versionedId = ReadToken(ref reader, bomLength);
                    break;
                case "name" when reader.TokenType == JsonTokenType.String:
                    name = reader.GetString()!;
                    break;
                case "settings" when reader.TokenType == JsonTokenType.StartObject:
                    file = ReadImagePath(ref reader);
                    break;
            }
            reader.Skip();
        }

        if (id is not { Value: StandardId or AsyncId } recognizedId ||
            (seenVersionedId && versionedId is null))
            return null;

        // libobs uses versioned_id when present and nonempty, falling back to id.
        if (versionedId is { Value.Length: 0 })
            versionedId = null;
        string effectiveId = versionedId?.Value ?? recognizedId.Value;
        return effectiveId switch
        {
            StandardId => new ImageSource(name, file, ImageKind.Standard, recognizedId, versionedId),
            AsyncId => new ImageSource(name, file, ImageKind.Async, recognizedId, versionedId),
            _ => null
        };
    }

    private static string ReadImagePath(ref Utf8JsonReader reader)
    {
        string path = "";
        while (reader.Read() && reader.TokenType == JsonTokenType.PropertyName)
        {
            bool isFile = reader.ValueTextEquals("file"u8);
            reader.Read();
            if (isFile && reader.TokenType == JsonTokenType.String)
                path = reader.GetString()!;
            reader.Skip();
        }
        return path;
    }

    private static TextToken? ReadToken(ref Utf8JsonReader reader, int bomLength) =>
        reader.TokenType == JsonTokenType.String
            ? new TextToken(reader.GetString()!, checked((int)reader.TokenStartIndex + bomLength),
                checked((int)(reader.BytesConsumed - reader.TokenStartIndex)))
            : null;

    public byte[] Convert(IEnumerable<ImageSource> sources, ImageKind target)
    {
        string targetId = target == ImageKind.Async ? AsyncId : StandardId;
        ReadOnlySpan<byte> replacement = target == ImageKind.Async
            ? "\"xObsAsyncImageSource\""u8 : "\"image_source\""u8;
        var fields = new List<TextToken>();
        foreach (ImageSource source in sources.Where(source => source.Kind != target))
        {
            fields.Add(source.Id);
            if (source.VersionedId is { } versionedId)
                fields.Add(versionedId);
        }

        using var output = new MemoryStream(Original.Length);
        int copied = 0;
        foreach (TextToken field in fields.OrderBy(field => field.Offset))
        {
            if (field.Value == targetId)
                continue;
            output.Write(Original.AsSpan(copied, field.Offset - copied));
            output.Write(replacement);
            copied = field.Offset + field.Length;
        }
        output.Write(Original.AsSpan(copied));
        return output.ToArray();
    }
}
