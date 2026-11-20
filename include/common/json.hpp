#pragma once

#include <cstddef>
#include <initializer_list>
#include <map>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace os_json {

enum class JsonType {
    Null,
    Bool,
    Int,
    Double,
    String,
    Array,
    Object
};

class JsonValue {
public:
    JsonValue() : type_(JsonType::Null) {}
    JsonValue(std::nullptr_t) : type_(JsonType::Null) {}
    JsonValue(bool b) : type_(JsonType::Bool), bool_val_(b) {}
    JsonValue(int i) : type_(JsonType::Int), int_val_(i) {}
    JsonValue(long l) : type_(JsonType::Int), int_val_(l) {}
    JsonValue(long long ll) : type_(JsonType::Int), int_val_(ll) {}
    JsonValue(unsigned int u) : type_(JsonType::Int), int_val_(static_cast<long long>(u)) {}
    JsonValue(unsigned long ul) : type_(JsonType::Int), int_val_(static_cast<long long>(ul)) {}
    JsonValue(unsigned long long ull) : type_(JsonType::Int), int_val_(static_cast<long long>(ull)) {}
    JsonValue(double d) : type_(JsonType::Double), double_val_(d) {}
    JsonValue(const char* s) : type_(JsonType::String), string_val_(s ? s : "") {}
    JsonValue(std::string s) : type_(JsonType::String), string_val_(std::move(s)) {}

    static JsonValue array() {
        JsonValue val;
        val.type_ = JsonType::Array;
        return val;
    }

    static JsonValue object() {
        JsonValue val;
        val.type_ = JsonType::Object;
        return val;
    }

    JsonType type() const { return type_; }
    bool is_null() const { return type_ == JsonType::Null; }
    bool is_bool() const { return type_ == JsonType::Bool; }
    bool is_int() const { return type_ == JsonType::Int; }
    bool is_double() const { return type_ == JsonType::Double; }
    bool is_number() const { return type_ == JsonType::Int || type_ == JsonType::Double; }
    bool is_string() const { return type_ == JsonType::String; }
    bool is_array() const { return type_ == JsonType::Array; }
    bool is_object() const { return type_ == JsonType::Object; }

    bool as_bool() const {
        if (!is_bool()) throw std::runtime_error("JsonValue is not a boolean");
        return bool_val_;
    }

    long long as_int() const {
        if (type_ == JsonType::Int) return int_val_;
        if (type_ == JsonType::Double) return static_cast<long long>(double_val_);
        throw std::runtime_error("JsonValue is not an integer");
    }

    double as_double() const {
        if (type_ == JsonType::Double) return double_val_;
        if (type_ == JsonType::Int) return static_cast<double>(int_val_);
        throw std::runtime_error("JsonValue is not a double");
    }

    const std::string& as_string() const {
        if (!is_string()) throw std::runtime_error("JsonValue is not a string");
        return string_val_;
    }

    const std::vector<JsonValue>& as_array() const {
        if (!is_array()) throw std::runtime_error("JsonValue is not an array");
        return array_val_;
    }

    std::vector<JsonValue>& as_array() {
        if (!is_array()) throw std::runtime_error("JsonValue is not an array");
        return array_val_;
    }

    void push_back(JsonValue item) {
        if (!is_array()) {
            type_ = JsonType::Array;
        }
        array_val_.push_back(std::move(item));
    }

    void set(const std::string& key, JsonValue value) {
        if (!is_object()) {
            type_ = JsonType::Object;
        }
        for (auto& kv : object_val_) {
            if (kv.first == key) {
                kv.second = std::move(value);
                return;
            }
        }
        object_val_.emplace_back(key, std::move(value));
    }

    bool has_key(const std::string& key) const {
        if (!is_object()) return false;
        for (const auto& kv : object_val_) {
            if (kv.first == key) return true;
        }
        return false;
    }

    const JsonValue& get(const std::string& key) const {
        if (!is_object()) throw std::runtime_error("JsonValue is not an object");
        for (const auto& kv : object_val_) {
            if (kv.first == key) return kv.second;
        }
        throw std::runtime_error("Key not found in JsonValue object: " + key);
    }

    const std::vector<std::pair<std::string, JsonValue>>& as_object() const {
        if (!is_object()) throw std::runtime_error("JsonValue is not an object");
        return object_val_;
    }

    std::string dump(int indent = 2) const;
    static JsonValue parse(const std::string& str);

private:
    void dump_internal(std::ostringstream& oss, int current_indent, int indent_step) const;

    JsonType type_{JsonType::Null};
    bool bool_val_{false};
    long long int_val_{0};
    double double_val_{0.0};
    std::string string_val_;
    std::vector<JsonValue> array_val_;
    std::vector<std::pair<std::string, JsonValue>> object_val_;
};

} // namespace os_json
