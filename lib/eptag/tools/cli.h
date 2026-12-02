#pragma once

// The eptag command line (docs/library.md): list tags, render and send
// designs, pictures, text cards and the test pattern. cliMain() is what the
// standalone eptag binary runs; the CardputerZero app calls it too when it is
// started with a command, so one binary is both the app and the tool.
//
//   eptag list [--seconds N]
//   eptag send --tag NAME (--design FILE [--set KEY=VALUE]... | --image FILE [--dither]
//              | --text "L1|!L2" | --test) [--preview OUT.png] [--no-send] [--simulate] [--verbose]
//   eptag render ...      the same as send --no-send (with --preview)
//   eptag tags            the registry (tags.conf) and its path

namespace eptag {

int cliMain(int argc, char** argv);

}  // namespace eptag
