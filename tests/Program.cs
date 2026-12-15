using System.Text;
using System.Text.Json;
using ObsImageSourceConverter;

const string sample = """
{
  "name": "검증 장면",
  "sources": [
    {"name":"배경", "id":"image_source", "versioned_id":"image_source", "uuid":"fixed",
      "settings":{"file":"C:/이미지/배경.png", "note":"image_source", "opaque":9007199254740993},
      "filters":[{"id":"test_filter","settings":{"id":"image_source"}}]},
    {"name":"로고", "id":"image_source", "settings":{"file":"C:/이미지/로고.png"}},
    {"name":"다른 버전", "id":"image_source", "versioned_id":"unknown_image_version"},
    {"name":"장면", "id":"scene", "settings":{"items":[{"name":"배경","source_uuid":"fixed","pos":{"x":1.250,"y":5},"locked":true}]}},
    {"name":"슬라이드 쇼", "id":"slideshow", "settings":{"file":"image_source"}}
  ],
  "groups":[{"name":"그룹", "id":"group", "settings":{"items":[{"name":"로고","visible":false}]}}],
  "modules":{"other":{"id":"image_source"}}
}
""";

byte[] original = Encode(sample);
SceneCollection parsed = SceneCollection.Parse(original);
Require(parsed.Images.Count == 2 && parsed.Images[0].Name == "배경" &&
    parsed.Images[1].File == "C:/이미지/로고.png", "Image definitions and Unicode paths");

string selectedText = sample.Replace(
    "\"id\":\"image_source\", \"versioned_id\":\"image_source\"",
    "\"id\":\"xObsAsyncImageSource\", \"versioned_id\":\"xObsAsyncImageSource\"");
byte[] selected = parsed.Convert([parsed.Images[0]], ImageKind.Async);
Require(selected.AsSpan().SequenceEqual(Encode(selectedText)), "Only selected type tokens change");
SceneCollection mixed = SceneCollection.Parse(selected);
Require(mixed.Images.Select(source => source.Kind).SequenceEqual([ImageKind.Async, ImageKind.Standard]),
    "Mixed collection after individual conversion");
Require(mixed.Convert([mixed.Images[0]], ImageKind.Standard).AsSpan().SequenceEqual(original),
    "Individual reversal preserves exact bytes");

string allText = selectedText.Replace(
    "\"name\":\"로고\", \"id\":\"image_source\"", "\"name\":\"로고\", \"id\":\"xObsAsyncImageSource\"");
byte[] all = mixed.Convert(mixed.Images, ImageKind.Async);
Require(all.AsSpan().SequenceEqual(Encode(allText)), "Batch conversion supports legacy sources");
SceneCollection asyncCollection = SceneCollection.Parse(all);
Require(asyncCollection.Convert(asyncCollection.Images, ImageKind.Standard).AsSpan().SequenceEqual(original),
    "Batch reversal preserves all unrelated bytes");
Require(asyncCollection.Convert(asyncCollection.Images, ImageKind.Async).AsSpan().SequenceEqual(all),
    "Repeated conversion is idempotent");

var fallback = SceneCollection.Parse(Encoding.UTF8.GetBytes("""
    {"sources":[
      {"id":"image\u005fsource","versioned_id":""},
      {"id":"image_source","versioned_id":"xObsAsyncImageSource"}
    ]}
    """));
Require(fallback.Images.Select(source => source.Kind).SequenceEqual([ImageKind.Standard, ImageKind.Async]),
    "Escaped IDs and OBS version fallback");
Require(SceneCollection.Parse(fallback.Convert(fallback.Images, ImageKind.Standard))
    .Images.All(source => source.Kind == ImageKind.Standard), "Mixed ID fields resolve in the target direction");
Require(SceneCollection.Parse(Encoding.UTF8.GetBytes("""{"sources":[]}""")).Images.Count == 0, "Empty collection");
Expect<InvalidDataException>(() => SceneCollection.Parse(Encoding.UTF8.GetBytes("""{"settings":{}}""")));
Expect<InvalidDataException>(() => SceneCollection.Parse(Encoding.UTF8.GetBytes("""{"sources":[],"sources":[]}""")));
Expect<JsonException>(() => SceneCollection.Parse(Encoding.UTF8.GetBytes("""{"sources":[{"id":"image_source"}]""")));
Expect<JsonException>(() => SceneCollection.Parse(Encoding.UTF8.GetBytes("""{"sources":[]} {"sources":[]}""")));

string work = Path.Combine(Path.GetTempPath(), "obs-image-converter-test-" + Guid.NewGuid().ToString("N"));
Directory.CreateDirectory(work);
try
{
    string path = Path.Combine(work, "검증 장면.json");
    File.WriteAllBytes(path, original);
    Expect<IOException>(() => CollectionFile.Replace(path, selected, all));
    Require(!Directory.Exists(CollectionFile.BackupDirectory(path)), "Stale edits do not create backups");
    Require(CollectionFile.Replace(path, original, original) is null, "No-op write");
    string backup = CollectionFile.Replace(path, original, selected)!;
    Require(File.ReadAllBytes(path).AsSpan().SequenceEqual(selected), "Selected change saved");
    Require(File.ReadAllBytes(backup).AsSpan().SequenceEqual(original), "First backup is byte-exact");
    string beforeRestore = CollectionFile.Replace(path, selected, File.ReadAllBytes(backup))!;
    Require(File.ReadAllBytes(path).AsSpan().SequenceEqual(original), "Restored exact original");
    Require(File.ReadAllBytes(beforeRestore).AsSpan().SequenceEqual(selected), "Pre-restore state backed up");
    Require(Directory.GetFiles(work, "*.tmp").Length == 0, "No temporary files left behind");
}
finally
{
    // This path was constructed directly under the system temp directory for this run.
    foreach (string file in Directory.GetFiles(work, "*", SearchOption.AllDirectories))
        File.Delete(file);
    foreach (string directory in Directory.GetDirectories(work, "*", SearchOption.AllDirectories)
        .OrderByDescending(directory => directory.Length))
        Directory.Delete(directory);
    Directory.Delete(work);
}

if (args is [string mode, string collectionPath] && mode == "--prepare-obs-fixture")
{
    string path = Path.GetFullPath(collectionPath);
    SceneCollection fixture = SceneCollection.Parse(File.ReadAllBytes(path));
    var images = fixture.Images.Where(image => image.Kind == ImageKind.Standard).ToArray();
    Require(images.Length == 2, "OBS fixture contains two standard images");
    CollectionFile.Replace(path, fixture.Original, fixture.Convert([images[0]], ImageKind.Async));
}
Console.WriteLine("PASS: selected and batch conversion, reversal, exact backups, invalid input and stale-write handling");

static byte[] Encode(string json) => [.. Encoding.UTF8.GetPreamble(), .. Encoding.UTF8.GetBytes(json)];

static void Require(bool condition, string description)
{
    if (!condition)
        throw new InvalidOperationException(description);
}

static void Expect<TException>(Action action) where TException : Exception
{
    try
    {
        action();
    }
    catch (TException)
    {
        return;
    }
    throw new InvalidOperationException($"Expected {typeof(TException).Name}");
}
