#include "files.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>

namespace et {

namespace {

std::string env(const char* name){
    const char* v = getenv(name);
    return v && *v ? std::string(v) : std::string();
}

std::string lower(std::string s){
    for (char& c : s) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    return s;
}

}  // namespace

Paths Paths::fromEnvironment(){
    const std::string home = env("HOME");
    const std::string xdg = env("XDG_CONFIG_HOME");
    Paths p;
    const std::string data = (home.empty() ? std::string("/var/tmp") : home) + "/et01";
    p.designs = data + "/designs";
    p.images = data + "/images";
    // The same folder as eptag::Registry::defaultPath()
    p.config = !xdg.empty() ? xdg + "/et01" : !home.empty() ? home + "/.config/et01" : std::string(".");
    p.registry = p.config + "/tags.conf";
    p.state = p.config + "/et01.conf";
    p.autosave = p.config + "/autosave.eptag";
    return p;
}

Paths Paths::under(const std::string& root){
    Paths p;
    p.designs = root + "/et01/designs";
    p.images = root + "/et01/images";
    p.config = root + "/config/et01";
    p.registry = p.config + "/tags.conf";
    p.state = p.config + "/et01.conf";
    p.autosave = p.config + "/autosave.eptag";
    return p;
}

std::vector<DirEntry> listFiles(const std::string& dir, const std::vector<std::string>& exts){
    std::vector<DirEntry> out;
    DIR* d = opendir(dir.c_str());
    if (!d) return out;
    while (dirent* e = readdir(d)){
        const std::string name = e->d_name;
        if (name.empty() || name[0] == '.') continue;
        const size_t dot = name.rfind('.');
        if (dot == std::string::npos) continue;
        const std::string ext = lower(name.substr(dot + 1));
        if (std::find(exts.begin(), exts.end(), ext) == exts.end()) continue;
        DirEntry f;
        f.name = name;
        f.path = joinPath(dir, name);
        struct stat st;
        if (stat(f.path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) continue;
        f.bytes = static_cast<long long>(st.st_size);
        f.mtime = static_cast<long long>(st.st_mtime);
        out.push_back(f);
    }
    closedir(d);
    std::sort(out.begin(), out.end(), [](const DirEntry& a, const DirEntry& b){
        const std::string la = lower(a.name), lb = lower(b.name);
        return la != lb ? la < lb : a.name < b.name;
    });
    return out;
}

bool mkdirs(const std::string& dir){
    for (size_t i = 1; i <= dir.size(); i++){
        if (i == dir.size() || dir[i] == '/') mkdir(dir.substr(0, i).c_str(), 0755);
    }
    struct stat st;
    return stat(dir.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool removeFile(const std::string& path){
    return unlink(path.c_str()) == 0;
}

bool fileExists(const std::string& path){
    struct stat st;
    return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

std::string baseName(const std::string& path){
    const size_t s = path.rfind('/');
    return s == std::string::npos ? path : path.substr(s + 1);
}

std::string stem(const std::string& name){
    const std::string b = baseName(name);
    const size_t dot = b.rfind('.');
    return dot == std::string::npos || dot == 0 ? b : b.substr(0, dot);
}

std::string joinPath(const std::string& dir, const std::string& name){
    if (dir.empty()) return name;
    return dir.back() == '/' ? dir + name : dir + "/" + name;
}

std::string safeFileName(const std::string& name){
    std::string s;
    for (char c : name){
        const unsigned char u = static_cast<unsigned char>(c);
        s += (isalnum(u) || c == '-' || c == '_' || c == '.' || c == ' ') && u < 128 ? c : '_';
    }
    while (!s.empty() && (s[0] == '.' || s[0] == ' ')) s.erase(0, 1);
    while (!s.empty() && s.back() == ' ') s.pop_back();
    if (s.size() > 60) s.resize(60);
    return s.empty() ? std::string("design") : s;
}

const std::vector<Template>& templates(){
    // build.sh writes templates.inc from templates/*.eptag: {"name", R"eptag(...)eptag"},
    static const std::vector<Template> t = [](){
        std::vector<Template> v = {
#include "templates.inc"
        };
        std::sort(v.begin(), v.end(), [](const Template& a, const Template& b){ return a.name < b.name; });
        return v;
    }();
    return t;
}

// ---------------------------------------------------------------- state file

bool StateFile::load(const std::string& path){
    kv_.clear();
    FILE* f = fopen(path.c_str(), "r");
    if (!f) return false;
    char line[1024];
    while (fgets(line, sizeof(line), f)){
        std::string s = line;
        while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
        if (s.empty() || s[0] == '#') continue;
        const size_t eq = s.find('=');
        if (eq == std::string::npos) continue;
        std::string k = s.substr(0, eq), v = s.substr(eq + 1);
        while (!k.empty() && k.back() == ' ') k.pop_back();
        while (!v.empty() && v[0] == ' ') v.erase(0, 1);
        if (!k.empty()) kv_[k] = v;
    }
    fclose(f);
    return true;
}

bool StateFile::save(const std::string& path) const {
    const size_t slash = path.rfind('/');
    if (slash != std::string::npos) mkdirs(path.substr(0, slash));
    const std::string tmp = path + ".tmp";
    FILE* f = fopen(tmp.c_str(), "w");
    if (!f) return false;
    fputs("# ET-01 E-Paper Tags (et01): the app's state, rewritten by the app\n", f);
    for (const auto& kv : kv_) fprintf(f, "%s = %s\n", kv.first.c_str(), kv.second.c_str());
    const bool ok = fclose(f) == 0;
    return ok && rename(tmp.c_str(), path.c_str()) == 0;
}

std::string StateFile::get(const std::string& key, const std::string& fallback) const {
    const auto it = kv_.find(key);
    return it == kv_.end() ? fallback : it->second;
}

void StateFile::set(const std::string& key, const std::string& value){
    std::string v;
    for (char c : value) v += (c == '\n' || c == '\r') ? ' ' : c;
    kv_[key] = v;
}

void StateFile::erase(const std::string& key){
    kv_.erase(key);
}

}  // namespace et
