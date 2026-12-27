#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Native-image metadata shared by lens-profile validation and generation.

The plug-in stores this geometry separately from the complete lens-effect
parameter package.  Existing records have no native-image object and retain the
35 mm default.  This module is pure standard library.
"""

from __future__ import annotations

import math
from typing import Any

DEFAULT_FRAME_WIDTH_MM = 36.0
DEFAULT_FRAME_HEIGHT_MM = 24.0
FRAME_MAPPING = "frame"
IMAGE_CIRCLE_MAPPING = "image_circle"
MAPPINGS = {FRAME_MAPPING, IMAGE_CIRCLE_MAPPING}

NATIVE_IMAGE_ON = "lens_native_image_on"
NATIVE_FRAME_WIDTH = "lens_native_frame_width_mm"
NATIVE_FRAME_HEIGHT = "lens_native_frame_height_mm"
NATIVE_IMAGE_CIRCLE = "lens_native_image_circle_radius_mm"
NATIVE_IMAGE_MAPPING = "lens_native_image_mapping"
NATIVE_PRESET_FIELDS = (
    NATIVE_IMAGE_ON,
    NATIVE_FRAME_WIDTH,
    NATIVE_FRAME_HEIGHT,
    NATIVE_IMAGE_CIRCLE,
    NATIVE_IMAGE_MAPPING,
)


def _positive(value: Any) -> bool:
    return (
        not isinstance(value, bool)
        and isinstance(value, (int, float))
        and math.isfinite(value)
        and value > 0
    )


def validate_native_image(value: Any, *, where: str = "native_image") -> list[str]:
    if not isinstance(value, dict):
        return [f"{where}: must be a JSON object"]
    errors: list[str] = []
    mapping = value.get("mapping")
    if not isinstance(mapping, str) or mapping not in MAPPINGS:
        errors.append(f"{where}.mapping: must be 'frame' or 'image_circle'")
    width = value.get("frame_width_mm")
    height = value.get("frame_height_mm")
    aspect = value.get("aspect_ratio")
    for key, item in (
        ("frame_width_mm", width),
        ("frame_height_mm", height),
        ("aspect_ratio", aspect),
    ):
        if not _positive(item):
            errors.append(f"{where}.{key}: must be a finite positive number")
    if (
        _positive(width)
        and _positive(height)
        and _positive(aspect)
        and not math.isclose(aspect, width / height, rel_tol=1e-6, abs_tol=1e-6)
    ):
        errors.append(f"{where}.aspect_ratio: must equal frame width / height")
    circle = value.get("image_circle_radius_mm")
    if circle is not None and not _positive(circle):
        errors.append(f"{where}.image_circle_radius_mm: must be null or a finite positive number")
    if mapping == IMAGE_CIRCLE_MAPPING and not _positive(circle):
        errors.append(f"{where}.image_circle_radius_mm: required for image_circle mapping")
    allowed = {
        "mapping",
        "frame_width_mm",
        "frame_height_mm",
        "aspect_ratio",
        "image_circle_radius_mm",
        "note",
    }
    for key in value:
        if key not in allowed:
            errors.append(f"{where}.{key}: unknown native-image field")
    if "note" in value and (
        not isinstance(value["note"], str) or not value["note"].strip()
    ):
        errors.append(f"{where}.note: must be a non-empty string when present")
    return errors


def native_geometry(value: dict[str, Any]) -> dict[str, float | str | None]:
    errors = validate_native_image(value)
    if errors:
        raise ValueError("invalid native image: " + "; ".join(errors))
    width = float(value["frame_width_mm"])
    height = float(value["frame_height_mm"])
    mapping = str(value["mapping"])
    circle = value.get("image_circle_radius_mm")
    if mapping == IMAGE_CIRCLE_MAPPING:
        radius = float(circle)
        distortion = radius
        diagonal = radius
    else:
        diagonal = math.hypot(width * 0.5, height * 0.5)
        distortion = diagonal
    return {
        "mapping": mapping,
        "frame_width_mm": width,
        "frame_height_mm": height,
        "aspect_ratio": width / height,
        "image_circle_radius_mm": None if circle is None else float(circle),
        "frame_long_half_mm": max(width, height) * 0.5,
        "frame_diagonal_mm": math.hypot(width * 0.5, height * 0.5),
        "distortion_normalisation_mm": distortion,
        "vignette_diagonal_mm": diagonal,
        "radial_domain_mm": diagonal,
    }


def native_preset_parameters(value: dict[str, Any]) -> dict[str, int | float]:
    geometry = native_geometry(value)
    circle = geometry["image_circle_radius_mm"]
    return {
        NATIVE_IMAGE_ON: 1,
        NATIVE_FRAME_WIDTH: geometry["frame_width_mm"],
        NATIVE_FRAME_HEIGHT: geometry["frame_height_mm"],
        NATIVE_IMAGE_CIRCLE: 0.0 if circle is None else circle,
        NATIVE_IMAGE_MAPPING: 1 if geometry["mapping"] == IMAGE_CIRCLE_MAPPING else 0,
    }


def default_native_preset_parameters() -> dict[str, int | float]:
    return {
        NATIVE_IMAGE_ON: 0,
        NATIVE_FRAME_WIDTH: DEFAULT_FRAME_WIDTH_MM,
        NATIVE_FRAME_HEIGHT: DEFAULT_FRAME_HEIGHT_MM,
        NATIVE_IMAGE_CIRCLE: 0.0,
        NATIVE_IMAGE_MAPPING: 0,
    }


def profile_native_image(
    record: dict[str, Any], variant_profile: dict[str, Any] | None = None
) -> dict[str, Any] | None:
    """Resolve variant metadata, then an optional family-level default."""
    if variant_profile is not None and "native_image" in variant_profile:
        return variant_profile["native_image"]
    return record.get("native_image")
