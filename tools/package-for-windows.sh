#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# package-for-windows.sh — make a clean source bundle for building the .8bf
# on a Windows machine.
#
# The bundle is the tracked tree (`git ls-files`) plus the two pinned upstream
# trees the build reads, flattened to plain files:
#
#   hosts/ps8bf/                 the adapter: src, pi, res, third_party/imgui,
#                                CMakeLists.txt, build.ps1, INSTALL.md, tests
#   spektra-core/                engine + shims + sim_port
#   tools/                       sync_pack.py, merge_bandpass_hanatos2025.py,
#                                gen_assets.py, gen_mallett_basis.py
#   docs/ ROADMAP.md SOURCES.md CHANGELOG.md
#   LICENSE THIRD-PARTY-NOTICES.md
#   spektra-core/third_party/darktable-spektrafilm/
#                                the pristine 0.3.3 pack sync_pack.py copies
#   upstream/spektrafilm-ofx/Resources/data/
#                                the OFX data the build reads: the archived
#                                Hanatos2025 bandpass sync_pack.py merges in,
#                                plus the profiles, filters and luts the
#                                profile-curve generator reads (phase 4)
#   upstream/spektrafilm-ofx/LICENSE.txt
#                                the licence the OFX data comes under
#
# Tracked-only, deliberately: build output, the derived spektra-core/data/pack
# and its stamp, __pycache__ and stray .ppm renders are all untracked, so
# listing the index keeps them out without an exclude list that has to be
# maintained as the tree grows. The derived pack is *not* shipped: build.ps1
# runs tools/sync_pack.py, which re-derives it from the two upstream trees
# above, so a Windows build proves the derivation route works instead of
# trusting a copy of its output.
#
# The two upstream trees are flattened in because they are submodules: a plain
# `git clone` on Windows leaves them empty, and an archive has no notion of
# submodules at all. Copying their tracked contents to the same relative paths
# makes the defaults in tools/sync_pack.py resolve with no flags and no `git
# submodule update` on the Windows side.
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

pack_src="spektra-core/third_party/darktable-spektrafilm"
ofx="upstream/spektrafilm-ofx"
archive="$ofx/Resources/data/profiles/archive"

# Both pack sources must be present and non-empty before bundling. An empty
# submodule would still produce a bundle, and the Windows user would find out
# only at the pack step — after installing a toolchain on the strength of the
# instructions in INSTALL.md.
for tree in "$pack_src/packs" "$archive"; do
  if [ ! -d "$tree" ] || [ -z "$(ls -A "$tree")" ]; then
    echo "error: $tree is missing or empty." >&2
    echo "       initialise the submodules first:  git submodule update --init" >&2
    exit 1
  fi
done

list="$(mktemp)"
trap 'rm -f "$list"' EXIT

# The list is built NUL-separated (git's safe output, so no path can be
# mis-split); it is converted to newline-separated for zip below. The two
# submodule paths are excluded from the superproject listing: `git ls-files`
# reports a gitlink as a plain path, and the archiver would then walk that
# directory recursively — which for `upstream/spektrafilm-ofx` means the whole
# 44 MiB upstream worktree, its own build output included, on top of the files
# listed below.
#
# Tracked files inside each submodule are then listed relative to the
# superproject, which is where the bundle is built; anything untracked in there
# (an upstream's own build output) stays out, and so does a submodule's .git
# gitfile, which would point at a repository the bundle does not carry.
git ls-files -z -- . \
  ":(exclude)spektra-core/third_party/darktable-spektrafilm" \
  ":(exclude)upstream" > "$list"
git -C "$pack_src" ls-files -z | sed -z "s|^|$pack_src/|" >> "$list"
# The OFX data is data we convey, not data we merely read: a bundle that carries
# it ships a part of a GPL-3.0 work, so the licence those files come under
# travels with them rather than being left behind because it sits at the
# upstream root instead of inside the directory we need. The whole data dir is
# bundled because the phase 4 build reads all of it: sync_pack.py merges the
# archived bandpass, and generate_profile_curves.py reads the profiles, filters
# and luts to build the renderer's profile-curve tables at build time.
git -C "$ofx" ls-files -z -- Resources/data LICENSE.txt \
  | sed -z "s|^|$ofx/|" >> "$list"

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
# a file build.ps1 or CMake needs, or one of the pack sources. So check the
# archive's own listing.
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
# than trust it: a bundle carrying a stale build tree or the derived pack would
# be a bundle whose build silently reuses output instead of deriving it.
for pat in '(^|/)build/' '^spektra-core/data/pack/' '__pycache__/' '(^|/)\.git(/|$)' '\.ppm$'; do
  hit="$(grep -E -m1 "$pat" <<<"$files_only" || true)"
  if [ -n "$hit" ]; then
    echo "error: bundle carries generated content matching $pat (e.g. $hit)" >&2
    exit 1
  fi
done

missing=0
for f in hosts/ps8bf/build.ps1 \
         hosts/ps8bf/CMakeLists.txt \
         hosts/ps8bf/third_party/imgui/imgui.cpp \
         hosts/ps8bf/third_party/imgui/LICENSE.txt \
         tools/sync_pack.py \
         tools/merge_bandpass_hanatos2025.py \
         tools/gen_assets.py \
         spektra-core/third_party/darktable/spektra_core.c \
         upstream/spektrafilm-ofx/LICENSE.txt \
         LICENSE \
         THIRD-PARTY-NOTICES.md; do
  grep -qxF "$f" <<<"$files_only" || { echo "  missing from bundle: $f" >&2; missing=1; }
done
for tree in "$pack_src/packs" "$archive" \
            "$ofx/Resources/data/profiles" "$ofx/Resources/data/filters" \
            "$ofx/Resources/data/luts"; do
  [ "$(count_files "$tree")" -gt 0 ] \
    || { echo "  missing from bundle: $tree (0 files)" >&2; missing=1; }
done
# The generator reads the top-level profile JSONs as well as the archive; a
# bundle that carried only the archive would build the pack but not the curves.
top_profiles="$(grep -c "^$ofx/Resources/data/profiles/[^/]*\.json$" <<<"$files_only" || true)"
[ "$top_profiles" -gt 0 ] \
  || { echo "  missing from bundle: top-level OFX profile JSONs (0 files)" >&2; missing=1; }
[ "$missing" -eq 0 ] || { echo "error: bundle incomplete, refusing to publish $out" >&2; exit 1; }

echo "wrote $out"
printf '  files      %s total, of which %s pack source and %s OFX data\n' \
  "$(grep -c . <<<"$files_only")" \
  "$(count_files "$pack_src")" "$(count_files "$ofx/Resources/data")"
printf '  size       %s\n' "$(du -h "$out" | cut -f1)"
echo
echo "copy it to Windows, extract, then:"
echo "    cd hosts\\ps8bf"
echo '    .\build.ps1'
echo "the first build derives spektra-core\\data\\pack from the two bundled"
echo "upstream trees, and stages LICENSE + THIRD-PARTY-NOTICES.md into dist\\."
