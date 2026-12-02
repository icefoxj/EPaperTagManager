#pragma once

#include <stdint.h>

#include <string>
#include <vector>

namespace eptag {

std::string base64Encode(const uint8_t* data, size_t n);
inline std::string base64Encode(const std::vector<uint8_t>& d){ return base64Encode(d.data(), d.size()); }
// As strict as .NET Convert.FromBase64String: white space skipped, standard
// alphabet, whole quads; false (and out empty) otherwise
bool base64Decode(const std::string& text, std::vector<uint8_t>& out);

}  // namespace eptag
