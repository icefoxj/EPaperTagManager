#pragma once

// A small JSON value: enough for the design format and the registry, with
// objects that keep their members in order (so a design written back reads
// like the one that was loaded). UTF-8 in and out.

#include <stdint.h>

#include <string>
#include <utility>
#include <vector>

namespace eptag {

class Json {
public:
    enum class Type : uint8_t { Null, Bool, Number, String, Array, Object };
    using Member = std::pair<std::string, Json>;

    Json() {}
    static Json null(){ return Json(); }
    static Json boolean(bool b);
    static Json number(double v);
    static Json string(const std::string& s);
    static Json array();
    static Json object();

    Type type() const { return type_; }
    bool isNull() const { return type_ == Type::Null; }
    bool isBool() const { return type_ == Type::Bool; }
    bool isNumber() const { return type_ == Type::Number; }
    bool isString() const { return type_ == Type::String; }
    bool isArray() const { return type_ == Type::Array; }
    bool isObject() const { return type_ == Type::Object; }

    bool               asBool(bool def = false) const { return type_ == Type::Bool ? bool_ : def; }
    double             asNumber(double def = 0.0) const { return type_ == Type::Number ? num_ : def; }
    int                asInt(int def = 0) const;   // numbers rounded half up
    const std::string& asString() const { return str_; }   // "" unless a string

    // Arrays
    const std::vector<Json>& items() const { return items_; }
    Json&                    push(const Json& v);
    // Objects
    const std::vector<Member>& members() const { return members_; }
    const Json*                find(const std::string& key) const;
    Json&                      set(const std::string& key, const Json& v);   // replaces or appends

    static bool parse(const std::string& text, Json& out, std::string* err = nullptr);
    // indent < 0: compact; otherwise pretty-printed with that many spaces
    std::string dump(int indent = 2) const;

private:
    void dumpTo(std::string& out, int indent, int depth) const;

    Type                type_ = Type::Null;
    bool                bool_ = false;
    double              num_ = 0.0;
    std::string         str_;
    std::vector<Json>   items_;
    std::vector<Member> members_;
};

// Appends the UTF-8 bytes of a code point
void appendUtf8(std::string& out, uint32_t cp);
// Next code point of UTF-8 text at i (advanced); invalid bytes read as U+FFFD
uint32_t nextCodePoint(const std::string& s, size_t& i);

}  // namespace eptag
