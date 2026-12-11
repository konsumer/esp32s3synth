// A console on the screen board's USB-C (where its logs go), for people and tools alike (fw/tools/devtool.py, an
// LLM agent): a command in, a line at a time; its answer out, each line starting "=", ending "=OK" or "=ERR why".
// The logs go on between them (a line never starts "="), so a tool takes the "=" lines and leaves the rest.
//
//   help                      what there is (the app's commands too)
//   screenshot                the screen: "=SHOT w h", then its pixels (RGB565, run-length, base64; see devtool.py)
//   log <tag|*> <level>       a log level: none, error, warn, info, debug, verbose
//   heap, version, reboot
//
// The app adds its own with devtools_cmd. Drop this component (and those lines) to leave it all out.
#pragma once

#include <stdint.h>

// A command: argv[0] its name. Returns NULL (it worked) or why it didn't. Run from the console's task.
typedef const char* (*devtools_fn_t)(int argc, char** argv);

// Starts the console (its task). Commands can be added before or after.
void devtools_start(void);
// Adds a command: args (for help, e.g. "x y") and what it does.
void devtools_cmd(const char* name, const char* args, const char* help, devtools_fn_t fn);
// A line of a command's answer.
void devtools_printf(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
// What screenshot sends: the app's screen, as it draws it (w x h RGB565 pixels, row by row).
void devtools_screen(const uint16_t* px, int w, int h);
