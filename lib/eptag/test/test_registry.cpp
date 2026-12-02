// tags.conf: defaults, reading and writing, the overrides, addresses, errors.

#include <stdio.h>

#include "check.h"
#include "eptag/eptag.h"

using namespace eptag;

TEST(registry_defaults){
    const Registry r = Registry::defaults();
    CHECK(r.tags.size() == 2);
    const TagEntry* a = r.find("nemr92943940");   // case-insensitive
    CHECK(a && a->type == "0033" && a->description == "Tag A, 2.9\" BWR");
    const TagEntry* b = r.find("NEMR92129491");
    CHECK(b && b->type == "410B");
    Profile p;
    CHECK(b->profile(p));
    CHECK(p.width == 250 && p.height == 128 && p.visibleHeight == 122);
    uint64_t addr = 0;
    bool random = true;
    CHECK(a->resolveAddress(addr, random) && !random);   // public by default (the tags report LE public)
    CHECK(formatAddress(addr) == "FF:FF:92:94:39:40");
    CHECK(r.findByAddress(addr) == a);
}

TEST(registry_parse_write_round_trip){
    const char* text =
        "# comment\n"
        "; also a comment\n"
        "[NEMR92943940]\n"
        "type = 0033\n"
        "description = Tag A, 2.9\" BWR\n"
        "\n"
        "[Shelf 3]\n"
        "TYPE=410B\n"
        "mirror = off\n"
        "resolution = 128x250\n"
        "shift = -2\n"
        "invert = on\n"
        "address = 11:22:33:44:55:66\n"
        "address_type = random\n"
        "future_key = kept out quietly\n";
    Registry r;
    std::string err;
    CHECK(r.parse(text, &err));
    CHECK(r.tags.size() == 2);
    const TagEntry* s = r.find("shelf 3");
    CHECK(s && s->mirror == Tri::Off && s->shift == -2 && s->invert && s->addressType == "random");
    uint64_t addr = 0;
    bool random = false;
    CHECK(s->resolveAddress(addr, random) && random && addr == 0x112233445566ULL);
    Profile p;
    std::string origin;
    CHECK(s->profile(p, &origin, &err));
    CHECK(!p.mirrorX);                                // the override
    Registry back;
    CHECK(back.parse(r.write(), &err));
    CHECK(back.write() == r.write());
    CHECK(back.find("Shelf 3")->shift == -2);
    CHECK(back.remove("SHELF 3") && back.tags.size() == 1 && !back.remove("nothing"));
    back.upsert("NEW").type = "0033";
    CHECK(back.find("new") && back.tags.size() == 2);
}

TEST(registry_errors){
    Registry r;
    std::string err;
    CHECK(!r.parse("type = 0033\n", &err));              // before any section
    CHECK(err.find("line 1") != std::string::npos);
    CHECK(!r.parse("[A]\nnot a pair\n", &err));
    CHECK(err.find("line 2") != std::string::npos);
    CHECK(!r.parse("[A]\nmirror = maybe\n", &err));
    CHECK(!r.parse("[A]\nshift = 2x\n", &err));
    CHECK(!r.parse("[]\n", &err));

    TagEntry t;
    t.name = "X";
    Profile p;
    CHECK(!t.profile(p, nullptr, &err));                  // no type
    t.type = "zz";
    CHECK(!t.profile(p, nullptr, &err));
    t.type = "0033";
    t.resolution = "big";
    CHECK(!t.profile(p, nullptr, &err));
    uint64_t a = 0;
    bool random = true;
    CHECK(!t.resolveAddress(a, random));                  // no NEMR name, no address
}

TEST(registry_file_created_when_missing){
    const std::string dir = "eptag-test-registry";
    const std::string path = dir + "/sub/tags.conf";
    remove(path.c_str());
    Registry r;
    std::string err;
    CHECK(Registry::loadFile(path, r, true, &err));
    CHECK(r.tags.size() == 2);
    Registry again;
    CHECK(Registry::loadFile(path, again, false, &err));
    CHECK(again.write() == Registry::defaults().write());
    remove(path.c_str());
    Registry none;
    CHECK(!Registry::loadFile(path, none, false, &err));
}
