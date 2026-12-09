## Context
`src/tray.hpp` builds the whole menu from `[tray]` strings and shells nothing user-visible;
`src/dgui/main.cpp` ignored argv and always talked to `http://127.0.0.1:8090`.

## Decisions

### D1: config knob, not a built-in path
The GUI binary is a build artifact with no install step, so its location is a user
preference, exactly like `[tray] icon`. Empty disables the entry, which keeps headless
installs from showing a dead menu item.

### D2: execl, not sh -c
The path is config text; exec'ing it directly avoids shell quoting entirely (the existing
restart entry needs a shell because it runs a command line, this one does not).

### D3: entry skipped, never shown broken
`resolve_dgui` returns "" when the file is missing and logs a warning once at boot; a tray
entry that fails silently on click is worse than no entry.

### D4: argv[1] carries the base URL
The tray knows its own listen port, so it passes `http://127.0.0.1:<port>`; the GUI falls
back to 8090 when started by hand with no argument.
