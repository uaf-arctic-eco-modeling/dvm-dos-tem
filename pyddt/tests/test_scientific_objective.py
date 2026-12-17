"""Unit tests for the Scientific-objective expectation evaluator.

This module uses small synthetic NetCDF files to test the Python evaluator,
manifest handling, comparison rules, and report serialization. It does not
run the ``dvmdostem`` executable and does not validate model climate inputs.

For an actual bundle-backed model execution scientific objective test see 
``test_scientific_objective_input.py``.

"""

from pathlib import Path

import netCDF4 as nc
import numpy as np

from pyddt.util.scientific_objective import (
    evaluate_expectation,
    serialize_comparison_report,
    write_comparison_report,
)


BUNDLE_LOCK = Path(__file__).parents[2] / "testing-data/bundle-lock.json"


def _write_fixture(tmp_path, carbon_values, nitrogen_values):
    for name, variable, values in (
        ("carbon_balance.nc", "carbon_balance", carbon_values),
        ("nitrogen_balance.nc", "nitrogen_balance", nitrogen_values),
    ):
        with nc.Dataset(tmp_path / name, "w") as dataset:
            dataset.createDimension("time", 3)
            dataset.createDimension("y", 1)
            dataset.createDimension("x", 2)
            output = dataset.createVariable(variable, "f8", ("time", "y", "x"))
            output[:] = np.broadcast_to(
                np.asarray(values, dtype="f8")[:, None, None], (3, 1, 2)
            )


def test_evaluate_expectation_passes_carbon_and_nitrogen_balances(tmp_path):
    _write_fixture(
        tmp_path,
        [0.0, 0.0001, -0.0002],
        [0.0, 0.0002, -0.0001],
    )
    manifest_path = (
        Path(__file__).parent / "fixtures/scientific_objective/stage_balances.json"
    )

    report = evaluate_expectation(
        manifest_path, output_root=tmp_path, bundle_lock=BUNDLE_LOCK
    )

    assert report["passed"] is True
    assert report["checks"] == 2
    assert report["failures"] == []


def test_evaluate_expectation_reports_worst_deviation_and_location(tmp_path):
    _write_fixture(
        tmp_path,
        [0.0, 0.0001, 0.25],
        [0.0, 0.0002, -0.0001],
    )
    manifest_path = (
        Path(__file__).parent / "fixtures/scientific_objective/stage_balances.json"
    )

    report = evaluate_expectation(
        manifest_path, output_root=tmp_path, bundle_lock=BUNDLE_LOCK
    )

    assert report["passed"] is False
    failure = report["failures"][0]
    assert failure["output"] == "carbon-balance"
    assert failure["rule"] == "absolute_tolerance"
    assert failure["worst_deviation"] == 0.2502
    assert failure["location"] == {"time": 2, "y": 0, "x": 1}


def test_comparison_report_is_canonical_and_does_not_modify_manifest(tmp_path):
    _write_fixture(
        tmp_path,
        [0.0, 0.0001, 0.25],
        [0.0, 0.0002, -0.0001],
    )
    manifest_path = (
        Path(__file__).parent / "fixtures/scientific_objective/stage_balances.json"
    )
    before = manifest_path.read_bytes()

    report = evaluate_expectation(
        manifest_path, output_root=tmp_path, bundle_lock=BUNDLE_LOCK
    )
    result_path = tmp_path / "comparison.json"
    written = write_comparison_report(report, result_path)

    assert manifest_path.read_bytes() == before
    assert written == result_path
    assert result_path.read_bytes().decode("utf-8") == serialize_comparison_report(
        report
    )
    assert report["comparison_type"] == "scientific-subjective"
    assert report["test_data"]["release"] == "v0.1.0"
    assert report["provenance"]["executable"]["path"] == "dvmdostem"
    assert report["results"][0]["comparison"]["rule"] == "absolute_tolerance"
    assert report["failures"][0]["worst_deviation"] == 0.2502
