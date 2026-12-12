#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace ww {
struct JsonValue;
using JsonArray = std::vector<JsonValue>;
using JsonObject = std::vector<std::pair<std::string, JsonValue>>;

struct JsonValue {
    std::variant<std::nullptr_t, bool, double, std::string, JsonArray, JsonObject> data{nullptr};

    [[nodiscard]] bool IsNull() const { return std::holds_alternative<std::nullptr_t>(data); }
    [[nodiscard]] bool IsBool() const { return std::holds_alternative<bool>(data); }
    [[nodiscard]] bool IsNumber() const { return std::holds_alternative<double>(data); }
    [[nodiscard]] bool IsString() const { return std::holds_alternative<std::string>(data); }
    [[nodiscard]] bool IsArray() const { return std::holds_alternative<JsonArray>(data); }
    [[nodiscard]] bool IsObject() const { return std::holds_alternative<JsonObject>(data); }

    [[nodiscard]] bool AsBool(bool fallback = false) const {
        return IsBool() ? std::get<bool>(data) : fallback;
    }
    [[nodiscard]] double AsDouble(double fallback = 0.0) const {
        return IsNumber() ? std::get<double>(data) : fallback;
    }
    [[nodiscard]] float AsFloat(float fallback = 0.0f) const {
        return IsNumber() ? static_cast<float>(std::get<double>(data)) : fallback;
    }
    [[nodiscard]] int AsInt(int fallback = 0) const {
        return IsNumber() ? static_cast<int>(std::get<double>(data)) : fallback;
    }
    [[nodiscard]] uint32_t AsUInt(uint32_t fallback = 0) const {
        return IsNumber() ? static_cast<uint32_t>(std::get<double>(data)) : fallback;
    }
    [[nodiscard]] const std::string& AsString() const {
        static const std::string empty;
        return IsString() ? std::get<std::string>(data) : empty;
    }
    [[nodiscard]] const JsonArray& AsArray() const {
        static const JsonArray empty;
        return IsArray() ? std::get<JsonArray>(data) : empty;
    }
    [[nodiscard]] const JsonObject& AsObject() const {
        static const JsonObject empty;
        return IsObject() ? std::get<JsonObject>(data) : empty;
    }
    [[nodiscard]] const JsonValue* Find(std::string_view key) const {
        if (!IsObject()) return nullptr;
        for (const auto& [k, v] : std::get<JsonObject>(data)) {
            if (k == key) return &v;
        }
        return nullptr;
    }
};

class JsonParser {
public:
    explicit JsonParser(std::string_view src) : src_(src) {}

    JsonValue Parse() {
        SkipWs();
        JsonValue root = ParseValue();
        SkipWs();
        return root;
    }

private:
    void SkipWs() {
        while (pos_ < src_.size()) {
            const char c = src_[pos_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') ++pos_;
            else break;
        }
    }

    char Peek() const { return pos_ < src_.size() ? src_[pos_] : '\0'; }
    char Take() { return pos_ < src_.size() ? src_[pos_++] : '\0'; }

    void Expect(char expected) {
        if (Take() != expected) {
            throw std::runtime_error(std::string("JSON parse error: expected '") + expected + "'");
        }
    }

    static void AppendUtf8(std::string& out, uint32_t cp) {
        if (cp <= 0x7Fu) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FFu) {
            out.push_back(static_cast<char>(0xC0u | ((cp >> 6) & 0x1Fu)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else if (cp <= 0xFFFFu) {
            out.push_back(static_cast<char>(0xE0u | ((cp >> 12) & 0x0Fu)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else {
            out.push_back(static_cast<char>(0xF0u | ((cp >> 18) & 0x07u)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        }
    }

    uint32_t ParseHex4() {
        uint32_t v = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = Take();
            v <<= 4;
            if (c >= '0' && c <= '9') v |= static_cast<uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') v |= static_cast<uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= static_cast<uint32_t>(c - 'A' + 10);
            else throw std::runtime_error("JSON parse error: invalid \\u escape");
        }
        return v;
    }

    std::string ParseString() {
        Expect('"');
        std::string out;
        while (pos_ < src_.size()) {
            const char c = Take();
            if (c == '"') return out;
            if (c == '\\') {
                const char e = Take();
                switch (e) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u': {
                        uint32_t cp = ParseHex4();
                        if (cp >= 0xD800u && cp <= 0xDBFFu && pos_ + 1 < src_.size() &&
                            src_[pos_] == '\\' && src_[pos_ + 1] == 'u') {
                            pos_ += 2;
                            const uint32_t low = ParseHex4();
                            if (low >= 0xDC00u && low <= 0xDFFFu) {
                                cp = 0x10000u + (((cp - 0xD800u) << 10) | (low - 0xDC00u));
                            }
                        }
                        AppendUtf8(out, cp);
                        break;
                    }
                    default: out.push_back(e); break;
                }
            } else {
                out.push_back(c);
            }
        }
        throw std::runtime_error("JSON parse error: unterminated string");
    }

    double ParseNumber() {
        const size_t start = pos_;
        if (Peek() == '-') ++pos_;
        while (pos_ < src_.size() && src_[pos_] >= '0' && src_[pos_] <= '9') ++pos_;
        if (Peek() == '.') {
            ++pos_;
            while (pos_ < src_.size() && src_[pos_] >= '0' && src_[pos_] <= '9') ++pos_;
        }
        if (Peek() == 'e' || Peek() == 'E') {
            ++pos_;
            if (Peek() == '+' || Peek() == '-') ++pos_;
            while (pos_ < src_.size() && src_[pos_] >= '0' && src_[pos_] <= '9') ++pos_;
        }
        const std::string token(src_.substr(start, pos_ - start));
        char* end = nullptr;
        const double value = std::strtod(token.c_str(), &end);
        if (end == token.c_str()) throw std::runtime_error("JSON parse error: invalid number");
        return value;
    }

    JsonValue ParseValue() {
        SkipWs();
        const char c = Peek();
        if (c == '{') {
            ++pos_;
            JsonObject obj;
            SkipWs();
            if (Peek() == '}') {
                ++pos_;
                return {std::move(obj)};
            }
            for (;;) {
                SkipWs();
                std::string key = ParseString();
                SkipWs();
                Expect(':');
                JsonValue val = ParseValue();
                obj.emplace_back(std::move(key), std::move(val));
                SkipWs();
                const char next = Take();
                if (next == '}') break;
                if (next != ',') throw std::runtime_error("JSON parse error: expected ',' or '}'");
            }
            return {std::move(obj)};
        }
        if (c == '[') {
            ++pos_;
            JsonArray arr;
            SkipWs();
            if (Peek() == ']') {
                ++pos_;
                return {std::move(arr)};
            }
            for (;;) {
                arr.push_back(ParseValue());
                SkipWs();
                const char next = Take();
                if (next == ']') break;
                if (next != ',') throw std::runtime_error("JSON parse error: expected ',' or ']'");
            }
            return {std::move(arr)};
        }
        if (c == '"') return {ParseString()};
        if (c == 't' && src_.substr(pos_, 4) == "true") { pos_ += 4; return {true}; }
        if (c == 'f' && src_.substr(pos_, 5) == "false") { pos_ += 5; return {false}; }
        if (c == 'n' && src_.substr(pos_, 4) == "null") { pos_ += 4; return {nullptr}; }
        if (c == '-' || (c >= '0' && c <= '9')) return {ParseNumber()};
        throw std::runtime_error("JSON parse error: unexpected token near pos " +
                                 std::to_string(pos_) + " ('" +
                                 std::string(src_.substr(pos_ > 16 ? pos_ - 16 : 0, 48)) + "')");
    }

    std::string_view src_;
    size_t pos_ = 0;
};

[[nodiscard]] inline JsonValue ParseJson(std::string_view src) {
    return JsonParser(src).Parse();
}
} // namespace ww
