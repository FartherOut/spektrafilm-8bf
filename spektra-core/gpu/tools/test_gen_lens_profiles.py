#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Standard-library tests for the lenswright plug-in profile generator."""

from __future__ import annotations

import copy
import json
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))

import data_lens_profiles as data
import gen_lens_profiles as generator


def neutral_parameters() -> dict[str, int | float]:
    """Make a complete, valid package without depending on lenswright."""
    result: dict[str, int | float] = {}
    for key, (low, _high) in data.FIELD_RANGES.items():
        if key in data.INTEGER_FIELDS:
            result[key] = int(low) if low is not None and low > 0 else 0
        else:
            result[key] = float(low) if low is not None and low > 0 else 0.0
    return result


def make_profile(lens_id: str = "test_lens") -> dict:
    parameters = neutral_parameters()
    return {
        "schema": "lenswright-profile",
        "version": 1,
        "id": lens_id,
        "name": lens_id.replace("_", " ").title(),
        "sources": [
            {
                "document": "Synthetic test datasheet",
                "publisher": "Test publisher",
                "filename": "synthetic-test-datasheet.pdf",
                "pages": [1],
            }
        ],
        "apertures": {
            "5.6": {"parameters": copy.deepcopy(parameters)},
            "2.0": {"parameters": copy.deepcopy(parameters)},
            "2.8": {"parameters": copy.deepcopy(parameters)},
        },
    }


def make_family(family_id: str = "test_family") -> dict:
    first = make_profile("test_210")
    first["name"] = "Test 210"
    second = make_profile("test_240")
    second["name"] = "Test 240"
    return {
        "schema": "lenswright-family",
        "version": 1,
        "id": family_id,
        "name": "Test Family",
        "manufacturer": "Test Manufacturer",
        "variants": [
            {"focal_length_mm": 240, "profile": second},
            {"focal_length_mm": 210, "profile": first},
        ],
    }


def write_profile(directory: Path, record: dict, filename: str | None = None) -> Path:
    path = directory / (filename or f"{record['id']}.json")
    path.write_text(json.dumps(record), encoding="utf-8")
    return path


class LensProfileGeneratorTests(unittest.TestCase):
    def test_single_profile_has_only_the_measured_stops(self) -> None:
        record = make_profile()
        self.assertEqual(
            [item[0] for item in data.aperture_items(record)], [2.0, 2.8, 5.6]
        )
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            data_dir = root / "data"
            data_dir.mkdir()
            path = write_profile(data_dir, record)
            output = root / "lens_profiles_generated.h"
            generator.emit(output, data_dir)
            generated = output.read_text(encoding="utf-8")
        self.assertIn("#define SF_LENSWRIGHT_PROFILE_COUNT 1", generated)
        self.assertIn('"f/2"', generated)
        self.assertIn('"f/2.8"', generated)
        self.assertIn('"f/5.6"', generated)
        self.assertNotIn('"f/8"', generated)
        self.assertNotIn("b->film_gate_on", generated)
        self.assertEqual(path.stem, record["id"])
        self.assertNotIn("path", record["sources"][0])

    def test_local_source_paths_are_rejected(self) -> None:
        record = make_profile()
        source = record["sources"][0]
        source["path"] = "private/datasheet.pdf"
        errors = data.validate_profile(record)
        self.assertTrue(any("local paths are not allowed" in error for error in errors))
        del source["path"]

        source["filename"] = "private/datasheet.pdf"
        errors = data.validate_profile(record)
        self.assertTrue(any("PDF basename" in error for error in errors))

        source["filename"] = "synthetic-test-datasheet.pdf"
        source["local_path"] = "private/datasheet.pdf"
        errors = data.validate_profile(record)
        self.assertTrue(any("local_path" in error for error in errors))

    def test_generation_is_sorted_and_deterministic(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            data_dir = root / "data"
            data_dir.mkdir()
            write_profile(data_dir, make_profile("z_lens"), "z_lens.json")
            write_profile(data_dir, make_profile("a_lens"), "a_lens.json")
            first = root / "first.h"
            second = root / "second.h"
            generator.emit(first, data_dir)
            generator.emit(second, data_dir)
            self.assertEqual(first.read_bytes(), second.read_bytes())
            generated = first.read_text(encoding="utf-8")
            self.assertLess(generated.index('"A Lens"'), generated.index('"Z Lens"'))
            self.assertLess(generated.index('"f/2"'), generated.index('"f/2.8"'))
            self.assertLess(generated.index('"f/2.8"'), generated.index('"f/5.6"'))

    def test_duplicate_lens_ids_are_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            data_dir = Path(temporary)
            write_profile(data_dir, make_profile("same_lens"), "first.json")
            write_profile(data_dir, make_profile("same_lens"), "second.json")
            with self.assertRaisesRegex(ValueError, "duplicate lens id"):
                data.scan_profiles(data_dir)

    def test_numerically_duplicate_apertures_are_rejected(self) -> None:
        record = make_profile()
        record["apertures"]["2"] = copy.deepcopy(record["apertures"]["2.0"])
        errors = data.validate_profile(record)
        self.assertTrue(any("duplicates aperture key" in error for error in errors))

    def test_missing_unknown_and_invalid_parameters_are_rejected(self) -> None:
        record = make_profile()
        parameters = record["apertures"]["2.0"]["parameters"]
        del parameters["vignette_amount"]
        parameters["not_a_plugin_field"] = 1
        parameters["distortion_k1"] = 11
        parameters["bokeh_on"] = True
        parameters["swirl_strength"] = float("nan")
        errors = data.validate_profile(record)
        joined = "\n".join(errors)
        self.assertIn("vignette_amount: required lens field is missing", joined)
        self.assertIn("not_a_plugin_field: unknown lens field", joined)
        self.assertIn("distortion_k1: above maximum", joined)
        self.assertIn("bokeh_on: must be a finite number", joined)
        self.assertIn("swirl_strength: must be a finite number", joined)

    def test_duplicate_json_keys_are_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            path = Path(temporary) / "duplicate.json"
            path.write_text('{"schema":"one","schema":"two"}', encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "duplicate JSON key"):
                data.load_profile(path)

    def test_family_generation_emits_sorted_focal_variants(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            data_dir = root / "data"
            data_dir.mkdir()
            write_profile(data_dir, make_family())
            output = root / "family.h"
            self.assertEqual(generator.emit(output, data_dir), 1)
            generated = output.read_text(encoding="utf-8")
        self.assertIn("#define SF_LENSWRIGHT_PROFILE_COUNT 1", generated)
        self.assertIn('"Test Manufacturer"', generated)
        self.assertLess(generated.index('"210 mm"'), generated.index('"240 mm"'))
        self.assertIn("SF_LENSWRIGHT_VARIANTS_0[]", generated)
        self.assertIn("SF_LENSWRIGHT_FOCAL_LABELS_0[]", generated)

    def test_family_rejects_duplicate_focal_lengths(self) -> None:
        family = make_family()
        family["variants"][1]["focal_length_mm"] = 240
        errors = data.validate_record(family)
        self.assertTrue(any("duplicates focal length" in error for error in errors))

    def test_family_validates_nested_profile_parameters(self) -> None:
        family = make_family()
        parameters = family["variants"][0]["profile"]["apertures"]["2.0"]["parameters"]
        del parameters["vignette_amount"]
        parameters["not_a_plugin_field"] = 1
        errors = data.validate_record(family)
        joined = "\n".join(errors)
        self.assertIn("variants[0].profile", joined)
        self.assertIn("vignette_amount: required lens field is missing", joined)
        self.assertIn("not_a_plugin_field: unknown lens field", joined)

    def test_legacy_records_have_no_focal_variant(self) -> None:
        record = make_profile()
        self.assertEqual(data.profile_variants(record), [(None, record)])
        self.assertEqual(data.profile_manufacturer(record), "Other")

    def test_descriptive_metadata_does_not_change_generated_values(self) -> None:
        baseline = make_profile()
        baseline["manufacturer"] = "Test Manufacturer"
        with_metadata = copy.deepcopy(baseline)
        with_metadata["metadata"] = {
            "applications": ["photography", "machine_vision"],
            "spectral_range_nm": {"min": 380, "max": 1100},
            "future_datasheet_field": {"retained": True},
        }
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            baseline_dir = root / "baseline"
            metadata_dir = root / "metadata"
            baseline_dir.mkdir()
            metadata_dir.mkdir()
            write_profile(baseline_dir, baseline)
            write_profile(metadata_dir, with_metadata)
            baseline_output = root / "baseline.h"
            metadata_output = root / "metadata.h"
            generator.emit(baseline_output, baseline_dir)
            generator.emit(metadata_output, metadata_dir)
            self.assertEqual(baseline_output.read_bytes(), metadata_output.read_bytes())
            generated = metadata_output.read_text(encoding="utf-8")
        self.assertIn('"Test Manufacturer"', generated)
        self.assertNotIn("future_datasheet_field", generated)
        self.assertNotIn("spectral_range_nm", generated)

    def test_family_and_variant_metadata_are_accepted_but_not_emitted(self) -> None:
        family = make_family()
        family["metadata"] = {"applications": ["machine_vision"]}
        family["variants"][0]["profile"]["metadata"] = {
            "mount": "M42",
            "future_datasheet_field": {"retained": True},
        }
        self.assertEqual(data.validate_record(family), [])
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            data_dir = root / "data"
            data_dir.mkdir()
            write_profile(data_dir, family)
            output = root / "family.h"
            self.assertEqual(generator.emit(output, data_dir), 1)
            generated = output.read_text(encoding="utf-8")
        self.assertNotIn("applications", generated)
        self.assertNotIn("future_datasheet_field", generated)

    def test_single_profile_manufacturer_is_validated_when_present(self) -> None:
        record = make_profile()
        record["manufacturer"] = ""
        errors = data.validate_profile(record)
        self.assertTrue(any("manufacturer" in error for error in errors))
        record["manufacturer"] = 42
        errors = data.validate_profile(record)
        self.assertTrue(any("manufacturer" in error for error in errors))
        record["manufacturer"] = "Test Manufacturer"
        self.assertEqual(data.validate_profile(record), [])
        self.assertEqual(data.profile_manufacturer(record), "Test Manufacturer")

    def test_native_geometry_is_emitted_per_variant_and_legacy_defaults_are_explicit(self) -> None:
        family = make_family()
        family["native_image"] = {
            "mapping": "frame",
            "frame_width_mm": 127.0,
            "frame_height_mm": 101.6,
            "aspect_ratio": 1.25,
            "image_circle_radius_mm": None,
        }
        family["variants"][0]["profile"]["native_image"] = {
            "mapping": "image_circle",
            "frame_width_mm": 16.0,
            "frame_height_mm": 9.0,
            "aspect_ratio": 16.0 / 9.0,
            "image_circle_radius_mm": 9.0,
        }
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            data_dir = root / "data"
            data_dir.mkdir()
            write_profile(data_dir, family)
            write_profile(data_dir, make_profile("legacy_lens"))
            output = root / "native.h"
            generator.emit(output, data_dir)
            generated = output.read_text(encoding="utf-8")
        self.assertIn("127.0f", generated)
        self.assertIn("101.6f", generated)
        self.assertIn("9.0f", generated)
        self.assertIn("b->lens_native_image_on = selected->lens_native_image_on", generated)
        self.assertIn("36.0f", generated)
        self.assertIn("24.0f", generated)

    def test_native_metadata_validation_is_shared_with_the_generator(self) -> None:
        record = make_profile()
        record["native_image"] = {
            "mapping": "frame",
            "frame_width_mm": 127.0,
            "frame_height_mm": 101.6,
            "aspect_ratio": 1.5,
            "image_circle_radius_mm": None,
        }
        errors = data.validate_profile(record)
        self.assertTrue(any("aspect_ratio" in error for error in errors))
        record["native_image"]["mapping"] = ["frame"]
        errors = data.validate_profile(record)
        self.assertTrue(any("mapping" in error for error in errors))

    def test_empty_directory_emits_a_zero_count_table(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            output = root / "empty.h"
            self.assertEqual(generator.emit(output, root), 0)
            generated = output.read_text(encoding="utf-8")
        self.assertIn("#define SF_LENSWRIGHT_PROFILE_COUNT 0", generated)
        self.assertIn("SF_LENSWRIGHT_PROFILE_STORAGE_COUNT", generated)


if __name__ == "__main__":
    unittest.main()
