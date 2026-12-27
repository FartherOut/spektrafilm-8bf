#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Validation for the lenswright profiles consumed by the plug-in build.

The plug-in deliberately has no runtime JSON dependency.  This module is the
build-time contract shared by the generator and its tests.  It accepts the
lenswright ``lenswright-profile`` version 1 record directly, including its
complete per-aperture parameter packages, and ``lenswright-family`` version 1
records containing discrete focal-length variants.  The film-gate keys are part
of the upstream package, but are camera-body controls and are not applied by the
plug-in's lens-profile selector.

Pure standard library.
"""

from __future__ import annotations

import json
import math
import re
from pathlib import Path
from typing import Any

from native_image import validate_native_image

PROFILE_SCHEMA = "lenswright-profile"
PROFILE_VERSION = 1
FAMILY_SCHEMA = "lenswright-family"
FAMILY_VERSION = 1
ID_PATTERN = re.compile(r"^[a-z0-9_]+$")

# (minimum, maximum); None means that the plug-in validator has no bound.
# Keep this in the same order as lenswright.plugin.LENS_DEFAULTS.  The order is
# also the generated C++ structure's field order.
FIELD_RANGES: dict[str, tuple[float | None, float | None]] = {
    "film_gate_on": (0, 1),
    "film_gate_ratio": (0, 9),
    "film_gate_orientation": (0, 1),
    "film_gate_corner_radius": (0, 1),
    "film_gate_softness": (0, 1),
    "film_gate_padding": (0, 0.95),
    "film_gate_black_outside": (0, 1),
    "film_gate_affect_distortion": (0, 1),
    "film_gate_affect_vignette": (0, 1),
    "film_gate_affect_bokeh": (0, 1),
    "film_gate_affect_coma": (0, 1),
    "vignette_on": (0, 1),
    "vignette_amount": (0, 1),
    "vignette_roundness": (0, 1),
    "vignette_midpoint": (0, 1),
    "vignette_softness": (0, 1),
    "vignette_fstop": (0, None),
    "vignette_focal_length": (0, None),
    "vignette_mechanical": (0, 1),
    "vignette_cat_eye": (0, 1),
    "vignette_edge_darkening": (0, 1),
    "distortion_on": (0, 1),
    "distortion_k1": (-10, 10),
    "distortion_k2": (-10, 10),
    "distortion_k3": (-10, 10),
    "distortion_cx": (-1, 1),
    "distortion_cy": (-1, 1),
    "distortion_squeeze": (0.001, 100),
    "distortion_twist": (-360, 360),
    "distortion_scale_x": (0.01, 100),
    "distortion_scale_y": (0.01, 100),
    "distortion_ax": (-10, 10),
    "distortion_ay": (-10, 10),
    "bokeh_on": (0, 1),
    "bokeh_radius": (0, 2400),
    "bokeh_field_power": (0, 4),
    "bokeh_blades": (0, 20),
    "bokeh_curvature": (0, 1),
    "bokeh_rotation": (-360, 360),
    "bokeh_cat_eye": (0, 1),
    "bokeh_rim_bias": (0, 1),
    "bokeh_highlight_response": (0, 1),
    "bokeh_obstruction": (0, 1),
    "bokeh_softness": (0, 1),
    "chromatic_aberration_on": (0, 1),
    "chromatic_aberration_lateral_amount_r": (-0.1, 0.1),
    "chromatic_aberration_lateral_amount_b": (-0.1, 0.1),
    "chromatic_aberration_edge_bias": (0.5, 4),
    "chromatic_aberration_tangential": (-0.01, 0.01),
    "chromatic_aberration_axial_amount": (0, 1),
    "chromatic_aberration_axial_radius": (0, 1200),
    "chromatic_aberration_axial_field_power": (0, 4),
    "chromatic_aberration_purple_fringe": (0, 1),
    "chromatic_aberration_colour_blur": (0, 1),
    "chromatic_aberration_mix": (0, 1),
    "coma_on": (0, 1),
    "coma_amount": (0, 1),
    "coma_field_power": (0, 4),
    "coma_onset": (0, 1),
    "coma_orientation": (-180, 180),
    "coma_tangential_spread": (0, 2),
    "coma_rgb_scale": (-1, 1),
    "coma_shared_pupil": (0, 1),
    "coma_radius": (0, 1200),
    "coma_mix": (0, 1),
    "swirl_on": (0, 1),
    "swirl_strength": (-180, 180),
    "astig_strength": (0, 1),
}

INTEGER_FIELDS = {
    "film_gate_on",
    "film_gate_ratio",
    "film_gate_orientation",
    "film_gate_black_outside",
    "film_gate_affect_distortion",
    "film_gate_affect_vignette",
    "film_gate_affect_bokeh",
    "film_gate_affect_coma",
    "vignette_on",
    "distortion_on",
    "bokeh_on",
    "bokeh_blades",
    "chromatic_aberration_on",
    "coma_on",
    "coma_shared_pupil",
    "swirl_on",
}

# Camera-body film-gate fields are accepted for lenswright compatibility but
# intentionally omitted from the generated lens-value structure and apply
# function.  Everything else in LENS_DEFAULTS is a lens-effect field.
LENS_FIELDS = tuple(key for key in FIELD_RANGES if not key.startswith("film_gate_"))


def validate_parameters(parameters: Any, *, where: str = "parameters") -> list[str]:
    """Return all errors in one complete lenswright parameter package."""
    if not isinstance(parameters, dict):
        return [f"{where}: must be a JSON object"]
    errors: list[str] = []
    for key in FIELD_RANGES:
        if key not in parameters:
            errors.append(f"{where}.{key}: required lens field is missing")
    for key, value in parameters.items():
        if key not in FIELD_RANGES:
            errors.append(f"{where}.{key}: unknown lens field")
            continue
        if (
            isinstance(value, bool)
            or not isinstance(value, (int, float))
            or not math.isfinite(value)
        ):
            errors.append(f"{where}.{key}: must be a finite number")
            continue
        if key in INTEGER_FIELDS and not isinstance(value, int):
            errors.append(f"{where}.{key}: must be an integer")
        low, high = FIELD_RANGES[key]
        if low is not None and value < low:
            errors.append(f"{where}.{key}: below minimum {low}")
        if high is not None and value > high:
            errors.append(f"{where}.{key}: above maximum {high}")
    return errors


def _validate_sources(sources: Any, where: str) -> list[str]:
    if not isinstance(sources, list) or not sources:
        return [f"{where}: must be a non-empty list"]
    errors: list[str] = []
    for index, source in enumerate(sources):
        source_where = f"{where}[{index}]"
        if not isinstance(source, dict):
            errors.append(f"{source_where}: must be an object")
            continue
        for key in ("document", "publisher", "filename"):
            if not isinstance(source.get(key), str) or not source[key].strip():
                errors.append(f"{source_where}.{key}: must be a non-empty string")
        for key in source:
            normalized = key.lower()
            if (
                "path" in normalized
                or "directory" in normalized
                or normalized in {"dir", "source_dir"}
            ):
                errors.append(
                    f"{source_where}.{key}: local paths are not allowed; use filename"
                )
        filename = source.get("filename")
        if isinstance(filename, str) and (
            filename in {".", ".."} or "/" in filename or "\\" in filename
        ):
            errors.append(
                f"{source_where}.filename: must be a PDF basename, not a path"
            )
        pages = source.get("pages")
        if not isinstance(pages, list) or not pages:
            errors.append(f"{source_where}.pages: must be a non-empty list of 1-based pages")
        else:
            for page_index, page in enumerate(pages):
                if isinstance(page, bool) or not isinstance(page, int) or page < 1:
                    errors.append(
                        f"{source_where}.pages[{page_index}]: must be a positive integer"
                    )
    return errors


def validate_profile(record: Any, *, where: str = "profile") -> list[str]:
    """Validate the lenswright fields needed by the plug-in generator.

    Raw charts and fit residuals are intentionally not interpreted here.  The
    profile's own lenswright validator remains responsible for those records;
    this build-time contract checks the identity, provenance and complete
    aperture packages that are compiled into the plug-in.
    """
    if not isinstance(record, dict):
        return [f"{where}: must be a JSON object"]
    errors: list[str] = []
    if record.get("schema") != PROFILE_SCHEMA:
        errors.append(f"{where}.schema: must be {PROFILE_SCHEMA!r}")
    if record.get("version") != PROFILE_VERSION:
        errors.append(f"{where}.version: must be {PROFILE_VERSION}")
    lens_id = record.get("id")
    if not isinstance(lens_id, str) or not ID_PATTERN.fullmatch(lens_id):
        errors.append(f"{where}.id: must be a non-empty lowercase slug ([a-z0-9_]+)")
    if not isinstance(record.get("name"), str) or not record["name"].strip():
        errors.append(f"{where}.name: must be a non-empty string")
    if "manufacturer" in record and (
        not isinstance(record["manufacturer"], str) or not record["manufacturer"].strip()
    ):
        errors.append(f"{where}.manufacturer: must be a non-empty string")
    # Descriptive metadata is retained in the source JSON but is not interpreted
    # by the plug-in generator or its rendering tables.
    errors.extend(_validate_sources(record.get("sources"), f"{where}.sources"))
    if "native_image" in record:
        errors.extend(
            validate_native_image(record["native_image"], where=f"{where}.native_image")
        )

    apertures = record.get("apertures")
    if not isinstance(apertures, dict) or not apertures:
        errors.append(f"{where}.apertures: must be a non-empty object")
        return errors
    seen_apertures: dict[float, Any] = {}
    for aperture, entry in apertures.items():
        aperture_where = f"{where}.apertures.{aperture}"
        if isinstance(aperture, bool):
            errors.append(f"{aperture_where}: aperture key must be numeric, not boolean")
            continue
        try:
            value = float(aperture)
        except (TypeError, ValueError):
            errors.append(f"{aperture_where}: aperture key must be numeric")
            continue
        if not math.isfinite(value) or value <= 0:
            errors.append(f"{aperture_where}: aperture must be finite and positive")
            continue
        if value in seen_apertures:
            errors.append(
                f"{aperture_where}: duplicates aperture key {seen_apertures[value]!r}"
            )
        else:
            seen_apertures[value] = aperture
        if not isinstance(entry, dict):
            errors.append(f"{aperture_where}: must be an object")
            continue
        errors.extend(
            validate_parameters(
                entry.get("parameters"), where=f"{aperture_where}.parameters"
            )
        )
    return errors


def validate_family_profile(record: Any, *, where: str = "family") -> list[str]:
    """Validate a family and each complete version 1 variant profile."""
    if not isinstance(record, dict):
        return [f"{where}: must be a JSON object"]
    errors: list[str] = []
    if record.get("schema") != FAMILY_SCHEMA:
        errors.append(f"{where}.schema: must be {FAMILY_SCHEMA!r}")
    if record.get("version") != FAMILY_VERSION:
        errors.append(f"{where}.version: must be {FAMILY_VERSION}")
    lens_id = record.get("id")
    if not isinstance(lens_id, str) or not ID_PATTERN.fullmatch(lens_id):
        errors.append(f"{where}.id: must be a non-empty lowercase slug ([a-z0-9_]+)")
    if not isinstance(record.get("name"), str) or not record["name"].strip():
        errors.append(f"{where}.name: must be a non-empty string")
    manufacturer = record.get("manufacturer")
    if not isinstance(manufacturer, str) or not manufacturer.strip():
        errors.append(f"{where}.manufacturer: must be a non-empty string")
    if "native_image" in record:
        errors.extend(
            validate_native_image(record["native_image"], where=f"{where}.native_image")
        )

    variants = record.get("variants")
    if not isinstance(variants, list) or not variants:
        errors.append(f"{where}.variants: must be a non-empty list")
        return errors

    seen_focal_lengths: dict[float, int] = {}
    for index, variant in enumerate(variants):
        variant_where = f"{where}.variants[{index}]"
        if not isinstance(variant, dict):
            errors.append(f"{variant_where}: must be a JSON object")
            continue
        focal_length = variant.get("focal_length_mm")
        if (
            isinstance(focal_length, bool)
            or not isinstance(focal_length, (int, float))
            or not math.isfinite(focal_length)
            or focal_length <= 0
        ):
            errors.append(f"{variant_where}.focal_length_mm: must be a finite positive number")
        else:
            value = float(focal_length)
            if value in seen_focal_lengths:
                errors.append(
                    f"{variant_where}.focal_length_mm: duplicates focal length "
                    f"of variant {seen_focal_lengths[value]}"
                )
            else:
                seen_focal_lengths[value] = index
        nested = variant.get("profile")
        if not isinstance(nested, dict):
            errors.append(f"{variant_where}.profile: must be a JSON object")
        else:
            errors.extend(
                validate_profile(nested, where=f"{variant_where}.profile")
            )
    return errors


def validate_record(record: Any, *, where: str = "profile") -> list[str]:
    """Validate either a single lens profile or a discrete focal-length family."""
    if isinstance(record, dict) and record.get("schema") == FAMILY_SCHEMA:
        return validate_family_profile(record, where=where)
    return validate_profile(record, where=where)


def profile_manufacturer(record: dict[str, Any]) -> str:
    """Return explicit menu metadata, with a safe fallback for old records."""
    if record.get("schema") == FAMILY_SCHEMA:
        return record["manufacturer"].strip()
    manufacturer = record.get("manufacturer")
    if isinstance(manufacturer, str) and manufacturer.strip():
        return manufacturer.strip()
    return "Other"


def profile_variants(
    record: dict[str, Any],
) -> list[tuple[float | None, dict[str, Any]]]:
    """Return numeric focal variants, or one legacy variant with no focal key."""
    if record.get("schema") == FAMILY_SCHEMA:
        variants = [
            (float(variant["focal_length_mm"]), variant["profile"])
            for variant in record["variants"]
        ]
        variants.sort(key=lambda item: item[0])
        return variants
    return [(None, record)]


def _object_without_duplicate_keys(pairs: list[tuple[str, Any]]) -> dict[str, Any]:
    result: dict[str, Any] = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f"duplicate JSON key {key!r}")
        result[key] = value
    return result


def load_profile(path: str | Path) -> dict[str, Any]:
    """Load one JSON object, rejecting duplicate keys instead of overwriting them."""
    profile_path = Path(path)
    try:
        with profile_path.open(encoding="utf-8") as handle:
            value = json.load(handle, object_pairs_hook=_object_without_duplicate_keys)
    except (OSError, ValueError, TypeError) as exc:
        raise ValueError(f"{profile_path}: {exc}") from exc
    if not isinstance(value, dict):
        raise TypeError(f"{profile_path}: expected a JSON object")
    return value


def scan_profiles(data_dir: str | Path) -> list[tuple[Path, dict[str, Any]]]:
    """Return validated ``(path, record)`` pairs sorted by lens id.

    A malformed profile or family fails the build loudly.  Record ids must be
    unique across the directory.  Numerically duplicate aperture keys and family
    focal lengths are rejected by the validators.
    """
    directory = Path(data_dir)
    if not directory.is_dir():
        raise ValueError(f"lens profile directory does not exist: {directory}")
    profiles: list[tuple[Path, dict[str, Any]]] = []
    seen_ids: dict[str, Path] = {}
    for path in sorted(directory.glob("*.json")):
        record = load_profile(path)
        errors = validate_record(record, where=str(path))
        if errors:
            raise ValueError("\n".join(errors))
        lens_id = record["id"]
        if lens_id in seen_ids:
            raise ValueError(
                f"{path}: duplicate lens id {lens_id!r}; already used by {seen_ids[lens_id]}"
            )
        seen_ids[lens_id] = path
        profiles.append((path, record))
    profiles.sort(key=lambda item: item[1]["id"])
    return profiles


def aperture_items(record: dict[str, Any]) -> list[tuple[float, str, dict[str, Any]]]:
    """Return validated aperture records in numeric, deterministic order."""
    items = [
        (float(aperture), aperture, entry)
        for aperture, entry in record["apertures"].items()
    ]
    items.sort(key=lambda item: item[0])
    return items
