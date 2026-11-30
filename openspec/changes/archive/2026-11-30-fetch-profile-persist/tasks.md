# Tasks

- [x] 1.1 Enumerate exact tls_client key set from src/fetch/tlsclient/main.go (what is forwarded to tls-client v1.18.1) and freeze the schema in design.md
- [x] 1.2 Parse fetch keys in src/plugin/plugin_load_scan.cpp: read main.json keys + merge config.json overrides at load; invalid values warn + ignore
- [x] 1.3 Define effective-config merge in src/fetch (plugin pin + call opts + host ini); no ABI change
- [x] 1.4 Apply defaults in tls-client backend (fetch_tlsclient.cpp) and UA/profile in curl-impersonate path
- [x] 1.5 Docs: document keys in openspec/specs + example plugin snippet
- [x] 1.6 Tests: precedence matrix + invalid-value tolerance; xmake -y && xmake test green
