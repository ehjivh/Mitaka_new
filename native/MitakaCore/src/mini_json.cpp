/**************************************************************************************************
Mitaka_new — Minimal Self-Contained JSON Parser Implementation (RFC 8259 subset)

Copyright (c) 2007-2016 Tsunehiko Kato and 4D2U Project, National Astronomical Observatory of Japan
Copyright (c) 2026 Mitaka_new contributors

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.
***************************************************************************************************/
#include "mini_json.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <sstream>
#include <utility>

namespace mitaka::core {
namespace {

constexpr int kMaxJsonDepth = 64;

class JsonParser {
public:
    JsonParser(std::string_view src, std::string_view source_name)
        : src_(src), source_name_(source_name)
    {
    }

    bool parse(JsonValue& out_value, std::string& out_error)
    {
        skip_ws();
        if (!parse_value(out_value, 0)) {
            out_error = error_;
            return false;
        }
        skip_ws();
        if (pos_ != src_.size()) {
            fail("Unexpected trailing content after root JSON value");
            out_error = error_;
            return false;
        }
        return true;
    }

private:
    std::string_view src_;
    std::string_view source_name_;
    size_t pos_ = 0;
    size_t line_ = 1;
    size_t col_ = 1;
    std::string error_;

    void fail(const std::string& msg)
    {
        if (error_.empty()) {
            std::ostringstream oss;
            oss << source_name_ << ':' << line_ << ':' << col_ << ": " << msg;
            error_ = oss.str();
        }
    }

    bool at_end() const { return pos_ >= src_.size(); }
    char peek() const { return at_end() ? '\0' : src_[pos_]; }

    char advance()
    {
        char c = src_[pos_++];
        if (c == '\n') {
            ++line_;
            col_ = 1;
        } else {
            ++col_;
        }
        return c;
    }

    void skip_ws()
    {
        while (!at_end()) {
            char c = peek();
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                advance();
            } else {
                break;
            }
        }
    }

    bool consume_literal(std::string_view lit)
    {
        if (pos_ + lit.size() > src_.size()) {
            return false;
        }
        if (src_.substr(pos_, lit.size()) != lit) {
            return false;
        }
        for (size_t i = 0; i < lit.size(); ++i) {
            advance();
        }
        return true;
    }

    static void append_utf8(std::string& out, uint32_t cp)
    {
        if (cp <= 0x7Fu) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FFu) {
            out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else if (cp <= 0xFFFFu) {
            out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else if (cp <= 0x10FFFFu) {
            out.push_back(static_cast<char>(0xF0u | (cp >> 18)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        }
    }

    bool parse_hex4(uint32_t& out_val)
    {
        uint32_t val = 0;
        for (int i = 0; i < 4; ++i) {
            if (at_end()) {
                fail("Incomplete \\uXXXX escape sequence");
                return false;
            }
            char c = advance();
            val <<= 4;
            if (c >= '0' && c <= '9') {
                val |= static_cast<uint32_t>(c - '0');
            } else if (c >= 'a' && c <= 'f') {
                val |= static_cast<uint32_t>(10 + (c - 'a'));
            } else if (c >= 'A' && c <= 'F') {
                val |= static_cast<uint32_t>(10 + (c - 'A'));
            } else {
                fail("Invalid hex digit in \\uXXXX escape sequence");
                return false;
            }
        }
        out_val = val;
        return true;
    }

    bool parse_string(std::string& out_str)
    {
        if (peek() != '"') {
            fail("Expected '\"' to start JSON string");
            return false;
        }
        advance();
        out_str.clear();
        while (!at_end()) {
            char c = advance();
            if (c == '"') {
                return true;
            }
            if (static_cast<unsigned char>(c) < 0x20u) {
                fail("Unescaped control character in JSON string");
                return false;
            }
            if (c == '\\') {
                if (at_end()) {
                    fail("Unterminated escape sequence in JSON string");
                    return false;
                }
                char esc = advance();
                switch (esc) {
                    case '"':  out_str.push_back('"'); break;
                    case '\\': out_str.push_back('\\'); break;
                    case '/':  out_str.push_back('/'); break;
                    case 'b':  out_str.push_back('\b'); break;
                    case 'f':  out_str.push_back('\f'); break;
                    case 'n':  out_str.push_back('\n'); break;
                    case 'r':  out_str.push_back('\r'); break;
                    case 't':  out_str.push_back('\t'); break;
                    case 'u': {
                        uint32_t cp = 0;
                        if (!parse_hex4(cp)) {
                            return false;
                        }
                        if (cp >= 0xD800u && cp <= 0xDBFFu) {
                            if (pos_ + 2 > src_.size() || src_[pos_] != '\\' || src_[pos_ + 1] != 'u') {
                                fail("Missing low surrogate after high surrogate in JSON string");
                                return false;
                            }
                            advance();
                            advance();
                            uint32_t low = 0;
                            if (!parse_hex4(low) || low < 0xDC00u || low > 0xDFFFu) {
                                fail("Invalid low surrogate in JSON string");
                                return false;
                            }
                            cp = 0x10000u + (((cp - 0xD800u) << 10) | (low - 0xDC00u));
                        } else if (cp >= 0xDC00u && cp <= 0xDFFFu) {
                            fail("Unexpected unpaired low surrogate in JSON string");
                            return false;
                        }
                        append_utf8(out_str, cp);
                        break;
                    }
                    default:
                        fail("Invalid escape sequence in JSON string");
                        return false;
                }
            } else {
                out_str.push_back(c);
            }
        }
        fail("Unterminated JSON string");
        return false;
    }

    bool parse_number(double& out_num)
    {
        const size_t start = pos_;
        if (peek() == '-') {
            advance();
        }
        if (at_end()) {
            fail("Invalid JSON number");
            return false;
        }
        if (peek() == '0') {
            advance();
        } else if (peek() >= '1' && peek() <= '9') {
            while (!at_end() && peek() >= '0' && peek() <= '9') {
                advance();
            }
        } else {
            fail("Invalid JSON number");
            return false;
        }

        if (!at_end() && peek() == '.') {
            advance();
            if (at_end() || peek() < '0' || peek() > '9') {
                fail("Invalid fractional part in JSON number");
                return false;
            }
            while (!at_end() && peek() >= '0' && peek() <= '9') {
                advance();
            }
        }

        if (!at_end() && (peek() == 'e' || peek() == 'E')) {
            advance();
            if (!at_end() && (peek() == '+' || peek() == '-')) {
                advance();
            }
            if (at_end() || peek() < '0' || peek() > '9') {
                fail("Invalid exponent in JSON number");
                return false;
            }
            while (!at_end() && peek() >= '0' && peek() <= '9') {
                advance();
            }
        }

        std::string num_str(src_.substr(start, pos_ - start));
        char* end_ptr = nullptr;
        const double val = std::strtod(num_str.c_str(), &end_ptr);
        if (end_ptr != num_str.c_str() + num_str.size() || !std::isfinite(val)) {
            fail("Non-finite or unparseable JSON number");
            return false;
        }
        out_num = val;
        return true;
    }

    bool parse_array(JsonArray& out_arr, int depth)
    {
        advance(); /* '[' */
        skip_ws();
        if (!at_end() && peek() == ']') {
            advance();
            return true;
        }
        while (true) {
            JsonValue elem;
            if (!parse_value(elem, depth + 1)) {
                return false;
            }
            out_arr.push_back(std::move(elem));
            skip_ws();
            if (at_end()) {
                fail("Unterminated JSON array");
                return false;
            }
            if (peek() == ']') {
                advance();
                return true;
            }
            if (peek() != ',') {
                fail("Expected ',' or ']' in JSON array");
                return false;
            }
            advance();
            skip_ws();
        }
    }

    bool parse_object(JsonObject& out_obj, int depth)
    {
        advance(); /* '{' */
        skip_ws();
        if (!at_end() && peek() == '}') {
            advance();
            return true;
        }
        while (true) {
            skip_ws();
            std::string key;
            if (!parse_string(key)) {
                return false;
            }
            skip_ws();
            if (at_end() || peek() != ':') {
                fail("Expected ':' after JSON object key");
                return false;
            }
            advance();
            skip_ws();
            JsonValue val;
            if (!parse_value(val, depth + 1)) {
                return false;
            }
            out_obj.insert_or_assign(std::move(key), std::move(val));
            skip_ws();
            if (at_end()) {
                fail("Unterminated JSON object");
                return false;
            }
            if (peek() == '}') {
                advance();
                return true;
            }
            if (peek() != ',') {
                fail("Expected ',' or '}' in JSON object");
                return false;
            }
            advance();
            skip_ws();
        }
    }

    bool parse_value(JsonValue& out_val, int depth)
    {
        if (depth > kMaxJsonDepth) {
            fail("JSON nesting depth exceeded maximum limit");
            return false;
        }
        skip_ws();
        if (at_end()) {
            fail("Unexpected end of JSON input");
            return false;
        }
        char c = peek();
        if (c == '{') {
            JsonObject obj;
            if (!parse_object(obj, depth)) {
                return false;
            }
            out_val.data = std::move(obj);
            return true;
        }
        if (c == '[') {
            JsonArray arr;
            if (!parse_array(arr, depth)) {
                return false;
            }
            out_val.data = std::move(arr);
            return true;
        }
        if (c == '"') {
            std::string s;
            if (!parse_string(s)) {
                return false;
            }
            out_val.data = std::move(s);
            return true;
        }
        if (c == 't') {
            if (!consume_literal("true")) {
                fail("Invalid JSON token (expected 'true')");
                return false;
            }
            out_val.data = true;
            return true;
        }
        if (c == 'f') {
            if (!consume_literal("false")) {
                fail("Invalid JSON token (expected 'false')");
                return false;
            }
            out_val.data = false;
            return true;
        }
        if (c == 'n') {
            if (!consume_literal("null")) {
                fail("Invalid JSON token (expected 'null')");
                return false;
            }
            out_val.data = nullptr;
            return true;
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            double num = 0.0;
            if (!parse_number(num)) {
                return false;
            }
            out_val.data = num;
            return true;
        }
        fail("Unexpected character in JSON input");
        return false;
    }
};

} // namespace

bool parse_json(
    std::string_view src,
    std::string_view source_name,
    JsonValue& out_value,
    std::string& out_error)
{
    out_value = JsonValue{};
    out_error.clear();
    JsonParser parser(src, source_name);
    return parser.parse(out_value, out_error);
}

} // namespace mitaka::core
