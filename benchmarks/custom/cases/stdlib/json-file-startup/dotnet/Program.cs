using System;
using System.IO;
using System.Text.Encodings.Web;
using System.Text.Json;

string text = File.ReadAllText("sample.json");
using JsonDocument document = JsonDocument.Parse(text);
var options = new JsonSerializerOptions { Encoder = JavaScriptEncoder.UnsafeRelaxedJsonEscaping };
Console.WriteLine(JsonSerializer.Serialize(document.RootElement, options));
