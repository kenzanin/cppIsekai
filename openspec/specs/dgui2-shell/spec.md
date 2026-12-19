# dgui2-shell Specification

## Requirements


### Requirement: REQ-DGUI2-1

The desktop shell MUST live under src/dgui2 and build as the opt-in xmake target cppIsekai-dgui2 on the vendored webview backend (WebKitGTK on Linux, WebView2 on Windows), leaving the default headless build unchanged.

#### Scenario: Opt-in target builds

- **WHEN** xmake build cppIsekai-dgui2 runs
- **THEN** the cppIsekai-dgui2 binary exists and xmake -y still builds only the headless targets

#### Scenario: Zero-warning gate

- **WHEN** the target compiles
- **THEN** no new warnings under -Wall -Wextra, including through the vendored webview header

### Requirement: REQ-DGUI2-7

The desktop shell MUST render the daemon's existing htmx UI in a native webview window, navigating to the base URL from argv[1] (default http://127.0.0.1:8090), and MUST report a backend failure on stderr with a nonzero exit instead of crashing.

#### Scenario: Library in a native window

- **WHEN** the daemon is online and the shell starts
- **THEN** the library page renders in the webview window using the daemon's own UI

#### Scenario: Custom base URL

- **WHEN** argv[1] is 127.0.0.1:9090
- **THEN** the shell opens http://127.0.0.1:9090/

#### Scenario: Backend failure

- **WHEN** the webview backend cannot start
- **THEN** the shell writes the error to stderr and exits nonzero