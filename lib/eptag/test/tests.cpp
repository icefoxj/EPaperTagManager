// Runs every TEST (or those whose name contains argv[1]). Built by build.sh:
//
//   lib/eptag/build.sh            host tests (g++), eptag for the host and arm64
//   lib/eptag/build.sh --mingw    the portable core and its tests with MinGW

#include <string.h>

#include "check.h"

int main(int argc, char** argv){
    const char* filter = argc > 1 ? argv[1] : nullptr;
    int run = 0;
    for (const check::Test& t : check::registry()){
        if (filter && !strstr(t.name, filter)) continue;
        const int before = check::failures();
        printf("%s\n", t.name);
        fflush(stdout);
        t.fn();
        if (check::failures() != before) printf("  -> FAILED\n");
        run++;
    }
    printf("\n%d tests, %d checks, %d failures\n", run, check::checks(), check::failures());
    return check::failures() ? 1 : 0;
}
