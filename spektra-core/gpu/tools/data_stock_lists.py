#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# data_stock_lists.py — the build's single source of truth for the film and
# paper stock sets. Our own module, with no upstream derivation: the stock set
# is the vendored profiles directory itself. Every build tool that needs the
# lists derives them from scan() here, so the host dropdowns (gen_stock_lists),
# the renderer's profile tables (generate_profile_curves) and the parameter
# bridge's order header (gen_ofx_stock_order) can never drift apart. Adding a
# profile JSON under data/spektrafilm/profiles is picked up by every artefact
# at the next build; there is no list anywhere to edit.
#
# Classification mirrors the host's: a profile whose info.stage contains
# "print" is a paper, anything else a film. Lists are sorted alphabetically by
# stem, the order the GUI has always shown.
#
# The two default stocks are inherited from the OFX build; ofx_stock_lists.py
# (the legacy hardcoded order) stays in the tree as provenance only, and
# nothing in the build imports it any more.
#
# Pure standard library.

from __future__ import annotations

import json
from pathlib import Path

DEFAULT_FILM_STOCK = "kodak_portra_400"
DEFAULT_PAPER_STOCK = "kodak_portra_endura"


def pretty_label(stem: str) -> str:
    """Fallback display name for a profile that ships no info.name:
    'kodak_portra_160' -> 'Kodak Portra 160'."""
    return " ".join(w[:1].upper() + w[1:] for w in stem.split("_") if w)


def _info(profile_path: Path) -> dict:
    with open(profile_path, encoding="utf-8") as handle:
        return (json.load(handle) or {}).get("info") or {}


def scan_detailed(profiles_dir: str | Path) -> tuple[list[tuple[str, str]], list[tuple[str, str]]]:
    """Returns (films, papers): lists of (stem, display_label), each sorted
    alphabetically by stem. The label is the profile's own info.name when
    present, so the host UI shows a human name rather than the on-disk stem.
    A malformed profile fails the build loudly rather than silently dropping a
    stock."""
    films: list[tuple[str, str]] = []
    papers: list[tuple[str, str]] = []
    for path in sorted(Path(profiles_dir).glob("*.json")):
        info = _info(path)
        # "use" is still/cine; the stage field distinguishes film from paper.
        stage = str(info.get("stage") or "").lower()
        stem = path.stem
        label = str(info.get("name") or "").strip() or pretty_label(stem)
        (papers if "print" in stage else films).append((stem, label))
    if not films or not papers:
        raise SystemExit(
            f"data_stock_lists: expected both films and papers under "
            f"{profiles_dir}, found {len(films)} films and {len(papers)} papers"
        )
    return films, papers


def scan(profiles_dir: str | Path) -> tuple[list[str], list[str]]:
    """Returns (films, papers): the stems of the profile JSONs under
    profiles_dir, sorted alphabetically and split by info.stage."""
    films, papers = scan_detailed(profiles_dir)
    return [stem for stem, _ in films], [stem for stem, _ in papers]


def default_film_index(films: list[str]) -> int:
    return _index(films, DEFAULT_FILM_STOCK)


def default_paper_index(papers: list[str]) -> int:
    return _index(papers, DEFAULT_PAPER_STOCK)


def _index(stocks: list[str], stock: str) -> int:
    try:
        return stocks.index(stock)
    except ValueError:
        raise SystemExit(
            f"data_stock_lists: the default stock '{stock}' has no profile in "
            "the scanned directory; the build cannot resolve its default index"
        ) from None