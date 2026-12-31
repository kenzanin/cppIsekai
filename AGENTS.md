# AGENTS.md - DMAA Protocol v0.1 - Instructions for AI Agents in `cppIsekai`

> Powered by [anam](https://github.com/kenzanin/kit) -- the project knowledge & memory daemon. The SQLite store is canonical (OKF v0.2 concept schema); `knowledge/` and `openspec/` are generated projections.

Welcome to the **cppIsekai** repository. Define domain-specific behavioral rules in Agent Action Grammar (AAG); all knowledge and spec state lives in anam:

## 0. Project & Domain Codex (Customize for your domain: Research, Enterprise, Engineering, Creative)
- TONE: style == direct_concise, zero_pleasantries
- LANGUAGE: lang == en_US UNLESS channel == user_chat
- FORMAT: diagrams => ASSERT(syntax == mermaid, ELSE=STOP("All diagrams MUST use Mermaid syntax; ASCII/text art prohibited."))
- GOAL: maintain(high_factual_integrity, domain_conventions)
- CODEGRAPH: MUST keep the index fresh -- run `codebase-memory-mcp/index_repository` after structural code changes; MUST explore unfamiliar code via `codebase-memory-mcp/search_code` BEFORE editing it.
- MEMORY: significant findings/gotchas/decisions => MUST persist via `anam okf write` per section 3 Completion Pipeline

<!-- BEGIN KNOWLEDGE STORE (anam-v2) -->
## Project memory

This project uses Anam, a memory that outlives sessions. The MCP tools have the same names as the commands: `okf_search` is `anam-v2 okf search`.

- Search before a design, a new dependency or a larger change: `okf_search`, then `archive_search` for older conversations. Never say "I do not remember" before that.
- A question that needs reading many files: `library_search` first, then `library_ask`. It takes minutes, so go on with other work and read the answer later with `library_get`.
- Before a decision about an approach, a library or an algorithm: `oracle_search` first, then `oracle_ask`. Describe the problem and our solution in the question, without secrets. It takes minutes, so go on with other work and read the answer later with `oracle_get`.
- Save decisions, requirements and hard-won findings with `okf_write`. The same id makes a new revision.
- Never edit or scan `knowledge/`; it is written from the store. Never record a check of a person with `okf verify`.
- Never run `anam-v2 archive delete` unless the user asked for that delete.
- Specs: this project works with openspec. A change of behaviour starts with a spec and `spec_submit`, not with code.
- The user approves a spec. Ask in the chat, and wait for the answer.
- A small change needs no spec, only a failing test first: write the test, run `anam-v2 test -why "the reason in one line"`, change the code, run it again. Commit the file that it writes in `anam-tdd/` with the code, and never write one yourself.
- While an approved spec is open, add `-no-spec` to `anam-v2 test` for a change that does not belong to it.
- Commit only when the tests pass.

More, when you need it:

- `anam-v2 guide`: all rules for facts, search and governance
- `anam-v2 plugin show openspec`: how to write and finish a spec
- `anam-v2 spec list` and `anam-v2 docs list`: what waits, and the next task
<!-- END KNOWLEDGE STORE (anam-v2) -->

---

## Project

cppIsekai — local-first C++23 manga viewer daemon (Linux, Arch). Crow master + crow+htmx templates, sqlite_orm store, plugin-per-site runtime (Lua via sol2 first; quickjs-ng planned as the second runtime per `decisions/deps-and-plugins`). Entry point: `src/main.cpp` — `build/cppIsekai` boots the daemon. Config surface is the registry in `src/config/` (CLI11 flags + `CPPISEKAI_*` env + ini layers; `--config` required, `--dump-config`, `POST /config`). Plugin ABI is JSON-text-in/out with a single host wrap point (`src/http/http.cpp`); host tools are `http.fetch`, `storage.*`, `log.*`.

## Commands

```bash
xmake -y                            # configure + build (xrepo packages auto-install; zero-warning gate -Wall -Wextra)
xmake test                          # full suite (doctest); artifacts land in tmp/tests
xmake test <target>                 # single target, e.g. xmake test test_store
xmake doc                           # clang-doc docs for src/ -> docs/api/{html,md} (gitignored; XMAKE_DOC_FORMAT=md for markdown)
xmake js                            # minify+brotli static/*.js + compile Tailwind CSS -> static/app.css{.br}
xmake pack-assets                   # pack templates/ static/ icon/ -> assets.zip for [assets] path (in-memory root)
./run-cppIsekai.sh                   # run (bare boot refuses with usage; --help exit 0)
./scripts/install-desktop.sh         # install .desktop launcher with this repo's absolute paths
```

Spec store (DB-canonical; `openspec/` is a generated projection — never hand-edit):
```bash
anam spec list                          # active changes
anam spec status <change>              # state of one change
anam spec validate --strict            # gate: specs + changes lint
anam spec project                      # re-project openspec/ from the store
```

## Architecture

- `src/config/` — registry-backed config core (header-only): 10 knobs {CLI flag (kebab + `--port` legacy alias), `CPPISEKAI_*` env, ini section/key, default, doc comment}. Precedence: default < ini < env < explicit flag. `--dump-config` renders the template; SimpleIni merges save comments in-place. All ini kno knowledge lives here (AGENTS: no config logic outside this dir).
- `src/store/` — sqlite_orm, ONE connection, `data/library.db`; plugin threads never touch sqlite directly (storage.* gate). Skip flags live as `host/skip/<id>` keys in `plugin_state`.
- `src/plugin/` — workbook ABI: JSON-text data contract; single wrap point `call_cached` for stale-serve (`cached:true`); host-wide CURLOPT_PROXY via `plugin::applyProxy`; Lua runtime via sol2 (plugins under `plugins_dev/lua/<site>/`; shared read-only plugin libs via `require` at `plugins_dev/lib/` -> `data/plugins_lib`).
- `src/cache/` — disk LRU (per cache_max_mb; evict whole-file on insert overflow) + layout v2 per-plugin tree: `<plugin>/covers/<slug>.<ext>` + `<plugin>/<slug>/chNNN/pNNN.<ext>` (zero-pad order = reading order), `api/<sha>.json` (stale), `img/<sha>` fallback; boot scan = recursive whole-root walk; purge-once gate by `.cache-v2` stamp; slug helper `src/cache/slug.hpp` (fs-safe lowercase, last-8 manga-id suffix on collision).
- `src/http/` — Crow routes; template rendering under `templates/`; image cache route `GET /cache/img`; `POST /config` merge-save; CBZ export route under `cache-layout` (GET `/export/cbz?plugin=&slug=`); stale layer wraps `call_cached`.
- `src/reader/` — window math (pure fn, 10-page sliding window, skip-aware + worker `src/reader/worker.hpp`), in-memory position state, idle worker writes structured pages via `cache::ensure(rel_path=...)`.
- `openspec/` — spec-driven workflow; `specs/` holds main specs per capability; changes go under `changes/<name>/` and archive to `changes/archive/YYYY-MM-DD-<name>/`.

## Conventions

- C++23, `-Wall -Wextra` clean — no new warnings on build; doctest for tests; one test target per module (`tests/test_<module>.cpp`); fixtures under `tests/fixtures/`.
- Header-only modules preferred (config core, slug, reader worker, stale layer); crown facades after source-split-clangdoc: `src/http/{http,http_pages,http_api}.cpp`, `src/plugin/{plugin.cpp,http_client.cpp,lua/,wasm/,js/}`, `src/store/store.cpp`, `src/cache/cache.cpp` -- split units stay <=~200 code-loc (plugin core + http_api documented exceptions, large functions whole); doc-comments are clang-doc (`/** \brief */`) on public decls, why-notes stay `//`.
- All internationalizable content is en_US in code/identifiers; user_chat language = Indonesian (casual).
- Generated files (docs, knowledge, openspec artifacts, reports, briefs): English only — Indonesian appears in user chat, never in committed files.
- Commit subjects: short, lowercase imperative (e.g., `cache: slug pragma header-only (title->folder, collision id suffix) + tests`).
- Branch per change named after change id (e.g., `cli-config`, `cache-layout`, `image-cache`); merge to main with `--no-ff` after review.
- OpenSpec planning artifacts are captured in the change dir per spec-driven schema: `proposal.md`, `design.md` (name decisions D1..Dn), `specs/<capability>/spec.md` (ADDED/MODIFIED/REMOVED delta style), `tasks.md` (checkboxes).
- `.superpowers/sdd/` workspace files: ENGLISH, re-erased after merge (see `R5` prior session).
- Per-skill rule: do NOT copy `<context>`/`<rules>` blocks into artifacts; do NOT reuse artifact-guidance text as file body.
- Worktree hygiene: keep main clean; branch in-flight change; unrelated residue in tree stays uncommitted (restore, don't commit sideways).
- libzippp/CBZ: vendor under `third_party/libzippp`, minizip is a build-level FALLBACK only (see decisions/deps-and-plugins + cache-layout design D6).

## Notes

- MCP tools used in-session: `codebase-memory-mcp` (`index_repository` after structural code changes; `search_code` before editing unfamiliar code) and `anam mcp` (`memory_search`/`memory_get`/`memory_write`, `okf_*`, `spec_*` — authoring only through the tools, never by editing the projections).
- .cache/clangd/ index + build/ artifacts are local only; never commit them (gitignore'd).
