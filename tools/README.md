# tools/ — repository helpers

The build's data machinery is not here: the profile-curve generator, the
GPU-asset embedder and the stock-list generator live in
`spektra-core/gpu/tools/`, and the build runs them from the vendored data at
build time. What is here are repository-level helpers.

- `fetch-sources.sh` — clone the reference-only upstreams into `upstream/`
  (git-ignored; nothing in the build reads them). They stay unpinned, except
  `spektrafilm-rs`, which `gen_mallett_basis.py --check` compares against so a
  moving default branch cannot fake drift.
- `gen_mallett_basis.py` — emit the Mallett 2019 sRGB reflectance basis as
  `spektra-core/third_party/darktable/spektra_mallett_basis.h` from the Rust
  port's `MALLETT2019_BASIS` (`--check` is a drift guard). That header is no
  longer compiled — the GPU path generates the Mallett basis from the
  colour-science library at build time instead — so this is kept as a
  provenance record pending the deferred decision on the darktable tree.
- `package-for-windows.sh` — bundle the tracked tree (`git ls-files`) for a
  Windows build. The tree is self-contained now: the vendored film data, the
  committed SPIR-V shader modules and the generators are all tracked, so a
  plain clone carries everything the build needs. The script verifies the
  archive it wrote.

## Retired in the restructuring

`sync_pack.py`, `merge_bandpass_hanatos2025.py`, `gen_assets.py`, `refrender/`,
`parity/` and `edge_overshoot.py` were the data-pack derivation and CPU-parity
machinery. The data pack and the CPU render path are retired
(`docs/DEVELOPMENT_PLAN.md` item 16); the GPU assets are now generated from the
vendored data by `spektra-core/gpu/tools/` at build time.