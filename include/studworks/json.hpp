#pragma once

#include <map>
#include <string>
#include <vector>

namespace studworks {

class Json {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };

    Type type = Type::Null;
    bool boolean = false;
    double number = 0.0;
    std::string string;
    std::vector<Json> array;
    std::map<std::string, Json> object;

    static Json parse(const std::string& text, std::string* error = nullptr);
    std::string dump(int indent = 0) const;

    bool is_null() const { return type == Type::Null; }
    bool is_object() const { return type == Type::Object; }
    bool is_array() const { return type == Type::Array; }
    bool is_string() const { return type == Type::String; }
    bool is_number() const { return type == Type::Number; }

    const Json* get(const std::string& key) const;
    std::string as_string(const std::string& fallback = {}) const;
    double as_number(double fallback = 0.0) const;
    bool as_bool(bool fallback = false) const;
};

Json json_object();
Json json_array();
Json json_string(std::string value);
Json json_number(double value);
Json json_bool(bool value);

}  // namespace studworks
