# docs/ - index

Status: **current-state, 2026-12-28.** If you are an agent (or human)
catching yourself up on this project: start here, then read
`ARCHITECTURE.md` and `CONVENTIONS.md`. That trio is the whole current
truth; everything else is detail or history.

If you use the plug-in rather than build it, read `USER_GUIDE.md` and stop
there. Everything else in this folder is about the code.

## Current-state docs (describe the tree as it is)

| Doc | What it answers |
|---|---|
| `ARCHITECTURE.md` | How the thing works: layers, the .8bf contract, render/preview/pack data flows, threading, the load-bearing invariants, where each concern lives. |
| `CONVENTIONS.md` | What you must not break: output style, warnings policy, git and changelog discipline, licensing wording, locked GUI decisions, doc rules - and the release process with the honest publication state. |
| `BUILDING.md` | How to build on Windows (shipping) and Linux (validation), what the build embeds and enforces, the warning baseline, known traps. |
| `TESTING.md` | What verifies what: the three Linux gates and every check inside them, the Windows gate, optional probes, which guarantee rests on which test. |
| `PARAMETERS.md` | The parameter contract: one block with four faces, the complete validator code table, the guardrail layers, European number formatting. |
| `USER_GUIDE.md` | The one doc for users rather than developers: what each control does to the picture, a sensible order of work, recipes, and what to check when a render looks wrong. |
| `DEVELOPMENT_PLAN.md` | The live plan, and the only place new work is proposed: what is worth doing next, what is blocked on an input we do not have, what is parked with a reason, what is out. |
| `ABOUT_BOXES.md` | Findings: the plug-in's two About surfaces, why one is invisible in Affinity, how to force it anyway. |

The Vulkan migration, Effects optical research and lens simulation research are
historical records rather than current-state descriptions; they are indexed
below with status banners pointing to the live documents.

`DEVELOPMENT_PLAN.md` is the one exception in this table: maintained like a
current-state doc, dated the same way, but about work that has not happened.

## Historical docs (dated records; bodies never rewritten)

The roadmaps carry a status banner saying what shipped and where current state
lives now; the findings docs carry a dated status header of their own.

| Doc | Record of |
|---|---|
| `ROADMAP.md` | The research report behind the port and the route to v0.1.0, **frozen**: it takes no new work. Its §2.1 (v1 scope) and §5 (the update workflow) stay authorities other docs cite. Moved here from the project root on 2026-12-13. |
| `GUI_ROADMAP.md` | The scroll-flicker fix and the Dear ImGui dialog workstreams (shipped; v0.1.0 polish in §13). |
| `GRAIN_SYSTEM_ROADMAP.md` | Porting the grain surface to the CPU path (shipped). |
| `HALATION_SYSTEM_ROADMAP.md` | Porting halation/scatter (shipped). |
| `PORT_PARITY_ROADMAP.md` | Inventorying the gaps to upstream (largely closed; the genuinely-open items are named in its banner). |
| `EFFECTS_FAMILY_FINDINGS.md` | Historical evidence that the upstream OFX "Effects" family is GPU-only; the mirror target it records. |
| `DIR_COUPLER_EDGE_FINDINGS.md` | How large the DIR coupler edge band really is, and the measurement. |
| `OFX_FEATURES.md` | Extraction of the OFX user-facing parameter surface (reference for what upstream exposes). |
| `VULKAN_GPU_PLAN.md` | The phased Vulkan migration and its dated validation record; current architecture is in `ARCHITECTURE.md`. |
| `EFFECTS_FAMILY_REFERENCES.md` | The Effects family's optical references and implementation decisions; current behaviour is in `USER_GUIDE.md` and `ARCHITECTURE.md`. |
| `LENS_SIMULATION_RESEARCH.md` | The legacy lens research and lenswright integration record; current schema and workflow are in `spektra-core/gpu/data/lens_profiles/README.md`. |

## Suggested reading order

1. This index.
2. `ARCHITECTURE.md` - the mental model.
3. `CONVENTIONS.md` - before changing anything.
4. `BUILDING.md` / `TESTING.md` - when you are about to build or verify.
5. `PARAMETERS.md` - before touching the parameter surface.
6. `DEVELOPMENT_PLAN.md` - when looking for something to work on.
7. Then, as needed: `hosts/ps8bf/README.md` (adapter hub + validation log),
   `hosts/ps8bf/INSTALL.md` (installing on Windows), `CHANGELOG.md` (what
   changed when), `SOURCES.md` (upstreams and pins), `tools/README.md`
   (data machinery), `spektra-core/README.md` (engine layer),
   `THIRD-PARTY-NOTICES.md` (every licence, satisfied where).

## Where the root docs live

- `README.md` (repository root) - the project front page, maintainer-authored:
  what the plug-in is, the GUI screenshot, build requirements, workflow tips
  and the references list. Its images live in `img/readme/`.
- `CHANGELOG.md` - Keep a Changelog history; `SOURCES.md` - upstream provenance
  and pins; `LICENSE` + `THIRD-PARTY-NOTICES.md` - licensing.
- `hosts/ps8bf/INSTALL.md` - the end-user install guide (Affinity Photo,
  `%USERPROFILE%\.affinity\Affinity\3.0\Plugins`).

## House rules for this folder

New findings get their own focused doc (question, answer, evidence,
reproduction recipe - `ABOUT_BOXES.md` is the exemplar) and are
cross-referenced from `hosts/ps8bf/README.md`. A doc that goes stale gets a
status banner; its body is never rewritten. Current-state docs are updated
in place, with a `Status:` line carrying the date they were last checked.
