#include "eptag/base64.h"

namespace eptag {

namespace {
const char kAlphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

int valueOf(char c){
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}
}  // namespace

std::string base64Encode(const uint8_t* d, size_t n){
    std::string out;
    out.reserve((n + 2) / 3 * 4);
    size_t i = 0;
    for (; i + 2 < n; i += 3){
        const uint32_t v = static_cast<uint32_t>(d[i]) << 16 | d[i + 1] << 8 | d[i + 2];
        out += kAlphabet[v >> 18];
        out += kAlphabet[(v >> 12) & 63];
        out += kAlphabet[(v >> 6) & 63];
        out += kAlphabet[v & 63];
    }
    if (i + 1 == n){
        const uint32_t v = static_cast<uint32_t>(d[i]) << 16;
        out += kAlphabet[v >> 18];
        out += kAlphabet[(v >> 12) & 63];
        out += "==";
    } else if (i + 2 == n){
        const uint32_t v = static_cast<uint32_t>(d[i]) << 16 | d[i + 1] << 8;
        out += kAlphabet[v >> 18];
        out += kAlphabet[(v >> 12) & 63];
        out += kAlphabet[(v >> 6) & 63];
        out += '=';
    }
    return out;
}

// As strict as .NET's Convert.FromBase64String, so a design both libraries
// read gets the same bytes: white space ignored, the standard alphabet, whole
// quads, '=' only as the last one or two characters
bool base64Decode(const std::string& text, std::vector<uint8_t>& out){
    out.clear();
    std::string s;
    s.reserve(text.size());
    for (char c : text){
        if (c != ' ' && c != '\n' && c != '\r' && c != '\t') s += c;
    }
    if (s.size() % 4 != 0) return false;
    size_t pad = 0;
    while (pad < 2 && pad < s.size() && s[s.size() - 1 - pad] == '=') pad++;
    out.reserve(s.size() / 4 * 3);
    uint32_t acc = 0;
    int bits = 0;
    for (size_t i = 0; i + pad < s.size(); i++){
        const char c = s[i];
        const int v = valueOf(c);
        if (v < 0){
            out.clear();
            return false;
        }
        acc = (acc << 6) | static_cast<uint32_t>(v);
        bits += 6;
        if (bits >= 8){
            bits -= 8;
            out.push_back(static_cast<uint8_t>(acc >> bits));
        }
    }
    return true;
}

}  // namespace eptag
