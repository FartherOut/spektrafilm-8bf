#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# package-for-windows.sh — make a clean source bundle for building the .8bf
# on a Windows machine.
#
# The bundle is the tracked tree (`git ls-files`) plus every lens profile JSON
# in spektra-core/gpu/data/lens_profiles/. Those profiles are intentionally
# ignored and may be untracked, but the Windows build reads them, so they are
# included explicitly. The rest of the tree is self-contained: the film/paper
# profiles, optical filters and spectral LUT are vendored under
# spektra-core/gpu/data/spektrafilm/, the Arctic2026 and Athanor2027 reflectance
# LUTs are under spektra-core/gpu/data/, and the committed SPIR-V shader modules
# are under spektra-core/gpu/resources/.
# The two data submodules this script once flattened in are gone (the
# restructuring, docs/DEVELOPMENT_PLAN.md item 16), so there is nothing to
# flatten or initialise. The explicit lens-profile addition below is the only
# working-tree-only input in the bundle.
#
#   hosts/ps8bf/                 the adapter: src, pi, res, tools, third_party/
#                                imgui, CMakeLists.txt, build.ps1, INSTALL.md,
#                                tests
#   spektra-core/                engine + shims + sim_port + gpu (vendored data,
#                                GLSL shaders, committed resources, generators)
#   tools/                       fetch-sources.sh, package-for-windows.sh
#   docs/ (incl. ROADMAP.md) SOURCES.md CHANGELOG.md
#   LICENSE THIRD-PARTY-NOTICES.md
#
# The vendored data's provenance and licence are documented in
# spektra-core/gpu/data/spektrafilm/README.md and THIRD-PARTY-NOTICES.md, both
# of which are in the bundle alongside the project's own LICENSE.
#
# The lens profiles are the deliberate exception to tracked-only. Build output,
# the generated GPU assets (the .f32 LUTs and profile-curve tables, written under
# hosts/ps8bf/build/), __pycache__ and stray .ppm renders remain untracked and
# are excluded without a maintained exclude list. The generated assets are *not*
# shipped: build.ps1 regenerates them from the vendored data at configure time,
# so a Windows build proves the generation route works instead of trusting a copy
# of its output.
#
# Usage:
#   tools/package-for-windows.sh [output.zip]
# Default output: ./sf-win-src.zip
set -euo pipefail

repo="$(cd "$(dirname "$0")/.." && pwd)"
out="${1:-$repo/sf-win-src.zip}"

cd "$repo"

# zip (Info-ZIP) writes the bundle and zipinfo lists it back for the check at
# the end; the two ship together. Fail early if either is missing.
for tool in zip zipinfo; do
  command -v "$tool" >/dev/null 2>&1 || {
    echo "error: $tool not found; install the Info-ZIP zip package." >&2
    exit 1
  }
done

list="$(mktemp)"
trap 'rm -f "$list"' EXIT

# The list is built NUL-separated (git's safe output, so no path can be
# mis-split); it is converted to newline-separated for zip below. Add the
# ignored lens JSONs explicitly: git ls-files alone would omit the untracked
# profiles that the Windows build needs. Sorting makes the tracked and explicit
# entries unique without changing any file contents.
git ls-files -z > "$list"
find spektra-core/gpu/data/lens_profiles -maxdepth 1 -type f -name '*.json' -print0 >> "$list"
sort -zu "$list" -o "$list"

# zip reads the names one per line from stdin (-@), so the NUL-separated list
# is converted; no path in this tree contains a newline, so the conversion is
# safe. zip follows symlinks by default (it would take `zip -y` to store them
# as links), so the bundle carries a real file rather than a link Windows
# cannot follow — the tree has none today, and this keeps it that way if one is
# ever introduced.
#
# A fresh archive every time: zip adds to an existing file rather than replacing
# it, so a stale bundle, or one still carrying files the tree has since dropped
# (the retired D3D11 stack, say), would otherwise survive into the new one.
rm -f "$out"
tr '\0' '\n' < "$list" | zip -q "$out" -@

# --- verify the artifact, not the intent ------------------------------------
# A bundle that extracts to a tree which cannot build is worse than no bundle,
# and the two ways it breaks are invisible until a rebuild on the other machine:
# a file build.ps1 or CMake needs, or one of the vendored data trees. So check
# the archive's own listing.
have="$(zipinfo -1 "$out")"
files_only="$(grep -v '/$' <<<"$have")"
count_files() { grep -c "^$1/" <<<"$files_only" || true; }

# zip exits 0 and silently drops a name that matches no file (tar failed
# instead), so assert the archive carries every listed path: a tracked file
# missing from the working tree would otherwise vanish from the bundle without
# a word. The list has unique paths and so does the archive, and the archive
# only ever holds listed paths, so equal counts mean equal sets.
listed="$(tr '\0' '\n' < "$list" | grep -c .)"
if [ "$(grep -c . <<<"$files_only")" -ne "$listed" ]; then
  echo "error: bundle carries $(grep -c . <<<"$files_only") of $listed listed files; a name matched no file" >&2
  exit 1
fi

# Every path once. An accidental duplicate is not merely larger: the last copy
# wins on extraction, so a stale tree earlier in the archive could silently
# shadow the one that was meant to be shipped.
dupes="$(sort <<<"$files_only" | uniq -d)"
if [ -n "$dupes" ]; then
  echo "error: bundle lists the same path more than once:" >&2
  head -5 <<<"$dupes" | sed 's/^/  /' >&2
  exit 1
fi

# Nothing generated. Tracked-only is what guarantees this, so assert it rather
# than trust it: a bundle carrying a stale build tree or generated assets would
# be a bundle whose build silently reuses output instead of deriving it.
for pat in '(^|/)build/' '__pycache__/' '(^|/)\.git(/|$)' '\.ppm$'; do
  hit="$(grep -E -m1 "$pat" <<<"$files_only" || true)"
  if [ -n "$hit" ]; then
    echo "error: bundle carries generated content matching $pat (e.g. $hit)" >&2
    exit 1
  fi
done

missing=0
for f in hosts/ps8bf/build.ps1 \
         hosts/ps8bf/CMakeLists.txt \
         hosts/ps8bf/tools/gen_pipl.py \
         hosts/ps8bf/third_party/imgui/imgui.cpp \
         hosts/ps8bf/third_party/imgui/LICENSE.txt \
         spektra-core/gpu/tools/generate_profile_curves.py \
         spektra-core/gpu/tools/gen_stock_lists.py \
         spektra-core/gpu/tools/gen_ofx_stock_order.py \
         spektra-core/gpu/tools/data_stock_lists.py \
         spektra-core/gpu/tools/ofx_stock_lists.py \
         spektra-core/gpu/tools/gen_gpu_assets.py \
         spektra-core/gpu/resources/SpektraOutputGamutCompression.f32 \
         LICENSE \
         THIRD-PARTY-NOTICES.md; do
  grep -qxF "$f" <<<"$files_only" || { echo "  missing from bundle: $f" >&2; missing=1; }
done
# The build reads the vendored spektrafilm data (profiles, filters, spectral
# LUT), the Arctic2026 and Athanor2027 reflectance LUTs, and the committed SPIR-V shader modules
# it embeds. A bundle missing any of these cannot build.
for tree in spektra-core/gpu/data/spektrafilm/profiles \
            spektra-core/gpu/data/spektrafilm/profiles/archive \
            spektra-core/gpu/data/spektrafilm/filters \
            spektra-core/gpu/data/spektrafilm/luts \
            spektra-core/gpu/data/arctic2026beta04 \
            spektra-core/gpu/data/athanor2027 \
            spektra-core/gpu/data/lens_profiles \
            spektra-core/gpu/resources/shaders; do
  [ "$(count_files "$tree")" -gt 0 ] \
    || { echo "  missing from bundle: $tree (0 files)" >&2; missing=1; }
done
# The generator reads the top-level profile JSONs as well as the archive; a
# bundle that carried only the archive would build the curves but not the
# profiles.
top_profiles="$(grep -c "^spektra-core/gpu/data/spektrafilm/profiles/[^/]*\.json$" <<<"$files_only" || true)"
[ "$top_profiles" -gt 0 ] \
  || { echo "  missing from bundle: top-level spektrafilm profile JSONs (0 files)" >&2; missing=1; }
# The lens directory is ignored and may contain untracked files. Compare the
# archive with the working directory so every one of those JSONs is shipped.
lens_profiles="$(find spektra-core/gpu/data/lens_profiles -maxdepth 1 -type f -name '*.json' | wc -l)"
archive_lens_profiles="$(grep -c '^spektra-core/gpu/data/lens_profiles/[^/]*\.json$' <<<"$files_only" || true)"
if [ "$lens_profiles" -eq 0 ] || [ "$archive_lens_profiles" -ne "$lens_profiles" ]; then
  echo "  lens profile mismatch: working tree $lens_profiles, archive $archive_lens_profiles" >&2
  missing=1
fi
[ "$missing" -eq 0 ] || { echo "error: bundle incomplete, refusing to publish $out" >&2; exit 1; }

echo "wrote $out"
printf '  files      %s total, of which %s vendored GPU data and %s embedded shaders\n' \
  "$(grep -c . <<<"$files_only")" \
  "$(count_files spektra-core/gpu/data)" "$(count_files spektra-core/gpu/resources/shaders)"
printf '  lenses     %s profile JSONs included (tracked and untracked)\n' "$archive_lens_profiles"
printf '  size       %s\n' "$(du -h "$out" | cut -f1)"
echo
echo "copy it to Windows, extract, then:"
echo "    cd hosts\\ps8bf"
echo '    .\build.ps1'
echo "the first build generates the profile-curve tables and the spectra LUTs"
echo "from the bundled spektra-core\\gpu\\data tree, and stages LICENSE +"
echo "THIRD-PARTY-NOTICES.md into dist\\."
