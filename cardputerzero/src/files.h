#pragma once

// Where et01 keeps things, the folder listings of the FILES screen, the
// built-in templates (compiled in from templates/*.eptag, so the app stays
// one file) and the small state file (last design, last send per tag).
//
//   ~/et01/designs/*.eptag                  designs (Tag Studio's format, docs/design.md §5)
//   ~/et01/images/*.png|jpg|jpeg|bmp|gif    pictures to import
//   ~/.config/et01/tags.conf                the tag registry (shared with eptag, §7)
//   ~/.config/et01/et01.conf                the app's state (this file's StateFile)
//   ~/.config/et01/autosave.eptag           the design being edited, kept across runs

#include <stdint.h>

#include <map>
#include <string>
#include <vector>

namespace et {

struct Paths {
    std::string designs;
    std::string images;
    std::string config;     // the folder of tags.conf
    std::string registry;   // tags.conf
    std::string state;      // et01.conf
    std::string autosave;

    // $HOME and $XDG_CONFIG_HOME as eptag::Registry::defaultPath() reads them
    static Paths fromEnvironment();
    // Everything under one folder (tests, previews)
    static Paths under(const std::string& root);
};

struct DirEntry {
    std::string name;       // file name
    std::string path;
    long long   bytes = 0;
    long long   mtime = 0;  // seconds since 1970
};

// Regular files whose extension (case ignored) is one of exts, sorted by name
std::vector<DirEntry> listFiles(const std::string& dir, const std::vector<std::string>& exts);
bool mkdirs(const std::string& dir);
bool removeFile(const std::string& path);
bool fileExists(const std::string& path);
std::string baseName(const std::string& path);         // "a/b/c.eptag" -> "c.eptag"
std::string stem(const std::string& name);              // "c.eptag" -> "c"
std::string joinPath(const std::string& dir, const std::string& name);
// A name for a file: letters, digits, '-', '_', '.' and spaces kept, the
// rest '_'; no leading dot; at most 60 characters; "design" when empty
std::string safeFileName(const std::string& name);

struct Template {
    std::string name;       // "status"
    std::string json;
};
// templates/*.eptag as compiled in (build/templates.inc), sorted by name
const std::vector<Template>& templates();

// key = value lines, '#' comments; written whole on save
class StateFile {
public:
    bool load(const std::string& path);
    bool save(const std::string& path) const;
    std::string get(const std::string& key, const std::string& fallback = "") const;
    void set(const std::string& key, const std::string& value);
    void erase(const std::string& key);

private:
    std::map<std::string, std::string> kv_;
};

}  // namespace et
