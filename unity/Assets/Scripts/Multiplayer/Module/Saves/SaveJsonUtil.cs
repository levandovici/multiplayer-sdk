using System;

namespace Michitai.Multiplayer.Module.Saves
{
    /// <summary>
    /// Small validating JSON parser for save documents. It validates syntax without
    /// converting numbers, so exact integer representations remain untouched.
    /// </summary>
    internal static class SaveJsonUtil
    {
        private const int MaxValidationDepth = 128;

        public static bool IsValidObjectDocument(string json)
        {
            if (string.IsNullOrEmpty(json)) return false;
            var pos = 0;
            SkipWhitespace(json, ref pos);
            if (!TryParseObject(json, ref pos, 0)) return false;
            SkipWhitespace(json, ref pos);
            return pos == json.Length;
        }

        private static void SkipWhitespace(string json, ref int pos)
        {
            while (pos < json.Length && (json[pos] == ' ' || json[pos] == '\t' || json[pos] == '\r' || json[pos] == '\n')) pos++;
        }

        private static bool TryParseValue(string json, ref int pos, int depth)
        {
            if (depth > MaxValidationDepth) return false;
            SkipWhitespace(json, ref pos);
            if (pos >= json.Length) return false;
            switch (json[pos])
            {
                case '{': return TryParseObject(json, ref pos, depth + 1);
                case '[': return TryParseArray(json, ref pos, depth + 1);
                case '"': return TryParseString(json, ref pos);
                case 't': return TryParseLiteral(json, ref pos, "true");
                case 'f': return TryParseLiteral(json, ref pos, "false");
                case 'n': return TryParseLiteral(json, ref pos, "null");
                default: return TryParseNumber(json, ref pos);
            }
        }

        private static bool TryParseObject(string json, ref int pos, int depth)
        {
            if (pos >= json.Length || json[pos] != '{') return false;
            pos++;
            SkipWhitespace(json, ref pos);
            if (pos < json.Length && json[pos] == '}')
            {
                pos++;
                return true;
            }
            while (true)
            {
                SkipWhitespace(json, ref pos);
                if (!TryParseString(json, ref pos)) return false;
                SkipWhitespace(json, ref pos);
                if (pos >= json.Length || json[pos] != ':') return false;
                pos++;
                if (!TryParseValue(json, ref pos, depth)) return false;
                SkipWhitespace(json, ref pos);
                if (pos >= json.Length) return false;
                if (json[pos] == '}')
                {
                    pos++;
                    return true;
                }
                if (json[pos] != ',') return false;
                pos++;
            }
        }

        private static bool TryParseArray(string json, ref int pos, int depth)
        {
            if (pos >= json.Length || json[pos] != '[') return false;
            pos++;
            SkipWhitespace(json, ref pos);
            if (pos < json.Length && json[pos] == ']')
            {
                pos++;
                return true;
            }
            while (true)
            {
                if (!TryParseValue(json, ref pos, depth)) return false;
                SkipWhitespace(json, ref pos);
                if (pos >= json.Length) return false;
                if (json[pos] == ']')
                {
                    pos++;
                    return true;
                }
                if (json[pos] != ',') return false;
                pos++;
            }
        }

        private static bool TryParseString(string json, ref int pos)
        {
            if (pos >= json.Length || json[pos] != '"') return false;
            pos++;
            while (pos < json.Length)
            {
                var c = json[pos++];
                if (c == '"') return true;
                if (c < ' ') return false;
                if (c != '\\') continue;
                if (pos >= json.Length) return false;
                var escape = json[pos++];
                if (escape == '"' || escape == '\\' || escape == '/' || escape == 'b' || escape == 'f' || escape == 'n' || escape == 'r' || escape == 't') continue;
                if (escape != 'u' || pos + 4 > json.Length) return false;
                for (var i = 0; i < 4; i++)
                {
                    var hex = json[pos++];
                    if (!Uri.IsHexDigit(hex)) return false;
                }
            }
            return false;
        }

        private static bool TryParseLiteral(string json, ref int pos, string literal)
        {
            if (pos + literal.Length > json.Length) return false;
            if (string.Compare(json, pos, literal, 0, literal.Length, StringComparison.Ordinal) != 0) return false;
            pos += literal.Length;
            return true;
        }

        private static bool TryParseNumber(string json, ref int pos)
        {
            var start = pos;
            if (pos < json.Length && json[pos] == '-') pos++;
            if (pos >= json.Length) return false;
            if (json[pos] == '0')
            {
                pos++;
            }
            else if (json[pos] >= '1' && json[pos] <= '9')
            {
                while (pos < json.Length && json[pos] >= '0' && json[pos] <= '9') pos++;
            }
            else
            {
                return false;
            }
            if (pos < json.Length && json[pos] == '.')
            {
                pos++;
                var digits = pos;
                while (pos < json.Length && json[pos] >= '0' && json[pos] <= '9') pos++;
                if (pos == digits) return false;
            }
            if (pos < json.Length && (json[pos] == 'e' || json[pos] == 'E'))
            {
                pos++;
                if (pos < json.Length && (json[pos] == '+' || json[pos] == '-')) pos++;
                var digits = pos;
                while (pos < json.Length && json[pos] >= '0' && json[pos] <= '9') pos++;
                if (pos == digits) return false;
            }
            return pos > start;
        }
    }
}
