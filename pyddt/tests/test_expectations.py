import json

import pytest

from pyddt.util.expectations import (
    ExpectationManifestError,
    load_expectation_manifest,
)


def _manifest():
    return {
        "schema_version": "1.0",
        "id": "standard-stage-outputs",
        "scenario": {
            "id": "restart-stage-workflow",
            "description": "Small one-pixel run through all model stages.",
        },
        "test_data": {
            "bundle_id": "dvmdostem-standard",
            "release": "v0.1.0",
            "sha256": "a" * 64,
        },
        "provenance": {
            "model_revision": "git:0123456789abcdef",
            "configuration": {
                "path": "config/config.js",
                "sha256": "b" * 64,
            },
            "executable": {"path": "dvmdostem"},
        },
        "outputs": [
            {
                "name": "carbon-balance",
                "path": "output.nc",
                "variable": "cmt_npp",
                "dimensions": ["time", "y", "x"],
                "selection": {"time_start": 0, "time_end": 4},
                "missing_values": {"allowed": False},
                "comparison": {"rule": "absolute_tolerance", "tolerance": 1e-8},
                "expected": [0.0],
            }
        ],
        "owners": {
            "code_maintainer": "@model-maintainers",
            "science_owner": "@science-owner",
        },
    }


def _write_json(path, value):
    path.write_text(json.dumps(value))
    return path


def test_load_expectation_manifest_accepts_valid_manifest(tmp_path):
    manifest_path = _write_json(tmp_path / "expectation.json", _manifest())

    assert load_expectation_manifest(manifest_path)["id"] == "standard-stage-outputs"


def test_load_expectation_manifest_reports_all_invalid_fields(tmp_path):
    manifest = _manifest()
    manifest["scenario"]["description"] = ""
    manifest["test_data"]["sha256"] = "not-a-digest"
    manifest["outputs"][0]["comparison"] = {"rule": "unknown"}
    manifest["owners"].pop("science_owner")
    manifest_path = _write_json(tmp_path / "expectation.json", manifest)

    with pytest.raises(ExpectationManifestError) as error:
        load_expectation_manifest(manifest_path)

    message = str(error.value)
    assert "scenario.description" in message
    assert "test_data.sha256" in message
    assert "outputs[0].comparison.rule" in message
    assert "owners.science_owner" in message


def test_load_expectation_manifest_matches_bundle_lock(tmp_path):
    manifest = _manifest()
    lock = {
        "bundle": {
            "id": "dvmdostem-standard",
            "release": "v0.1.0",
            "sha256": "a" * 64,
        }
    }
    manifest_path = _write_json(tmp_path / "expectation.json", manifest)
    lock_path = _write_json(tmp_path / "bundle-lock.json", lock)

    load_expectation_manifest(manifest_path, lock_path)

    manifest["test_data"]["release"] = "v9.9.9"
    _write_json(manifest_path, manifest)
    with pytest.raises(ExpectationManifestError, match="does not match"):
        load_expectation_manifest(manifest_path, lock_path)
