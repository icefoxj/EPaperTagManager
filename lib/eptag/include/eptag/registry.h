#pragma once

// Which type (and overrides) each tag has, by its advertised name: the tags
// do not advertise their type (docs/design.md §7). On Linux the file is
// $XDG_CONFIG_HOME/et01/tags.conf, an INI file:
//
//   [NEMR92943940]
//   type = 0033
//   description = Tag A, 2.9" BWR
//   ; mirror = auto | on | off   resolution = 128x296   shift = 0   invert = off
//   ; address = FF:FF:92:94:39:40   address_type = random | public

#include <stdint.h>

#include <string>
#include <vector>

#include "profile.h"

namespace eptag {

enum class Tri : uint8_t { Auto, On, Off };

struct TagEntry {
    std::string name;
    std::string description;
    std::string type;           // hex type code ("0033"); empty = unknown
    Tri         mirror = Tri::Auto;
    std::string resolution;     // scan canvas "128x296"; empty = from the type
    int         shift = 0;      // rows, + down
    bool        invert = false; // turn the drawing 180 degrees
    std::string address;        // empty = from the name (NEMR...)
    std::string addressType;    // "public" (default) or "random"

    // The type's profile with this tag's overrides applied
    bool profile(Profile& out, std::string* origin = nullptr, std::string* err = nullptr) const;
    // The address and its type (random unless "public" is written)
    bool resolveAddress(uint64_t& address, bool& random) const;
};

class Registry {
public:
    // The two tags confirmed on 2026-12-02
    static Registry defaults();
    // $XDG_CONFIG_HOME/et01/tags.conf, else $HOME/.config/et01/tags.conf, else "tags.conf"
    static std::string defaultPath();
    // Loads path; when the file is missing and createIfMissing, writes the
    // defaults there (and returns them)
    static bool loadFile(const std::string& path, Registry& out, bool createIfMissing, std::string* err = nullptr);
    static Registry loadDefault();   // defaultPath(), created when missing; defaults on any error

    bool        parse(const std::string& text, std::string* err = nullptr);
    std::string write() const;
    bool        saveFile(const std::string& path, std::string* err = nullptr) const;

    const TagEntry* find(const std::string& name) const;   // case-insensitive
    const TagEntry* findByAddress(uint64_t address) const;
    TagEntry&       upsert(const std::string& name);
    bool            remove(const std::string& name);

    std::vector<TagEntry> tags;
};

// Creates the directories of a file path (mkdir -p of its parent); false on failure
bool makeParentDirs(const std::string& filePath);

}  // namespace eptag
