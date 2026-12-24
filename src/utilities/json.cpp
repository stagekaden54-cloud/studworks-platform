#include "studworks/json.hpp"

#include <cctype>
#include <cmath>
#include <sstream>
#include <utility>

namespace studworks {
namespace {

struct Parser {
    const std::string& text;
    std::size_t i = 0;
    std::string error;

    void skip() {
        while (i < text.size() && std::isspace(static_cast<unsigned char>(text[i]))) {
            ++i;
        }
    }

    bool consume(char c) {
        skip();
        if (i < text.size() && text[i] == c) {
            ++i;
            return true;
        }
        return false;
    }

    Json parse_value() {
        skip();
        if (i >= text.size()) {
            error = "unexpected end of JSON";
            return {};
        }
        const char c = text[i];
        if (c == '{') {
            return parse_object();
        }
        if (c == '[') {
            return parse_array();
        }
        if (c == '"') {
            return parse_string();
        }
        if (c == 't' || c == 'f') {
            return parse_bool();
        }
        if (c == 'n') {
            return parse_null();
        }
        return parse_number();
    }

    Json parse_object() {
        Json value;
        value.type = Json::Type::Object;
        ++i;
        skip();
        if (consume('}')) {
            return value;
        }
        while (i < text.size()) {
            Json key = parse_string();
            if (!error.empty() || !consume(':')) {
                if (error.empty()) {
                    error = "expected ':' in object";
                }
                return {};
            }
            value.object[key.string] = parse_value();
            if (!error.empty()) {
                return {};
            }
            if (consume('}')) {
                return value;
            }
            if (!consume(',')) {
                error = "expected ',' or '}' in object";
                return {};
            }
        }
        error = "unterminated object";
        return {};
    }

    Json parse_array() {
        Json value;
        value.type = Json::Type::Array;
        ++i;
        skip();
        if (consume(']')) {
            return value;
        }
        while (i < text.size()) {
            value.array.push_back(parse_value());
            if (!error.empty()) {
                return {};
            }
            if (consume(']')) {
                return value;
            }
            if (!consume(',')) {
                error = "expected ',' or ']' in array";
                return {};
            }
        }
        error = "unterminated array";
        return {};
    }

    Json parse_string() {
        Json value;
        value.type = Json::Type::String;
        if (!consume('"')) {
            error = "expected string";
            return {};
        }
        while (i < text.size()) {
            const char c = text[i++];
            if (c == '"') {
                return value;
            }
            if (c == '\\' && i < text.size()) {
                const char e = text[i++];
                switch (e) {
                    case '"':
                    case '\\':
                    case '/':
                        value.string.push_back(e);
                        break;
                    case 'b':
                        value.string.push_back('\b');
                        break;
                    case 'f':
                        value.string.push_back('\f');
                        break;
                    case 'n':
                        value.string.push_back('\n');
                        break;
                    case 'r':
                        value.string.push_back('\r');
                        break;
                    case 't':
                        value.string.push_back('\t');
                        break;
                    default:
                        value.string.push_back(e);
                        break;
                }
            } else {
                value.string.push_back(c);
            }
        }
        error = "unterminated string";
        return {};
    }

    Json parse_bool() {
        Json value;
        value.type = Json::Type::Bool;
        if (text.compare(i, 4, "true") == 0) {
            i += 4;
            value.boolean = true;
            return value;
        }
        if (text.compare(i, 5, "false") == 0) {
            i += 5;
            value.boolean = false;
            return value;
        }
        error = "invalid boolean";
        return {};
    }

    Json parse_null() {
        if (text.compare(i, 4, "null") == 0) {
            i += 4;
            return {};
        }
        error = "invalid null";
        return {};
    }

    Json parse_number() {
        const std::size_t start = i;
        if (i < text.size() && (text[i] == '-' || text[i] == '+')) {
            ++i;
        }
        while (i < text.size() && (std::isdigit(static_cast<unsigned char>(text[i])) || text[i] == '.' ||
                                   text[i] == 'e' || text[i] == 'E' || text[i] == '+' || text[i] == '-')) {
            ++i;
        }
        if (start == i) {
            error = "invalid JSON value";
            return {};
        }
        Json value;
        value.type = Json::Type::Number;
        try {
            value.number = std::stod(text.substr(start, i - start));
        } catch (...) {
            error = "invalid number";
        }
        return value;
    }
};

void dump_string(std::ostringstream& out, const std::string& value) {
    out << '"';
    for (char c : value) {
        switch (c) {
            case '"':
                out << "\\\"";
                break;
            case '\\':
                out << "\\\\";
                break;
            case '\n':
                out << "\\n";
                break;
            case '\r':
                out << "\\r";
                break;
            case '\t':
                out << "\\t";
                break;
            default:
                out << c;
                break;
        }
    }
    out << '"';
}

void dump_value(std::ostringstream& out, const Json& value, int indent, int depth) {
    const std::string pad(static_cast<std::size_t>(indent * depth), ' ');
    const std::string pad_in(static_cast<std::size_t>(indent * (depth + 1)), ' ');
    switch (value.type) {
        case Json::Type::Null:
            out << "null";
            break;
        case Json::Type::Bool:
            out << (value.boolean ? "true" : "false");
            break;
        case Json::Type::Number:
            out << value.number;
            break;
        case Json::Type::String:
            dump_string(out, value.string);
            break;
        case Json::Type::Array:
            out << '[';
            for (std::size_t i = 0; i < value.array.size(); ++i) {
                if (indent > 0) {
                    out << '\n' << pad_in;
                }
                dump_value(out, value.array[i], indent, depth + 1);
                if (i + 1 < value.array.size()) {
                    out << ',';
                }
            }
            if (indent > 0 && !value.array.empty()) {
                out << '\n' << pad;
            }
            out << ']';
            break;
        case Json::Type::Object:
            out << '{';
            {
                std::size_t i = 0;
                for (const auto& entry : value.object) {
                    if (indent > 0) {
                        out << '\n' << pad_in;
                    }
                    dump_string(out, entry.first);
                    out << (indent > 0 ? ": " : ":");
                    dump_value(out, entry.second, indent, depth + 1);
                    if (++i < value.object.size()) {
                        out << ',';
                    }
                }
            }
            if (indent > 0 && !value.object.empty()) {
                out << '\n' << pad;
            }
            out << '}';
            break;
    }
}

}  // namespace

Json Json::parse(const std::string& text, std::string* error) {
    Parser parser{text};
    Json value = parser.parse_value();
    parser.skip();
    if (parser.error.empty() && parser.i != text.size()) {
        parser.error = "trailing JSON content";
    }
    if (error) {
        *error = parser.error;
    }
    if (!parser.error.empty()) {
        return {};
    }
    return value;
}

std::string Json::dump(int indent) const {
    std::ostringstream out;
    dump_value(out, *this, indent, 0);
    return out.str();
}

const Json* Json::get(const std::string& key) const {
    if (type != Type::Object) {
        return nullptr;
    }
    const auto it = object.find(key);
    return it == object.end() ? nullptr : &it->second;
}

std::string Json::as_string(const std::string& fallback) const {
    return type == Type::String ? string : fallback;
}

double Json::as_number(double fallback) const {
    return type == Type::Number ? number : fallback;
}

bool Json::as_bool(bool fallback) const {
    return type == Type::Bool ? boolean : fallback;
}

Json json_object() {
    Json value;
    value.type = Json::Type::Object;
    return value;
}

Json json_array() {
    Json value;
    value.type = Json::Type::Array;
    return value;
}

Json json_string(std::string value) {
    Json json;
    json.type = Json::Type::String;
    json.string = std::move(value);
    return json;
}

Json json_number(double value) {
    Json json;
    json.type = Json::Type::Number;
    json.number = value;
    return json;
}

Json json_bool(bool value) {
    Json json;
    json.type = Json::Type::Bool;
    json.boolean = value;
    return json;
}

}  // namespace studworks
