using System.Text;

namespace Michitai.Multiplayer.Module.LiveOps
{
    /// <summary>
    /// Minimal JSON value slicer used for arbitrary LiveOps payloads. It never
    /// mutates or reserializes the document; the returned substring is exact JSON.
    /// </summary>
    internal static class LiveOpsJsonUtil
    {
        public static string ExtractValue(string json, string key)
        {
            if (string.IsNullOrEmpty(json) || string.IsNullOrEmpty(key)) return null;
            var depth = 0;
            var inString = false;
            var escaped = false;
            for (var i = 0; i < json.Length; i++)
            {
                var c = json[i];
                if (inString)
                {
                    if (escaped) escaped = false;
                    else if (c == '\\') escaped = true;
                    else if (c == '"') inString = false;
                    continue;
                }
                if (c == '"')
                {
                    if (depth == 1)
                    {
                        var end = ScanStringEnd(json, i);
                        if (end < 0) return null;
                        var name = UnescapeSimple(json.Substring(i + 1, end - i - 1));
                        var colon = SkipWhitespace(json, end + 1);
                        if (name == key && colon < json.Length && json[colon] == ':')
                        {
                            return SliceValue(json, SkipWhitespace(json, colon + 1));
                        }
                        i = end;
                    }
                    else
                    {
                        inString = true;
                    }
                    continue;
                }
                if (c == '{' || c == '[') depth++;
                else if (c == '}' || c == ']') depth--;
            }
            return null;
        }

        public static string ExtractArrayElement(string arrayJson, int wantedIndex)
        {
            if (string.IsNullOrEmpty(arrayJson) || wantedIndex < 0) return null;
            var pos = SkipWhitespace(arrayJson, 0);
            if (pos >= arrayJson.Length || arrayJson[pos] != '[') return null;
            pos++;
            var index = 0;
            while (pos < arrayJson.Length)
            {
                pos = SkipWhitespace(arrayJson, pos);
                if (pos >= arrayJson.Length || arrayJson[pos] == ']') return null;
                var value = SliceValue(arrayJson, pos);
                if (value == null) return null;
                if (index == wantedIndex) return value;
                index++;
                pos += value.Length;
                pos = SkipWhitespace(arrayJson, pos);
                if (pos < arrayJson.Length && arrayJson[pos] == ',') pos++;
                else return null;
            }
            return null;
        }

        private static int SkipWhitespace(string json, int pos)
        {
            while (pos < json.Length && char.IsWhiteSpace(json[pos])) pos++;
            return pos;
        }

        private static int ScanStringEnd(string json, int start)
        {
            var escaped = false;
            for (var i = start + 1; i < json.Length; i++)
            {
                if (escaped) escaped = false;
                else if (json[i] == '\\') escaped = true;
                else if (json[i] == '"') return i;
            }
            return -1;
        }

        private static string SliceValue(string json, int start)
        {
            if (start >= json.Length) return null;
            var first = json[start];
            if (first == '"')
            {
                var end = ScanStringEnd(json, start);
                return end < 0 ? null : json.Substring(start, end - start + 1);
            }
            if (first != '{' && first != '[')
            {
                var end = start;
                while (end < json.Length && json[end] != ',' && json[end] != '}' && json[end] != ']' && !char.IsWhiteSpace(json[end])) end++;
                return end == start ? null : json.Substring(start, end - start);
            }

            var open = first;
            var close = open == '{' ? '}' : ']';
            var depth = 0;
            var inString = false;
            var escaped = false;
            for (var i = start; i < json.Length; i++)
            {
                var c = json[i];
                if (inString)
                {
                    if (escaped) escaped = false;
                    else if (c == '\\') escaped = true;
                    else if (c == '"') inString = false;
                    continue;
                }
                if (c == '"') { inString = true; continue; }
                if (c == open) depth++;
                else if (c == close)
                {
                    depth--;
                    if (depth == 0) return json.Substring(start, i - start + 1);
                }
            }
            return null;
        }

        private static string UnescapeSimple(string value)
        {
            // Keys used by this SDK are ASCII. Preserve any escaped character as-is
            // except the two simple quote/backslash escapes needed for comparison.
            return value.Replace("\\\"", "\"").Replace("\\\\", "\\");
        }
    }
}
