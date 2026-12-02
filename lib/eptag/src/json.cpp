#include "eptag/json.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace eptag {

Json Json::boolean(bool b){
    Json j;
    j.type_ = Type::Bool;
    j.bool_ = b;
    return j;
}

Json Json::number(double v){
    Json j;
    j.type_ = Type::Number;
    j.num_ = v;
    return j;
}

Json Json::string(const std::string& s){
    Json j;
    j.type_ = Type::String;
    j.str_ = s;
    return j;
}

Json Json::array(){
    Json j;
    j.type_ = Type::Array;
    return j;
}

Json Json::object(){
    Json j;
    j.type_ = Type::Object;
    return j;
}

int Json::asInt(int def) const {
    if (type_ != Type::Number) return def;
    return static_cast<int>(floor(num_ + 0.5));
}

Json& Json::push(const Json& v){
    items_.push_back(v);
    return items_.back();
}

const Json* Json::find(const std::string& key) const {
    for (const Member& m : members_){
        if (m.first == key) return &m.second;
    }
    return nullptr;
}

Json& Json::set(const std::string& key, const Json& v){
    for (Member& m : members_){
        if (m.first == key){
            m.second = v;
            return m.second;
        }
    }
    members_.push_back(Member(key, v));
    return members_.back().second;
}

// ---------------------------------------------------------------- UTF-8

void appendUtf8(std::string& out, uint32_t cp){
    if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
    if (cp < 0x80){
        out += static_cast<char>(cp);
    } else if (cp < 0x800){
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000){
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

uint32_t nextCodePoint(const std::string& s, size_t& i){
    const unsigned char c = static_cast<unsigned char>(s[i]);
    if (c < 0x80){
        i++;
        return c;
    }
    int n = 0;
    uint32_t cp = 0, min = 0;
    if ((c & 0xE0) == 0xC0){
        n = 1;
        cp = c & 0x1F;
        min = 0x80;
    } else if ((c & 0xF0) == 0xE0){
        n = 2;
        cp = c & 0x0F;
        min = 0x800;
    } else if ((c & 0xF8) == 0xF0){
        n = 3;
        cp = c & 0x07;
        min = 0x10000;
    } else {
        i++;
        return 0xFFFD;
    }
    if (i + n >= s.size()){   // truncated sequence at the end
        i = s.size();
        return 0xFFFD;
    }
    for (int k = 1; k <= n; k++){
        const unsigned char d = static_cast<unsigned char>(s[i + k]);
        if ((d & 0xC0) != 0x80){
            i += k;
            return 0xFFFD;
        }
        cp = (cp << 6) | (d & 0x3F);
    }
    i += n + 1;
    if (cp < min || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return 0xFFFD;
    return cp;
}

// ---------------------------------------------------------------- parse

namespace {

class Parser {
public:
    Parser(const std::string& t): t_(t) {}

    bool parse(Json& out, std::string* err){
        skip();
        if (!value(out, 0)) return fail(err);
        skip();
        if (p_ != t_.size()){
            msg_ = "text after the end of the value";
            return fail(err);
        }
        return true;
    }

private:
    bool fail(std::string* err){
        if (err){
            // Line and column of the failure, for messages about hand-edited files
            int line = 1, col = 1;
            for (size_t i = 0; i < p_ && i < t_.size(); i++){
                if (t_[i] == '\n'){
                    line++;
                    col = 1;
                } else {
                    col++;
                }
            }
            char s[200];
            snprintf(s, sizeof(s), "JSON error at line %d, column %d: %s", line, col, msg_.c_str());
            *err = s;
        }
        return false;
    }

    void skip(){
        while (p_ < t_.size() && (t_[p_] == ' ' || t_[p_] == '\t' || t_[p_] == '\n' || t_[p_] == '\r')) p_++;
    }

    bool lit(const char* word){
        const size_t n = strlen(word);
        if (t_.compare(p_, n, word) != 0) return false;
        p_ += n;
        return true;
    }

    bool value(Json& out, int depth){
        if (depth > 64){
            msg_ = "nested too deeply";
            return false;
        }
        if (p_ >= t_.size()){
            msg_ = "unexpected end";
            return false;
        }
        const char c = t_[p_];
        if (c == '{') return object(out, depth);
        if (c == '[') return array(out, depth);
        if (c == '"'){
            std::string s;
            if (!str(s)) return false;
            out = Json::string(s);
            return true;
        }
        if (lit("true")){
            out = Json::boolean(true);
            return true;
        }
        if (lit("false")){
            out = Json::boolean(false);
            return true;
        }
        if (lit("null")){
            out = Json::null();
            return true;
        }
        return number(out);
    }

    bool number(Json& out){
        const size_t start = p_;
        if (p_ < t_.size() && t_[p_] == '-') p_++;
        bool digits = false;
        while (p_ < t_.size() && t_[p_] >= '0' && t_[p_] <= '9'){
            p_++;
            digits = true;
        }
        if (p_ < t_.size() && t_[p_] == '.'){
            p_++;
            while (p_ < t_.size() && t_[p_] >= '0' && t_[p_] <= '9'){
                p_++;
                digits = true;
            }
        }
        if (digits && p_ < t_.size() && (t_[p_] == 'e' || t_[p_] == 'E')){
            p_++;
            if (p_ < t_.size() && (t_[p_] == '+' || t_[p_] == '-')) p_++;
            while (p_ < t_.size() && t_[p_] >= '0' && t_[p_] <= '9') p_++;
        }
        if (!digits){
            p_ = start;
            msg_ = "expected a value";
            return false;
        }
        // strtod reads the decimal point of the C locale, which is what JSON uses
        out = Json::number(strtod(t_.substr(start, p_ - start).c_str(), nullptr));
        return true;
    }

    bool hex4(uint32_t& v){
        if (p_ + 4 > t_.size()){
            msg_ = "short \\u escape";
            return false;
        }
        v = 0;
        for (int k = 0; k < 4; k++){
            const char c = t_[p_++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= c - '0';
            else if (c >= 'a' && c <= 'f') v |= c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') v |= c - 'A' + 10;
            else {
                msg_ = "bad \\u escape";
                return false;
            }
        }
        return true;
    }

    bool str(std::string& out){
        p_++;   // opening quote
        while (p_ < t_.size()){
            const char c = t_[p_++];
            if (c == '"') return true;
            if (static_cast<unsigned char>(c) < 0x20){
                msg_ = "control character in a string";
                return false;
            }
            if (c != '\\'){
                out += c;
                continue;
            }
            if (p_ >= t_.size()) break;
            const char e = t_[p_++];
            switch (e){
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case '/': out += '/'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'u': {
                    uint32_t cp;
                    if (!hex4(cp)) return false;
                    if (cp >= 0xD800 && cp <= 0xDBFF && p_ + 1 < t_.size() && t_[p_] == '\\' && t_[p_ + 1] == 'u'){
                        const size_t save = p_;
                        p_ += 2;
                        uint32_t lo;
                        if (!hex4(lo)) return false;
                        if (lo >= 0xDC00 && lo <= 0xDFFF){
                            cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                        } else {
                            p_ = save;   // a lone high surrogate: U+FFFD, then read the next escape again
                            cp = 0xFFFD;
                        }
                    }
                    appendUtf8(out, cp);
                    break;
                }
                default:
                    msg_ = "bad escape";
                    return false;
            }
        }
        msg_ = "unterminated string";
        return false;
    }

    bool array(Json& out, int depth){
        p_++;
        out = Json::array();
        skip();
        if (p_ < t_.size() && t_[p_] == ']'){
            p_++;
            return true;
        }
        for (;;){
            Json v;
            skip();
            if (!value(v, depth + 1)) return false;
            out.push(v);
            skip();
            if (p_ < t_.size() && t_[p_] == ','){
                p_++;
                continue;
            }
            if (p_ < t_.size() && t_[p_] == ']'){
                p_++;
                return true;
            }
            msg_ = "expected , or ]";
            return false;
        }
    }

    bool object(Json& out, int depth){
        p_++;
        out = Json::object();
        skip();
        if (p_ < t_.size() && t_[p_] == '}'){
            p_++;
            return true;
        }
        for (;;){
            skip();
            if (p_ >= t_.size() || t_[p_] != '"'){
                msg_ = "expected a member name";
                return false;
            }
            std::string key;
            if (!str(key)) return false;
            skip();
            if (p_ >= t_.size() || t_[p_] != ':'){
                msg_ = "expected :";
                return false;
            }
            p_++;
            skip();
            Json v;
            if (!value(v, depth + 1)) return false;
            out.set(key, v);
            skip();
            if (p_ < t_.size() && t_[p_] == ','){
                p_++;
                continue;
            }
            if (p_ < t_.size() && t_[p_] == '}'){
                p_++;
                return true;
            }
            msg_ = "expected , or }";
            return false;
        }
    }

    const std::string& t_;
    size_t             p_ = 0;
    std::string        msg_;
};

void quote(std::string& out, const std::string& s){
    out += '"';
    for (unsigned char c : s){
        switch (c){
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            default:
                if (c < 0x20){
                    char b[8];
                    snprintf(b, sizeof(b), "\\u%04x", c);
                    out += b;
                } else {
                    out += static_cast<char>(c);
                }
        }
    }
    out += '"';
}

void newline(std::string& out, int indent, int depth){
    if (indent < 0) return;
    out += '\n';
    out.append(static_cast<size_t>(indent) * depth, ' ');
}

}  // namespace

bool Json::parse(const std::string& text, Json& out, std::string* err){
    // A UTF-8 byte order mark (Windows editors write one) is skipped
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF && static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF){
        return Parser(text.substr(3)).parse(out, err);
    }
    return Parser(text).parse(out, err);
}

std::string Json::dump(int indent) const {
    std::string out;
    dumpTo(out, indent, 0);
    return out;
}

void Json::dumpTo(std::string& out, int indent, int depth) const {
    switch (type_){
        case Type::Null: out += "null"; break;
        case Type::Bool: out += bool_ ? "true" : "false"; break;
        case Type::Number: {
            char b[40];
            if (std::isfinite(num_) && num_ == floor(num_) && fabs(num_) < 1e15){
                snprintf(b, sizeof(b), "%.0f", num_);
            } else if (std::isfinite(num_)){
                snprintf(b, sizeof(b), "%.17g", num_);
                // the shortest text that reads back the same
                for (int prec = 1; prec <= 17; prec++){
                    char t[40];
                    snprintf(t, sizeof(t), "%.*g", prec, num_);
                    if (strtod(t, nullptr) == num_){
                        snprintf(b, sizeof(b), "%s", t);
                        break;
                    }
                }
            } else {
                snprintf(b, sizeof(b), "0");
            }
            out += b;
            break;
        }
        case Type::String: quote(out, str_); break;
        case Type::Array:
            if (items_.empty()){
                out += "[]";
                break;
            }
            out += '[';
            for (size_t i = 0; i < items_.size(); i++){
                if (i) out += ',';
                newline(out, indent, depth + 1);
                items_[i].dumpTo(out, indent, depth + 1);
            }
            newline(out, indent, depth);
            out += ']';
            break;
        case Type::Object:
            if (members_.empty()){
                out += "{}";
                break;
            }
            out += '{';
            for (size_t i = 0; i < members_.size(); i++){
                if (i) out += ',';
                newline(out, indent, depth + 1);
                quote(out, members_[i].first);
                out += indent < 0 ? ":" : ": ";
                members_[i].second.dumpTo(out, indent, depth + 1);
            }
            newline(out, indent, depth);
            out += '}';
            break;
    }
}

}  // namespace eptag
