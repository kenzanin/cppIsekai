# Tasks

- [ ] 1.1 config: add [server] bind knob (default 127.0.0.1) + test
- [ ] 1.2 http: apply bindaddr before app.run + test of the resolved value
- [ ] 1.3 config: add [plugin] lua_debug knob (default false) + test
- [ ] 1.4 lua: open debug library only when lua_debug is true + test that debug.sethook is absent by default
- [ ] 1.5 lua: remove dofile, loadfile and io.lines(path) from the sandbox + test
- [ ] 1.6 docs: refresh --dump-config template and project notes
