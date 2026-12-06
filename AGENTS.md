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

<!-- BEGIN KNOWLEDGE STORE (anam) -->
## 1. Behavioral Invariants & Constraints (RFC 2119)
- MUST run `anam okf search "keywords"` (or MCP `okf_search` via `anam mcp`) before proposing architecture, new dependencies, or substantial changes.
- The SQLite store is the single source of truth; `knowledge/` and `openspec/` are regenerated projections. NEVER hand-edit files under either tree.
- NEVER scan `knowledge/` via `list_dir`, `grep_search`, `find`, or raw file readers; read via `anam okf get -id ID` and `anam okf search`.
- NEVER answer "I don't remember", "that wasn't in the context", or "not found" from the live window alone: the window is compacted, the archive is not. Search first (`okf_search` / `memory_search` for knowledge, `ctx_search` where the harness exposes it) and quote what came back.
- Lookup order: `okf_search` / `memory_search` first, then `archive_search` (exact-word FTS over the full history; sort=oldest, since, until answer when/first questions). A result ending `anam-hint: search-miss` means: try `archive_search`, then record durable findings with `okf_write`.
- NEVER forge human verification: `verified:` entries are recorded only by a human via `anam okf verify -id ID -by <actor>`; agents declare `generated:` (automatic) and relay an attribution only when the human states it.
- LANGUAGE: every work product (code, comments, commit messages, docs, spec text, knowledge bodies) is written in English. Mixing Indonesian with English is allowed ONLY in direct chat with the human, never in a committed artifact.

## 2. Guard Clauses & Scope Governance
- ON edit(@path/):
    IF first_visit(@path/) => anam okf search(for_path=@path/)
    IF governance == "hold" => STOP("Subsystem frozen by governance. Request explicit human confirmation.")
    IF governance == "constraint" => MUST adhere to all listed invariants
    IF governance == "context" => proceed with awareness
- ON user_query(architecture | requirements | conventions | domain_facts):
    anam okf search(query=keywords) => evaluate summary description
    IF relevant => anam okf get -id <concept_id> ONLY on demand
    IF updating_existing_concept => anam okf write -id <same-id> (same id = new revision, never a new id)
- ON canonical_fact (invariant | convention | current project state | hard-won gotcha):
    anam okf write -id <slug> ... -pinned => the fact is injected into every session instead of depending on search rank
    pinned facts are injected whole, so pin the few that always matter and let the rest come from search
    governance authoring: `anam okf write -id <slug> ... -governance hold|constraint|context -governs <path-or-dir/>,...`; optional `-occurred YYYY-MM-DD` dates the event, not the write
- ON project_without_git():
    IF about_to_do_work => EXPLAIN(to_human: the spec/okf trail, archive history and diffs only survive as commits, so without a repo the record is unverifiable and un-revertable) THEN ASK(explicit permission to `git init`) => WAIT for the answer
    NEVER run `git init` unprompted, and never call the work traceable while the project has no repo

## 3. Completion Pipeline (Sequential Assertion Gates)
1. IF decisions_made => MUST `anam okf write -id <slug> -type Decision -category decisions -status stable|draft -title ... -description ...` (revision trail is automatic)
   - `anam spec archive` already writes `decisions-<change>` automatically; write okf facts only for findings outside specs
2. IF requirements_discovered => MUST `anam okf write -id <existing-id> ...` (update = new revision)
3. IF concepts_mutated => projection is derived, not authored: `anam okf export -dir <backup-dir>` is an optional review/backup snapshot; spec trees regenerate via `anam spec project`
4. ASSERT(`anam okf validate` == gate_passed:true, errors:0 [, warnings:0]); drift audit => `anam okf verify`
5. spec work => `anam spec draft` / `anam spec task` / `anam spec archive` (DB-canonical, strict-lint gated, openspec/ re-projected); never author spec files by hand
   - test first: `anam spec task <name> <n> -done` refuses when source files changed with no test change, so write or update a test (or `-force` for a deliberate exception); `anam spec archive` refuses while any task is not done (or `-force`) so a change cannot be skipped past its gate
6. spec lifecycle is reversible but CLI-only: `anam spec rm|retire|unarchive` require `-confirm`, and `-dry-run` previews impact without mutating; `anam spec draft --schema` prints the draft contract (`scenario.name`, never `title`) and `anam spec validate -from draft.json` rejects unknown keys before storage
7. okf identity => `anam okf list` / `okf get` print id, scope, kind, path - pass that id back unchanged, never guess a type prefix; agents cannot delete facts (`okf rm` does not exist) - soft-delete is the human/CLI `anam memory retire -id ID`, reversible
8. dreamer dedupe retires duplicate facts every pass (cap `ANAM_DREAMER_DEDUPE`, default 5); when a fact is gone, re-resolve its canonical survivor instead of recreating it
9. `anam okf write` returns the written identity; a moved or renamed project dir must be resolved with an explicit `anam project adopt <key>` (or `ANAM_PROJECT_ID`) - never let a stale key orphan the memory store
10. SPEC DISCIPLINE: a behaviour change touching more than one source file or any public interface (CLI flag, route, config key, schema, exported API) MUST have an open spec change covering it before the first edit; never draft a spec only after the code to document it; when a small tweak grows into such a change, stop, draft the spec (`anam spec new` / `anam spec draft`), then continue and mark tasks with `anam spec task <name> <n> -done` as they finish; exempt typo, comment, formatting, dependency bump, revert, and a single-file bug fix with a test.
11. CLOSING RULE: finishing work with an open spec change that has unchecked tasks MUST either mark them (tests present) or record the reason with `anam okf write`; a compound task that can never be fully done is a lint smell - split it into one task per deliverable.

## 4. Commit Gate (TDD)
- ON commit(before): IF source, lua, or config changed => add or update a test FIRST (red then green), run the suite, and require it green; docs-only changes skip the test but still require a same-turn test result when the previous commit touched code.
- A commit that changes behavior without a test change MUST be flagged with a `ponytail:` ceiling comment and recorded as a deliberate exception; never claim done from an untested tree.
<!-- END KNOWLEDGE STORE (anam) -->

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
