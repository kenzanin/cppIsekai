---
name: anam
description: How to use Anam for durable project memory in cppIsekai — which anam/okf tool to call, when to persist, how to update or validate knowledge, and the hygiene rules that already burned this project. Use whenever a durable fact, decision, constraint, domain rule, or knowledge correction appears, and before proposing architecture, new dependencies, or substantial changes.
---

# Anam: durable project memory for cppIsekai

The goal is trustworthy, durable project memory with the fewest tokens and the least chance of polluting source control.

## 1. Source of truth and projections

- The Anam SQLite store is the canonical source of truth (OKF v0.2 concept schema).
- `knowledge/` and `openspec/` are generated projections. Never hand-edit either tree.
- Use the `anam okf_*` / MCP `okf_*` tools for reads and writes; never raw-scan those trees.

## 2. When to use Anam

- Before proposing architecture, new dependencies, or substantial changes: run `anam okf search "<keywords>"` and read the returned hits.
- Before starting unfamiliar work in a subsystem: search for the subsystem or decision id.
- When a durable fact, gotcha, decision, requirement, or correction is learned: persist it in Anam in the same session.
- When requirements or concepts mutate: update the existing concept rather than creating a near-duplicate.

## 3. Write and update rules

- Use `anam okf write` / `anam okf update` with explicit category and type (`Decision`, `Finding`, `Requirement`, etc.).
- Extend an existing concept when revising a decision; never create a near-duplicate concept.
- Pin canonical facts with the pinning option when they should always be injected; pin only the few that always matter.
- Record agent-generated findings with attribution; never forge human verification.

## 4. Completion gate

After decisions, requirements, or mutated concepts:

1. Write or update the relevant Anam knowledge entry.
2. Sync / refresh the generated projections if required by the workflow.
3. Run `anam okf validate` (strict + drift audit) and fix before exit.

## 5. Quick commands / tool calls

### OKF subcommands

- Search: `anam okf search "<keywords>"` (MCP: `okf_search`).
- Read one concept: `anam okf get -id <concept_id>` (MCP: `okf_get`).
- Write: `anam okf write ...` (MCP: `okf_create`).
- Update: `anam okf update ...` (MCP: `okf_update`).
- Validate: `anam okf validate` (strict + drift).
- Audit drift: `anam okf verify`.

### Spec subcommands

- List changes: `anam spec list`.
- Status one change: `anam spec status <change>`.
- Validate specs/changes: `anam spec validate --strict`.
- Project store into `openspec/`: `anam spec project`.
- Draft new change: `anam spec draft`.
- Add task entry: `anam spec task`.
- Archive completed change: `anam spec archive`.

- Write / update: `anam okf write` / `anam okf update`.
- Validate: `anam okf validate`.
- Audit drift: `anam okf verify`.

## 6. Hard rules

- Never hand-edit `knowledge/` or `openspec/`.
- Never scan those trees with shell `ls`, `grep`, `find`, or raw file readers.
- Never answer from live context alone when durable memory is required; search first and quote what came back.
- Never forge human verification; agents declare `generated:` and relay attribution only.

## 7. Tool-call error recovery

- When a tool call fails, capture the exact error before retrying; do not blindly retry the identical call.
- `aft_zoom` uses `target` for the file/URL and `symbols` (string or array) for the symbol lookup; wrong or missing fields cause immediate tool errors.
- Keep `browse` eval expressions small and plain JS; return one `JSON.stringify(...)` result. If the expression errors, simplify it and retry once rather than escalating syntax.
- If a tool error repeats after correcting arguments, fall back to the next-best tool or report the blocker instead of looping.
