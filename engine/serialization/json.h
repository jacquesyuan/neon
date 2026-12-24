// =============================================================================
// NEON Engine - JSON value, parser and serializer
// =============================================================================
#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace neon {
namespace json {

enum class Type { Null, Bool, Number, String, Array, Object };

class Value {
public:
    using Array = std::vector<Value>;
    using Object = std::vector<std::pair<std::string, Value>>;

    Value() = default;
    explicit Value(Type t) : type_(t) {}
    Value(bool b) : type_(Type::Bool), b_(b) {}
    Value(int i) : type_(Type::Number), num_(static_cast<double>(i)) {}
    Value(int64_t i) : type_(Type::Number), num_(static_cast<double>(i)) {}
    Value(double d) : type_(Type::Number), num_(d) {}
    Value(const char* s) : type_(Type::String), str_(s ? s : "") {}
    Value(const std::string& s) : type_(Type::String), str_(s) {}

    Type type() const { return type_; }
    bool is_null() const { return type_ == Type::Null; }
    bool is_bool() const { return type_ == Type::Bool; }
    bool is_number() const { return type_ == Type::Number; }
    bool is_string() const { return type_ == Type::String; }
    bool is_array() const { return type_ == Type::Array; }
    bool is_object() const { return type_ == Type::Object; }

    bool as_bool(bool def = false) const { return type_ == Type::Bool ? b_ : def; }
    double as_number(double def = 0.0) const { return type_ == Type::Number ? num_ : def; }
    int as_int(int def = 0) const;
    int64_t as_int64(int64_t def = 0) const;
    std::string as_string(const std::string& def = "") const {
        return type_ == Type::String ? str_ : def;
    }

    void set_bool(bool v) { reset(Type::Bool); b_ = v; }
    void set_number(double v) { reset(Type::Number); num_ = v; }
    void set_string(const std::string& v) { reset(Type::String); str_ = v; }

    size_t size() const { return type_ == Type::Array ? arr_.size() : 0; }
    bool empty() const { return size() == 0; }
    Value& operator[](size_t i) {
        if (type_ != Type::Array) reset(Type::Array);
        if (i >= arr_.size()) arr_.resize(i + 1);
        return arr_[i];
    }
    const Value& operator[](size_t i) const {
        static const Value null_value;
        if (type_ != Type::Array || i >= arr_.size()) return null_value;
        return arr_[i];
    }
    void push_back(Value v) {
        if (type_ != Type::Array) reset(Type::Array);
        arr_.push_back(std::move(v));
    }

    Value& operator[](const std::string& key) {
        if (type_ != Type::Object) reset(Type::Object);
        for (auto& item : obj_) if (item.first == key) return item.second;
        obj_.emplace_back(key, Value{});
        return obj_.back().second;
    }
    const Value& operator[](const std::string& key) const {
        static const Value null_value;
        if (type_ != Type::Object) return null_value;
        for (const auto& item : obj_) if (item.first == key) return item.second;
        return null_value;
    }
    bool contains(const std::string& key) const {
        if (type_ != Type::Object) return false;
        for (const auto& item : obj_) if (item.first == key) return true;
        return false;
    }
    const Object& members() const {
        static const Object empty;
        return type_ == Type::Object ? obj_ : empty;
    }
    std::vector<std::string> keys() const {
        std::vector<std::string> result;
        if (type_ == Type::Object)
            for (const auto& item : obj_) result.push_back(item.first);
        return result;
    }

    bool operator==(const Value& other) const;
    bool operator!=(const Value& other) const { return !(*this == other); }

private:
    void reset(Type t) {
        type_ = t;
        b_ = false;
        num_ = 0;
        str_.clear();
        arr_.clear();
        obj_.clear();
    }

    Type type_ = Type::Null;
    bool b_ = false;
    double num_ = 0;
    std::string str_;
    Array arr_;
    Object obj_;
};

// Parse a JSON document. On error, returns Null and fills *err when provided.
Value parse(const std::string& text, std::string* err = nullptr);
// Serialize with optional pretty indentation (indent < 0 => compact).
// Throws std::invalid_argument if a number is not finite.
std::string stringify(const Value& v, int indent = -1);

} // namespace json
} // namespace neon
