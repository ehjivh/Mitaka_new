/**************************************************************************************************
Mitaka_new — Astro_Commons Normalized Loader Implementation (SPEC_v2 Section 2)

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
#include "astro_commons_loader.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <sstream>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <variant>

namespace mitaka::core {
namespace {

constexpr double kPi = 3.141592653589793238462643383279502884;
constexpr double kDegToRad = kPi / 180.0;
/* Matches common/astro/astrometry.cpp: incE = 23.43870583, thE = -incE * pi / 180 */
constexpr double kObliquityDeg = 23.43870583;
constexpr int kMaxJsonDepth = 64;

std::string trim_ascii(std::string_view sv)
{
    size_t start = 0;
    while (start < sv.size() && std::isspace(static_cast<unsigned char>(sv[start]))) {
        ++start;
    }
    size_t end = sv.size();
    while (end > start && std::isspace(static_cast<unsigned char>(sv[end - 1]))) {
        --end;
    }
    return std::string(sv.substr(start, end - start));
}

bool read_file_to_string(const std::filesystem::path& path, std::string& out_content, std::string& out_error)
{
    std::error_code ec;
    if (!std::filesystem::exists(path, ec) || ec) {
        out_error = "File not found: " + path.string();
        return false;
    }
    if (!std::filesystem::is_regular_file(path, ec) || ec) {
        out_error = "Path is not a regular file: " + path.string();
        return false;
    }

    std::ifstream ifs(path, std::ios::binary);
    if (!ifs.is_open()) {
        out_error = "Failed to open file: " + path.string();
        return false;
    }

    std::ostringstream oss;
    oss << ifs.rdbuf();
    if (ifs.bad()) {
        out_error = "Failed to read file: " + path.string();
        return false;
    }
    out_content = oss.str();
    return true;
}

double wrap_deg_360(double deg)
{
    double wrapped = std::fmod(deg, 360.0);
    if (wrapped < 0.0) {
        wrapped += 360.0;
    }
    if (wrapped >= 360.0) {
        wrapped = 0.0;
    }
    return wrapped;
}

bool parse_strict_double(std::string_view text, double& out_val)
{
    std::string trimmed = trim_ascii(text);
    if (trimmed.empty()) {
        return false;
    }
    char* end_ptr = nullptr;
    const double val = std::strtod(trimmed.c_str(), &end_ptr);
    if (end_ptr != trimmed.c_str() + trimmed.size()) {
        return false;
    }
    if (!std::isfinite(val)) {
        return false;
    }
    out_val = val;
    return true;
}

bool parse_strict_int32(std::string_view text, int32_t& out_val)
{
    std::string trimmed = trim_ascii(text);
    if (trimmed.empty()) {
        return false;
    }
    int32_t val = 0;
    const char* begin = trimmed.data();
    const char* end = begin + trimmed.size();
    auto res = std::from_chars(begin, end, val);
    if (res.ec != std::errc{} || res.ptr != end) {
        return false;
    }
    out_val = val;
    return true;
}

std::string derive_abbr_from_key(const std::string& key)
{
    constexpr std::string_view kPrefix = "CNST_";
    if (key.size() > kPrefix.size() && key.compare(0, kPrefix.size(), kPrefix) == 0) {
        return key.substr(kPrefix.size());
    }
    return key;
}

std::vector<std::string> split_csv_line(const std::string& line)
{
    std::vector<std::string> fields;
    std::string current;
    bool in_quotes = false;

    for (size_t i = 0; i < line.size(); ++i) {
        char c = line[i];
        if (in_quotes) {
            if (c == '"') {
                if (i + 1 < line.size() && line[i + 1] == '"') {
                    current.push_back('"');
                    ++i;
                } else {
                    in_quotes = false;
                }
            } else {
                current.push_back(c);
            }
        } else {
            if (c == '"') {
                in_quotes = true;
            } else if (c == ',') {
                fields.push_back(std::move(current));
                current.clear();
            } else {
                current.push_back(c);
            }
        }
    }
    fields.push_back(std::move(current));
    return fields;
}

/* ----------------------------------------------------------------------------------------------
 * Self-contained recursive-descent JSON parser (RFC 8259 subset, C++20 stdlib only)
 * ---------------------------------------------------------------------------------------------- */
struct JsonValue;
using JsonArray = std::vector<JsonValue>;
using JsonObject = std::unordered_map<std::string, JsonValue>;

struct JsonValue {
    std::variant<std::nullptr_t, bool, double, std::string, JsonArray, JsonObject> data{nullptr};

    bool is_object() const { return std::holds_alternative<JsonObject>(data); }
    bool is_array() const { return std::holds_alternative<JsonArray>(data); }
    bool is_string() const { return std::holds_alternative<std::string>(data); }
    bool is_number() const { return std::holds_alternative<double>(data); }

    const JsonObject& as_object() const { return std::get<JsonObject>(data); }
    const JsonArray& as_array() const { return std::get<JsonArray>(data); }
    const std::string& as_string() const { return std::get<std::string>(data); }
    double as_number() const { return std::get<double>(data); }

    const JsonValue* find(const std::string& key) const
    {
        if (!is_object()) {
            return nullptr;
        }
        const auto& obj = as_object();
        auto it = obj.find(key);
        return (it != obj.end()) ? &it->second : nullptr;
    }
};

class JsonParser {
public:
    JsonParser(std::string_view src, std::string source_name)
        : src_(src), source_name_(std::move(source_name))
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
    std::string source_name_;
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

/* Parse "HIP_<positive_integer>" */
bool parse_hip_token(std::string_view token, int32_t& out_hip)
{
    std::string trimmed = trim_ascii(token);
    if (trimmed.size() <= 4 || trimmed.compare(0, 4, "HIP_") != 0) {
        return false;
    }
    int32_t hip = 0;
    if (!parse_strict_int32(std::string_view(trimmed).substr(4), hip) || hip <= 0) {
        return false;
    }
    out_hip = hip;
    return true;
}

/* Parse "EQU(ra_deg, dec_deg)" */
bool parse_equ_token(std::string_view token, double& out_ra_deg, double& out_dec_deg)
{
    std::string trimmed = trim_ascii(token);
    if (trimmed.size() < 8 || trimmed.compare(0, 4, "EQU(") != 0 || trimmed.back() != ')') {
        return false;
    }
    std::string_view inner(trimmed.data() + 4, trimmed.size() - 5);
    const size_t comma = inner.find(',');
    if (comma == std::string_view::npos || inner.find(',', comma + 1) != std::string_view::npos) {
        return false;
    }
    double ra = 0.0;
    double dec = 0.0;
    if (!parse_strict_double(inner.substr(0, comma), ra) ||
        !parse_strict_double(inner.substr(comma + 1), dec)) {
        return false;
    }
    if (ra < 0.0 || ra >= 360.0 || dec < -90.0 || dec > 90.0) {
        return false;
    }
    out_ra_deg = ra;
    out_dec_deg = dec;
    return true;
}

ConstellationVertex make_vertex(int32_t hip_id, double ra_deg, double dec_deg)
{
    ConstellationVertex v{};
    v.hip_id = hip_id;
    v.ra_deg = ra_deg;
    v.dec_deg = dec_deg;
    v.eq_xyz = ra_dec_to_eq_unit(ra_deg, dec_deg);
    v.ecl_xyz = eq_to_ecl_unit(v.eq_xyz);
    return v;
}

uint64_t make_hip_edge_key(int32_t a, int32_t b)
{
    const uint32_t lo = static_cast<uint32_t>((std::min)(a, b));
    const uint32_t hi = static_cast<uint32_t>((std::max)(a, b));
    return (static_cast<uint64_t>(lo) << 32) | static_cast<uint64_t>(hi);
}

struct EquPointKey {
    int64_t ra_udeg = 0;
    int64_t dec_udeg = 0;

    bool operator==(const EquPointKey& other) const
    {
        return ra_udeg == other.ra_udeg && dec_udeg == other.dec_udeg;
    }

    bool operator<(const EquPointKey& other) const
    {
        if (ra_udeg != other.ra_udeg) {
            return ra_udeg < other.ra_udeg;
        }
        return dec_udeg < other.dec_udeg;
    }
};

struct EquEdgeKey {
    EquPointKey a;
    EquPointKey b;

    bool operator==(const EquEdgeKey& other) const
    {
        return a == other.a && b == other.b;
    }
};

struct EquEdgeKeyHash {
    size_t operator()(const EquEdgeKey& k) const
    {
        size_t h = 0;
        auto combine = [&h](int64_t v) {
            size_t hv = std::hash<int64_t>{}(v);
            h ^= hv + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
        };
        combine(k.a.ra_udeg);
        combine(k.a.dec_udeg);
        combine(k.b.ra_udeg);
        combine(k.b.dec_udeg);
        return h;
    }
};

EquPointKey quantize_equ(double ra_deg, double dec_deg)
{
    return EquPointKey{
        static_cast<int64_t>(std::llround(ra_deg * 1e6)),
        static_cast<int64_t>(std::llround(dec_deg * 1e6))
    };
}

void parse_optional_label(const JsonObject& obj, ConstellationGroup& group)
{
    if (auto it = obj.find("LabelKey"); it != obj.end() && it->second.is_string()) {
        group.label_key = it->second.as_string();
    } else {
        group.label_key = group.key;
    }

    if (auto it = obj.find("LabelPos"); it != obj.end() && it->second.is_array()) {
        const auto& pos = it->second.as_array();
        if (pos.size() >= 2 && pos[0].is_number() && pos[1].is_number()) {
            group.label_ra_deg = pos[0].as_number();
            group.label_dec_deg = pos[1].as_number();
        }
    }
}

std::filesystem::path find_first_existing(std::initializer_list<std::filesystem::path> candidates)
{
    std::error_code ec;
    for (const auto& candidate : candidates) {
        if (!candidate.empty() && std::filesystem::is_regular_file(candidate, ec) && !ec) {
            return candidate;
        }
        ec.clear();
    }
    return {};
}

} // namespace

Vec3d ra_dec_to_eq_unit(double ra_deg, double dec_deg)
{
    const double ra_rad = ra_deg * kDegToRad;
    const double dec_rad = dec_deg * kDegToRad;
    const double cos_d = std::cos(dec_rad);
    return Vec3d{
        cos_d * std::cos(ra_rad),
        cos_d * std::sin(ra_rad),
        std::sin(dec_rad)
    };
}

Vec3d eq_to_ecl_unit(const Vec3d& eq)
{
    static const double thE = -kObliquityDeg * kDegToRad;
    static const double csE = std::cos(thE);
    static const double snE = std::sin(thE);
    return Vec3d{
        eq.x,
        csE * eq.y - snE * eq.z,
        snE * eq.y + csE * eq.z
    };
}

bool load_hip_star_csv(
    const std::filesystem::path& csv_path,
    HipStarCatalog& out_catalog,
    std::string& out_error)
{
    out_catalog.clear();
    out_error.clear();

    std::string content;
    if (!read_file_to_string(csv_path, content, out_error)) {
        return false;
    }

    std::istringstream iss(content);
    std::string line;
    size_t line_no = 0;

    while (std::getline(iss, line)) {
        ++line_no;
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (trim_ascii(line).empty()) {
            continue;
        }

        const auto cols = split_csv_line(line);
        if (cols.size() < 7) {
            out_error = csv_path.string() + ":" + std::to_string(line_no) +
                        ": Expected at least 7 columns in HIP star CSV";
            out_catalog.clear();
            return false;
        }

        int32_t hip_id = 0;
        double ra_h = 0.0;
        double ra_m = 0.0;
        double ra_s = 0.0;
        double dec_d = 0.0;
        double dec_m = 0.0;
        double dec_s = 0.0;

        if (!parse_strict_int32(cols[0], hip_id) || hip_id <= 0 ||
            !parse_strict_double(cols[1], ra_h) ||
            !parse_strict_double(cols[2], ra_m) ||
            !parse_strict_double(cols[3], ra_s) ||
            !parse_strict_double(cols[4], dec_d) ||
            !parse_strict_double(cols[5], dec_m) ||
            !parse_strict_double(cols[6], dec_s)) {
            out_error = csv_path.string() + ":" + std::to_string(line_no) +
                        ": Invalid numeric value in HIP star CSV";
            out_catalog.clear();
            return false;
        }

        const double ra_deg = wrap_deg_360((ra_h + ra_m / 60.0 + ra_s / 3600.0) * 15.0);
        const std::string dec_d_trimmed = trim_ascii(cols[4]);
        const double dec_sign = (!dec_d_trimmed.empty() && dec_d_trimmed.front() == '-') ? -1.0 : 1.0;
        const double dec_deg = dec_sign * (std::fabs(dec_d) + dec_m / 60.0 + dec_s / 3600.0);

        if (dec_deg < -90.0 || dec_deg > 90.0) {
            out_error = csv_path.string() + ":" + std::to_string(line_no) +
                        ": Declination out of range [-90, 90] in HIP star CSV";
            out_catalog.clear();
            return false;
        }

        out_catalog.insert_or_assign(hip_id, HipStarCoord{hip_id, ra_deg, dec_deg});
    }

    if (out_catalog.empty()) {
        out_error = csv_path.string() + ": HIP star CSV contains no valid star entries";
        return false;
    }

    return true;
}

bool load_constellation_lines_json(
    const std::filesystem::path& json_path,
    const HipStarCatalog& catalog,
    ConstellationDataset& out_dataset,
    std::string& out_error)
{
    out_dataset = ConstellationDataset{};
    out_error.clear();

    std::string content;
    if (!read_file_to_string(json_path, content, out_error)) {
        return false;
    }

    JsonValue root;
    JsonParser parser(content, json_path.string());
    if (!parser.parse(root, out_error)) {
        return false;
    }

    const JsonValue* list_val = root.find("ConstellationLines");
    if (list_val == nullptr || !list_val->is_array()) {
        out_error = json_path.string() + ": Root object must contain 'ConstellationLines' array";
        return false;
    }

    const auto& records = list_val->as_array();
    out_dataset.groups.reserve(records.size());
    std::unordered_set<int32_t> unresolved_hips;

    for (size_t rec_idx = 0; rec_idx < records.size(); ++rec_idx) {
        if (!records[rec_idx].is_object()) {
            out_error = json_path.string() + ": ConstellationLines[" + std::to_string(rec_idx) +
                        "] must be an object";
            out_dataset = ConstellationDataset{};
            return false;
        }

        const auto& rec = records[rec_idx].as_object();
        auto key_it = rec.find("Key");
        auto lines_it = rec.find("Lines");
        if (key_it == rec.end() || !key_it->second.is_string() ||
            lines_it == rec.end() || !lines_it->second.is_array()) {
            out_error = json_path.string() + ": ConstellationLines[" + std::to_string(rec_idx) +
                        "] missing string 'Key' or array 'Lines'";
            out_dataset = ConstellationDataset{};
            return false;
        }

        ConstellationGroup group{};
        group.key = key_it->second.as_string();
        group.abbr = derive_abbr_from_key(group.key);
        parse_optional_label(rec, group);

        std::unordered_set<uint64_t> seen_edges;
        const auto& polylines = lines_it->second.as_array();

        for (size_t poly_idx = 0; poly_idx < polylines.size(); ++poly_idx) {
            if (!polylines[poly_idx].is_array()) {
                out_error = json_path.string() + ": ConstellationLines[" + std::to_string(rec_idx) +
                            "].Lines[" + std::to_string(poly_idx) + "] must be an array";
                out_dataset = ConstellationDataset{};
                return false;
            }
            const auto& poly = polylines[poly_idx].as_array();
            if (poly.size() < 2) {
                continue;
            }

            for (size_t i = 0; i + 1 < poly.size(); ++i) {
                ++out_dataset.stats.raw_segment_count;

                if (!poly[i].is_string() || !poly[i + 1].is_string()) {
                    ++out_dataset.stats.skipped_invalid_vertices;
                    continue;
                }

                int32_t hip_a = 0;
                int32_t hip_b = 0;
                if (!parse_hip_token(poly[i].as_string(), hip_a) ||
                    !parse_hip_token(poly[i + 1].as_string(), hip_b)) {
                    ++out_dataset.stats.skipped_invalid_vertices;
                    continue;
                }

                /* Self-loop check first */
                if (hip_a == hip_b) {
                    ++out_dataset.stats.skipped_self_loops;
                    continue;
                }

                /* Duplicate undirected edge check second (per constellation) */
                const uint64_t edge_key = make_hip_edge_key(hip_a, hip_b);
                if (!seen_edges.insert(edge_key).second) {
                    ++out_dataset.stats.skipped_duplicate_edges;
                    continue;
                }

                /* HIP resolution third */
                auto it_a = catalog.find(hip_a);
                auto it_b = catalog.find(hip_b);
                if (it_a == catalog.end() || it_b == catalog.end()) {
                    if (it_a == catalog.end()) {
                        unresolved_hips.insert(hip_a);
                    }
                    if (it_b == catalog.end()) {
                        unresolved_hips.insert(hip_b);
                    }
                    ++out_dataset.stats.skipped_unresolved_segments;
                    continue;
                }

                ConstellationSegment seg{};
                seg.constellation_key = group.key;
                seg.start = make_vertex(hip_a, it_a->second.ra_deg, it_a->second.dec_deg);
                seg.end = make_vertex(hip_b, it_b->second.ra_deg, it_b->second.dec_deg);

                group.segments.push_back(seg);
                out_dataset.segments.push_back(std::move(seg));
                ++out_dataset.stats.loaded_segment_count;
            }
        }

        out_dataset.groups.push_back(std::move(group));
    }

    out_dataset.stats.constellation_count = out_dataset.groups.size();
    out_dataset.stats.unresolved_hip_count = unresolved_hips.size();
    return true;
}

bool load_constellation_boundaries_json(
    const std::filesystem::path& json_path,
    ConstellationDataset& out_dataset,
    std::string& out_error)
{
    out_dataset = ConstellationDataset{};
    out_error.clear();

    std::string content;
    if (!read_file_to_string(json_path, content, out_error)) {
        return false;
    }

    JsonValue root;
    JsonParser parser(content, json_path.string());
    if (!parser.parse(root, out_error)) {
        return false;
    }

    const JsonValue* list_val = root.find("ConstellationBoundaries");
    if (list_val == nullptr || !list_val->is_array()) {
        out_error = json_path.string() + ": Root object must contain 'ConstellationBoundaries' array";
        return false;
    }

    const auto& records = list_val->as_array();
    out_dataset.groups.reserve(records.size());

    for (size_t rec_idx = 0; rec_idx < records.size(); ++rec_idx) {
        if (!records[rec_idx].is_object()) {
            out_error = json_path.string() + ": ConstellationBoundaries[" + std::to_string(rec_idx) +
                        "] must be an object";
            out_dataset = ConstellationDataset{};
            return false;
        }

        const auto& rec = records[rec_idx].as_object();
        auto key_it = rec.find("Key");
        auto lines_it = rec.find("Lines");
        if (key_it == rec.end() || !key_it->second.is_string() ||
            lines_it == rec.end() || !lines_it->second.is_array()) {
            out_error = json_path.string() + ": ConstellationBoundaries[" + std::to_string(rec_idx) +
                        "] missing string 'Key' or array 'Lines'";
            out_dataset = ConstellationDataset{};
            return false;
        }

        ConstellationGroup group{};
        group.key = key_it->second.as_string();
        group.abbr = derive_abbr_from_key(group.key);
        parse_optional_label(rec, group);

        std::unordered_set<EquEdgeKey, EquEdgeKeyHash> seen_edges;
        const auto& polylines = lines_it->second.as_array();

        for (size_t poly_idx = 0; poly_idx < polylines.size(); ++poly_idx) {
            if (!polylines[poly_idx].is_array()) {
                out_error = json_path.string() + ": ConstellationBoundaries[" + std::to_string(rec_idx) +
                            "].Lines[" + std::to_string(poly_idx) + "] must be an array";
                out_dataset = ConstellationDataset{};
                return false;
            }
            const auto& poly = polylines[poly_idx].as_array();
            if (poly.size() < 2) {
                continue;
            }

            for (size_t i = 0; i + 1 < poly.size(); ++i) {
                ++out_dataset.stats.raw_segment_count;

                if (!poly[i].is_string() || !poly[i + 1].is_string()) {
                    ++out_dataset.stats.skipped_invalid_vertices;
                    continue;
                }

                double ra_a = 0.0, dec_a = 0.0;
                double ra_b = 0.0, dec_b = 0.0;
                if (!parse_equ_token(poly[i].as_string(), ra_a, dec_a) ||
                    !parse_equ_token(poly[i + 1].as_string(), ra_b, dec_b)) {
                    ++out_dataset.stats.skipped_invalid_vertices;
                    continue;
                }

                const EquPointKey qa = quantize_equ(ra_a, dec_a);
                const EquPointKey qb = quantize_equ(ra_b, dec_b);

                /* Self-loop check first */
                if (qa == qb) {
                    ++out_dataset.stats.skipped_self_loops;
                    continue;
                }

                /* Duplicate undirected edge check second (per constellation) */
                const EquEdgeKey edge_key = (qa < qb) ? EquEdgeKey{qa, qb} : EquEdgeKey{qb, qa};
                if (!seen_edges.insert(edge_key).second) {
                    ++out_dataset.stats.skipped_duplicate_edges;
                    continue;
                }

                ConstellationSegment seg{};
                seg.constellation_key = group.key;
                seg.start = make_vertex(0, ra_a, dec_a);
                seg.end = make_vertex(0, ra_b, dec_b);

                group.segments.push_back(seg);
                out_dataset.segments.push_back(std::move(seg));
                ++out_dataset.stats.loaded_segment_count;
            }
        }

        out_dataset.groups.push_back(std::move(group));
    }

    out_dataset.stats.constellation_count = out_dataset.groups.size();
    return true;
}

bool load_astro_commons_directory(
    const std::filesystem::path& root_or_file,
    AstroCommonsBundle& out_bundle,
    std::string& out_error)
{
    out_bundle = AstroCommonsBundle{};
    out_error.clear();

    if (root_or_file.empty()) {
        out_error = "Astro_Commons path is empty";
        return false;
    }

    std::error_code ec;
    if (!std::filesystem::exists(root_or_file, ec) || ec) {
        out_error = "Astro_Commons path does not exist: " + root_or_file.string();
        return false;
    }

    std::filesystem::path lines_path;
    std::filesystem::path bounds_path;
    std::filesystem::path hip_csv_path;

    if (std::filesystem::is_directory(root_or_file, ec) && !ec) {
        lines_path = find_first_existing({
            root_or_file / "mitaka" / "constellation_lines.json",
            root_or_file / "constellation_lines.json"
        });
        bounds_path = find_first_existing({
            root_or_file / "mitaka" / "constellation_boundaries.json",
            root_or_file / "constellation_boundaries.json"
        });
        hip_csv_path = find_first_existing({
            root_or_file / "hip" / "hip_constellation_line_star.csv",
            root_or_file / ".." / "hip" / "hip_constellation_line_star.csv",
            root_or_file / "hip_constellation_line_star.csv"
        });
    } else if (std::filesystem::is_regular_file(root_or_file, ec) && !ec) {
        lines_path = root_or_file;
        const auto parent = root_or_file.parent_path();
        hip_csv_path = find_first_existing({
            parent / ".." / "hip" / "hip_constellation_line_star.csv",
            parent / "hip" / "hip_constellation_line_star.csv",
            parent / "hip_constellation_line_star.csv"
        });
        bounds_path = find_first_existing({
            parent / "constellation_boundaries.json"
        });
    } else {
        out_error = "Astro_Commons path is neither a file nor a directory: " + root_or_file.string();
        return false;
    }

    if (lines_path.empty()) {
        out_error = "constellation_lines.json not found under: " + root_or_file.string();
        return false;
    }
    if (hip_csv_path.empty()) {
        out_error = "hip_constellation_line_star.csv not found relative to: " + root_or_file.string();
        return false;
    }

    HipStarCatalog catalog;
    std::string hip_err;
    if (!load_hip_star_csv(hip_csv_path, catalog, hip_err)) {
        out_error = "Failed to load HIP star catalog: " + hip_err;
        return false;
    }

    std::string lines_err;
    if (!load_constellation_lines_json(lines_path, catalog, out_bundle.lines, lines_err)) {
        out_error = "Failed to load constellation lines: " + lines_err;
        return false;
    }
    out_bundle.lines_loaded = true;

    if (!bounds_path.empty()) {
        std::string bounds_err;
        if (load_constellation_boundaries_json(bounds_path, out_bundle.boundaries, bounds_err)) {
            out_bundle.boundaries_loaded = true;
        } else {
            out_bundle.boundaries_loaded = false;
            out_error = "Failed to load constellation boundaries (constellation lines remain active): " + bounds_err;
            return false;
        }
    }

    return true;
}

} // namespace mitaka::core
