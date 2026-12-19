## ADDED Requirements

### Requirement: REQ-SBH-2

The Lua sandbox SHALL open the debug library only when [plugin] lua_debug is true.

#### Scenario: debug off by default

- **WHEN** lua_debug is unset
- **THEN** debug is nil in a plugin

#### Scenario: debug on request

- **WHEN** CPPISEKAI_LUA_DEBUG=1
- **THEN** debug.sethook is callable

### Requirement: REQ-SBH-3

The Lua sandbox SHALL NOT expose dofile, loadfile or io.lines(path); require() SHALL keep working via host.fs.read.

#### Scenario: file loaders absent

- **WHEN** a plugin reads dofile, loadfile and io.lines
- **THEN** each is nil or raises, and require of a plugin lib still succeeds

