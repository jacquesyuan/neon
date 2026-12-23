#include "serialization/json.h"

#include <cmath>
#include <cstdio>
#include <limits>
#include <stdexcept>

namespace neon {
namespace json {

int Value::as_int(int def) const {
    if (type_ != Type::Number || !std::isfinite(num_) ||
        num_ < static_cast<double>(std::numeric_limits<int>::min()) ||
        num_ > static_cast<double>(std::numeric_limits<int>::max()))
        return def;
    return static_cast<int>(num_);
}

int64_t Value::as_int64(int64_t def) const {
    // The upper bound is exclusive: INT64_MAX rounds to 2^63 as a double.
    constexpr double upper_exclusive = 9223372036854775808.0;
    constexpr double lower_inclusive = -9223372036854775808.0;
    if (type_ != Type::Number || !std::isfinite(num_) ||
        num_ < lower_inclusive || num_ >= upper_exclusive)
        return def;
    return static_cast<int64_t>(num_);
}

bool Value::operator==(const Value& other) const {
    if (type_ != other.type_) return false;
    switch (type_) {
        case Type::Null: return true;
        case Type::Bool: return b_ == other.b_;
        case Type::Number: return num_ == other.num_;
        case Type::String: return str_ == other.str_;
        case Type::Array:
            if (arr_.size() != other.arr_.size()) return false;
            for (size_t i = 0; i < arr_.size(); ++i)
                if (arr_[i] != other.arr_[i]) return false;
            return true;
        case Type::Object: {
            if (obj_.size() != other.obj_.size()) return false;
            for (const auto& item : obj_) {
                bool found = false;
                for (const auto& candidate : other.obj_) {
                    if (candidate.first == item.first) {
                        if (item.second != candidate.second) return false;
                        found = true;
                        break;
                    }
                }
                if (!found) return false;
            }
            return true;
        }
    }
    return false;
}

namespace {

int hex_value(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

void append_utf8(std::string& out, uint32_t codepoint) {
    if (codepoint <= 0x7F) {
        out += static_cast<char>(codepoint);
    } else if (codepoint <= 0x7FF) {
        out += static_cast<char>(0xC0 | (codepoint >> 6));
        out += static_cast<char>(0x80 | (codepoint & 0x3F));
    } else if (codepoint <= 0xFFFF) {
        out += static_cast<char>(0xE0 | (codepoint >> 12));
        out += static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (codepoint & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (codepoint >> 18));
        out += static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (codepoint & 0x3F));
    }
}

struct Parser {
    const std::string& text;
    size_t position = 0;
    std::string* error;

    Parser(const std::string& input, std::string* err) : text(input), error(err) {}

    [[noreturn]] void fail(const std::string& message) {
        const std::string full = message + " at position " + std::to_string(position);
        if (error) *error = full;
        throw std::runtime_error(full);
    }

    void skip_ws() {
        while (position < text.size()) {
            const char c = text[position];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') ++position;
            else break;
        }
    }

    char peek() const { return position < text.size() ? text[position] : '\0'; }
    char get() { return position < text.size() ? text[position++] : '\0'; }

    Value parse_document() {
        skip_ws();
        Value result = parse_value();
        skip_ws();
        if (position != text.size()) fail("trailing characters");
        return result;
    }

    Value parse_value() {
        skip_ws();
        const char c = peek();
        switch (c) {
            case '{': return parse_object();
            case '[': return parse_array();
            case '"': return Value(parse_string());
            case 't':
                if (text.compare(position, 4, "true") == 0) {
                    position += 4;
                    return Value(true);
                }
                fail("invalid literal");
            case 'f':
                if (text.compare(position, 5, "false") == 0) {
                    position += 5;
                    return Value(false);
                }
                fail("invalid literal");
            case 'n':
                if (text.compare(position, 4, "null") == 0) {
                    position += 4;
                    return Value();
                }
                fail("invalid literal");
            default:
                if (c == '-' || (c >= '0' && c <= '9')) return parse_number();
                fail("unexpected character");
        }
    }

    Value parse_object() {
        Value result(Type::Object);
        get();
        skip_ws();
        if (peek() == '}') {
            get();
            return result;
        }
        for (;;) {
            skip_ws();
            if (peek() != '"') fail("expected string key");
            std::string key = parse_string();
            skip_ws();
            if (get() != ':') fail("expected ':'");
            result[key] = parse_value();
            skip_ws();
            const char c = get();
            if (c == '}') break;
            if (c != ',') fail("expected ',' or '}'");
        }
        return result;
    }

    Value parse_array() {
        Value result(Type::Array);
        get();
        skip_ws();
        if (peek() == ']') {
            get();
            return result;
        }
        for (;;) {
            result.push_back(parse_value());
            skip_ws();
            const char c = get();
            if (c == ']') break;
            if (c != ',') fail("expected ',' or ']'");
        }
        return result;
    }

    uint32_t parse_hex4() {
        if (position + 4 > text.size()) fail("bad unicode escape");
        uint32_t value = 0;
        for (int i = 0; i < 4; ++i) {
            const int digit = hex_value(get());
            if (digit < 0) fail("bad hex digit");
            value = (value << 4) | static_cast<uint32_t>(digit);
        }
        return value;
    }

    std::string parse_string() {
        if (get() != '"') fail("expected string");
        std::string result;
        while (position < text.size()) {
            const unsigned char c = static_cast<unsigned char>(get());
            if (c == '"') return result;
            if (c < 0x20) fail("unescaped control character");
            if (c != '\\') {
                result += static_cast<char>(c);
                continue;
            }

            const char escape = get();
            switch (escape) {
                case '"': result += '"'; break;
                case '\\': result += '\\'; break;
                case '/': result += '/'; break;
                case 'b': result += '\b'; break;
                case 'f': result += '\f'; break;
                case 'n': result += '\n'; break;
                case 'r': result += '\r'; break;
                case 't': result += '\t'; break;
                case 'u': {
                    uint32_t codepoint = parse_hex4();
                    if (codepoint >= 0xD800 && codepoint <= 0xDBFF) {
                        if (position + 2 > text.size() || text[position] != '\\' ||
                            text[position + 1] != 'u')
                            fail("missing low surrogate");
                        position += 2;
                        const uint32_t low = parse_hex4();
                        if (low < 0xDC00 || low > 0xDFFF) fail("invalid low surrogate");
                        codepoint = 0x10000 + ((codepoint - 0xD800) << 10) + (low - 0xDC00);
                    } else if (codepoint >= 0xDC00 && codepoint <= 0xDFFF) {
                        fail("unexpected low surrogate");
                    }
                    append_utf8(result, codepoint);
                    break;
                }
                default: fail("bad escape");
            }
        }
        fail("unterminated string");
    }

    Value parse_number() {
        const size_t start = position;
        if (peek() == '-') ++position;
        if (peek() == '0') {
            ++position;
            if (peek() >= '0' && peek() <= '9') fail("leading zero in number");
        } else {
            if (peek() < '1' || peek() > '9') fail("expected digit");
            while (peek() >= '0' && peek() <= '9') ++position;
        }
        if (peek() == '.') {
            ++position;
            if (peek() < '0' || peek() > '9') fail("expected fractional digit");
            while (peek() >= '0' && peek() <= '9') ++position;
        }
        if (peek() == 'e' || peek() == 'E') {
            ++position;
            if (peek() == '+' || peek() == '-') ++position;
            if (peek() < '0' || peek() > '9') fail("expected exponent digit");
            while (peek() >= '0' && peek() <= '9') ++position;
        }

        const std::string number = text.substr(start, position - start);
        try {
            size_t consumed = 0;
            const double value = std::stod(number, &consumed);
            if (consumed != number.size() || !std::isfinite(value)) fail("number out of range");
            return Value(value);
        } catch (const std::exception&) {
            fail("invalid number");
        }
    }
};

void append_escaped(std::string& out, const std::string& value) {
    static const char* hex = "0123456789ABCDEF";
    out += '"';
    for (const unsigned char c : value) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    out += "\\u00";
                    out += hex[(c >> 4) & 0xF];
                    out += hex[c & 0xF];
                } else {
                    out += static_cast<char>(c);
                }
        }
    }
    out += '"';
}

void stringify_impl(const Value& value, int indent, int depth, std::string& out) {
    auto newline = [&](int new_depth) {
        if (indent < 0) return;
        out += '\n';
        out.append(static_cast<size_t>(indent) * static_cast<size_t>(new_depth), ' ');
    };

    switch (value.type()) {
        case Type::Null: out += "null"; break;
        case Type::Bool: out += value.as_bool() ? "true" : "false"; break;
        case Type::Number: {
            const double number = value.as_number();
            if (!std::isfinite(number))
                throw std::invalid_argument("JSON cannot represent a non-finite number");
            char buffer[64];
            if (std::floor(number) == number && std::abs(number) < 1e15)
                std::snprintf(buffer, sizeof(buffer), "%.0f", number);
            else
                std::snprintf(buffer, sizeof(buffer), "%.17g", number);
            out += buffer;
            break;
        }
        case Type::String: append_escaped(out, value.as_string()); break;
        case Type::Array: {
            out += '[';
            for (size_t i = 0; i < value.size(); ++i) {
                if (i != 0) out += ',';
                newline(depth + 1);
                stringify_impl(value[i], indent, depth + 1, out);
            }
            if (value.size() != 0) newline(depth);
            out += ']';
            break;
        }
        case Type::Object: {
            out += '{';
            bool first = true;
            for (const auto& item : value.members()) {
                if (!first) out += ',';
                first = false;
                newline(depth + 1);
                append_escaped(out, item.first);
                out += ':';
                if (indent >= 0) out += ' ';
                stringify_impl(item.second, indent, depth + 1, out);
            }
            if (!first) newline(depth);
            out += '}';
            break;
        }
    }
}

} // namespace

Value parse(const std::string& text, std::string* err) {
    if (err) err->clear();
    try {
        Parser parser(text, err);
        return parser.parse_document();
    } catch (const std::exception& exception) {
        if (err && err->empty()) *err = exception.what();
        return Value();
    }
}

std::string stringify(const Value& value, int indent) {
    std::string out;
    stringify_impl(value, indent, 0, out);
    return out;
}

} // namespace json
} // namespace neon
