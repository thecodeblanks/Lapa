using System.Globalization;
using System.Text.Json;
using Lapa;

CultureInfo.CurrentUICulture = CultureInfo.GetCultureInfo(args[0]);
int checks = 0;
void Require(bool condition, string label)
{
    if (!condition) throw new InvalidOperationException(label);
    checks++;
    Console.WriteLine($"PASS: {label}");
}

Require(new AppSettings().SnowballsBurstOnCursor, "new settings enable cursor bursting");
var legacy = JsonSerializer.Deserialize<AppSettings>("{\"Mode\":2,\"Sound\":true}")!;
Require(legacy.SnowballsBurstOnCursor && legacy.Sound && legacy.Mode == Native.Mode.Blizzard,
    "old settings without the new key keep the enabled default and existing preferences");
foreach (bool enabled in new[] { false, true })
{
    var settings = new AppSettings { SnowballsBurstOnCursor = enabled };
    var restored = JsonSerializer.Deserialize<AppSettings>(JsonSerializer.Serialize(settings))!;
    Require(restored.SnowballsBurstOnCursor == enabled, $"JSON preserves cursor bursting = {enabled}");
}
Require(Strings.SnowballsBurstOnCursor == (args[0] == "tr-TR"
    ? "Kartopları imlece değince patlasın" : "Snowballs burst on the cursor"),
    $"tray text matches the requested {args[0]} wording");
Console.WriteLine($"{checks} settings checks passed ({args[0]})");
