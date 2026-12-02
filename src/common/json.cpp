#include "common/json.hpp"

#include <cctype>
#include <cmath>
#include <cstddef>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

namespace os_json {

static void escape_string(const std::string& str, std::ostringstream& oss) {
    oss << '"';
    for (char c : str) {
        switch (c) {
            case '"':
                oss << "\\\"";
                break;
            case '\\':
                oss << "\\\\";
                break;
            case '\b':
                oss << "\\b";
                break;
            case '\f':
                oss << "\\f";
                break;
            case '\n':
                oss << "\\n";
                break;
            case '\r':
                oss << "\\r";
                break;
            case '\t':
                oss << "\\t";
                break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    oss << "\\u" << std::hex << std::setw(4) << std::setfill('0')
                        << static_cast<int>(c);
                } else {
                    oss << c;
                }
                break;
        }
    }
    oss << '"';
}

void JsonValue::dump_internal(std::ostringstream& oss, int current_indent, int indent_step) const {
    switch (type_) {
        case JsonType::Null:
            oss << "null";
            break;
        case JsonType::Bool:
            oss << (bool_val_ ? "true" : "false");
            break;
        case JsonType::Int:
            oss << int_val_;
            break;
        case JsonType::Double:
            if (std::isnan(double_val_) || std::isinf(double_val_)) {
                oss << "null";
            } else {
                std::ostringstream num_ss;
                num_ss << std::setprecision(6) << double_val_;
                std::string s = num_ss.str();
                if (s.find('.') == std::string::npos && s.find('e') == std::string::npos &&
                    s.find('E') == std::string::npos) {
                    s += ".0";
                }
                oss << s;
            }
            break;
        case JsonType::String:
            escape_string(string_val_, oss);
            break;
        case JsonType::Array: {
            if (array_val_.empty()) {
                oss << "[]";
                break;
            }
            oss << "[\n";
            for (size_t i = 0; i < array_val_.size(); ++i) {
                oss << std::string(current_indent + indent_step, ' ');
                array_val_[i].dump_internal(oss, current_indent + indent_step, indent_step);
                if (i + 1 < array_val_.size()) {
                    oss << ",";
                }
                oss << "\n";
            }
            oss << std::string(current_indent, ' ') << "]";
            break;
        }
        case JsonType::Object: {
            if (object_val_.empty()) {
                oss << "{}";
                break;
            }
            oss << "{\n";
            for (size_t i = 0; i < object_val_.size(); ++i) {
                oss << std::string(current_indent + indent_step, ' ');
                escape_string(object_val_[i].first, oss);
                oss << ": ";
                object_val_[i].second.dump_internal(oss, current_indent + indent_step, indent_step);
                if (i + 1 < object_val_.size()) {
                    oss << ",";
                }
                oss << "\n";
            }
            oss << std::string(current_indent, ' ') << "}";
            break;
        }
    }
}

std::string JsonValue::dump(int indent) const {
    std::ostringstream oss;
    int step = (indent > 0) ? indent : 0;
    dump_internal(oss, 0, step);
    return oss.str();
}

// Simple Recursive-Descent Parser
class JsonParser {
   public:
    explicit JsonParser(const std::string& input) : src_(input), pos_(0) {}

    JsonValue parse() {
        skip_whitespace();
        JsonValue val = parse_value();
        skip_whitespace();
        if (pos_ < src_.size()) {
            throw std::runtime_error("Unexpected trailing characters after JSON root");
        }
        return val;
    }

   private:
    void skip_whitespace() {
        while (pos_ < src_.size() && (src_[pos_] == ' ' || src_[pos_] == '\t' ||
                                      src_[pos_] == '\n' || src_[pos_] == '\r')) {
            pos_++;
        }
    }

    char peek() const {
        if (pos_ >= src_.size()) return '\0';
        return src_[pos_];
    }

    char get() {
        if (pos_ >= src_.size()) return '\0';
        return src_[pos_++];
    }

    void expect(char c) {
        if (get() != c) {
            throw std::runtime_error(std::string("Expected character '") + c + "'");
        }
    }

    JsonValue parse_value() {
        skip_whitespace();
        char c = peek();
        if (c == 'n') return parse_null();
        if (c == 't' || c == 'f') return parse_bool();
        if (c == '"') return parse_string();
        if (c == '[') return parse_array();
        if (c == '{') return parse_object();
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) return parse_number();

        throw std::runtime_error(std::string("Unexpected character in JSON: '") + c + "'");
    }

    JsonValue parse_null() {
        if (src_.substr(pos_, 4) == "null") {
            pos_ += 4;
            return JsonValue();
        }
        throw std::runtime_error("Invalid literal while expecting null");
    }

    JsonValue parse_bool() {
        if (src_.substr(pos_, 4) == "true") {
            pos_ += 4;
            return JsonValue(true);
        }
        if (src_.substr(pos_, 5) == "false") {
            pos_ += 5;
            return JsonValue(false);
        }
        throw std::runtime_error("Invalid boolean literal");
    }

    JsonValue parse_string() {
        expect('"');
        std::string s;
        while (pos_ < src_.size()) {
            char c = get();
            if (c == '"') {
                return JsonValue(s);
            }
            if (c == '\\') {
                char esc = get();
                switch (esc) {
                    case '"':
                        s += '"';
                        break;
                    case '\\':
                        s += '\\';
                        break;
                    case '/':
                        s += '/';
                        break;
                    case 'b':
                        s += '\b';
                        break;
                    case 'f':
                        s += '\f';
                        break;
                    case 'n':
                        s += '\n';
                        break;
                    case 'r':
                        s += '\r';
                        break;
                    case 't':
                        s += '\t';
                        break;
                    case 'u': {
                        // Skip 4 hex digits for simplicity or parse
                        if (pos_ + 4 <= src_.size()) {
                            pos_ += 4;
                        }
                        s += '?';
                        break;
                    }
                    default:
                        s += esc;
                        break;
                }
            } else {
                s += c;
            }
        }
        throw std::runtime_error("Unterminated string in JSON");
    }

    JsonValue parse_number() {
        size_t start = pos_;
        if (peek() == '-') pos_++;
        while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
            pos_++;
        }
        bool is_float = false;
        if (pos_ < src_.size() && src_[pos_] == '.') {
            is_float = true;
            pos_++;
            while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
                pos_++;
            }
        }
        if (pos_ < src_.size() && (src_[pos_] == 'e' || src_[pos_] == 'E')) {
            is_float = true;
            pos_++;
            if (pos_ < src_.size() && (src_[pos_] == '+' || src_[pos_] == '-')) {
                pos_++;
            }
            while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
                pos_++;
            }
        }

        std::string num_str = src_.substr(start, pos_ - start);
        if (is_float) {
            return JsonValue(std::stod(num_str));
        } else {
            return JsonValue(std::stoll(num_str));
        }
    }

    JsonValue parse_array() {
        expect('[');
        JsonValue arr = JsonValue::array();
        skip_whitespace();
        if (peek() == ']') {
            get();
            return arr;
        }

        while (true) {
            arr.push_back(parse_value());
            skip_whitespace();
            char c = peek();
            if (c == ']') {
                get();
                break;
            } else if (c == ',') {
                get();
            } else {
                throw std::runtime_error(std::string("Expected ',' or ']' in array, got '") + c +
                                         "'");
            }
        }
        return arr;
    }

    JsonValue parse_object() {
        expect('{');
        JsonValue obj = JsonValue::object();
        skip_whitespace();
        if (peek() == '}') {
            get();
            return obj;
        }

        while (true) {
            skip_whitespace();
            if (peek() != '"') {
                throw std::runtime_error("Expected string key in object");
            }
            JsonValue key_val = parse_string();
            skip_whitespace();
            expect(':');
            skip_whitespace();
            JsonValue val = parse_value();
            obj.set(key_val.as_string(), std::move(val));
            skip_whitespace();
            char c = peek();
            if (c == '}') {
                get();
                break;
            } else if (c == ',') {
                get();
            } else {
                throw std::runtime_error(std::string("Expected ',' or '}' in object, got '") + c +
                                         "'");
            }
        }
        return obj;
    }

    std::string src_;
    size_t pos_;
};

JsonValue JsonValue::parse(const std::string& str) {
    JsonParser parser(str);
    return parser.parse();
}

}  // namespace os_json
