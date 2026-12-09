## ADDED Requirements

### Requirement: REQ-CLI-CONFIG-5

The registry SHALL expose `[tray] dgui_path` (desktop-UI binary; empty = no menu entry; relative paths resolve against the process cwd) and `[tray] dgui_label` (menu entry text), layered, dumped and saveable like every other knob. The tray SHALL add a menu entry that execs that binary with the daemon base URL `http://127.0.0.1:<port>` as its first argument, and SHALL omit the entry when the path is empty or does not exist, logging one warning.

#### Scenario: entry launches the desktop UI against this daemon

- **WHEN** `[tray] dgui_path` points at an existing executable and the user clicks the label
- **THEN** the binary runs detached with `http://127.0.0.1:<server.port>` as argv[1]

#### Scenario: missing binary hides the entry

- **WHEN** `dgui_path` is empty or names a file that is not there
- **THEN** the menu shows no desktop-UI entry and boot logs one warning, with every other entry unchanged

#### Scenario: knobs follow the normal layers

- **WHEN** `dgui_path` is set in the ini and `CPPISEKAI_TRAY_DGUI_PATH` overrides it
- **THEN** the env value wins, and `--dump-config` lists both knobs under `[tray]`

