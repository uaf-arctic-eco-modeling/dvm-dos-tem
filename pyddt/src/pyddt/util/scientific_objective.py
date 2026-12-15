"""Evaluate Scientific-objective expectations against NetCDF model outputs."""

import argparse
import json
import sys
from pathlib import Path

import netCDF4 as nc
import numpy as np

from pyddt.util.expectations import load_expectation_manifest


class ScientificObjectiveError(RuntimeError):
    """Raised when an expectation cannot be evaluated."""


def _output_path(output_root, declared_path):
    path = Path(declared_path)
    if path.is_absolute() or ".." in path.parts:
        raise ScientificObjectiveError(
            "Output path must be relative to the output root: {}".format(
                declared_path
            )
        )
    return Path(output_root) / path


def _selection_slices(variable, selection):
    slices = []
    offsets = {}
    selected_dimensions = []
    indices = selection.get("indices", {})
    time_start = selection["time_start"]
    time_end = selection["time_end"]
    for dimension, size in zip(variable.dimensions, variable.shape):
        if dimension == "time":
            if time_start < 0 or time_end >= size:
                raise ScientificObjectiveError(
                    "Selection time range {}..{} is outside {} values for {}.".format(
                        time_start, time_end, size, dimension
                    )
                )
            slices.append(slice(time_start, time_end + 1))
            offsets[dimension] = time_start
            selected_dimensions.append(dimension)
        elif dimension in indices:
            index = indices[dimension]
            if index < 0 or index >= size:
                raise ScientificObjectiveError(
                    "Selection index {}={} is outside dimension size {}.".format(
                        dimension, index, size
                    )
                )
            slices.append(index)
            offsets[dimension] = index
        else:
            slices.append(slice(None))
            offsets[dimension] = 0
            selected_dimensions.append(dimension)
    return tuple(slices), offsets, selected_dimensions


def _location(variable, selected_dimensions, selected_index, offsets):
    active_location = dict(zip(selected_dimensions, selected_index))
    return {
        dimension: int(active_location.get(dimension, offsets[dimension]))
        for dimension in variable.dimensions
    }


def _as_array(value):
    return np.asarray(value, dtype=float)


def _comparison(actual, expected, comparison):
    rule = comparison["rule"]
    if rule == "exact":
        deviation = np.abs(actual - expected)
        passed = np.array_equal(actual, expected)
    elif rule == "absolute_tolerance":
        deviation = np.abs(actual - expected)
        passed = np.all(deviation <= comparison["tolerance"])
    elif rule == "relative_tolerance":
        difference = np.abs(actual - expected)
        denominator = np.maximum(np.abs(expected), np.finfo(float).eps)
        deviation = difference / denominator
        passed = np.all(deviation <= comparison["tolerance"])
    elif rule == "range":
        minimum = comparison["minimum"]
        maximum = comparison["maximum"]
        deviation = np.maximum(np.maximum(minimum - actual, actual - maximum), 0)
        passed = np.all((actual >= minimum) & (actual <= maximum))
    else:
        raise ScientificObjectiveError("Unsupported comparison rule: {}".format(rule))
    return passed, deviation


def _check_output(output, output_root):
    path = _output_path(output_root, output["path"])
    if not path.is_file():
        raise ScientificObjectiveError(
            "Output file for {} does not exist: {}".format(output["name"], path)
        )

    with nc.Dataset(path) as dataset:
        if output["variable"] not in dataset.variables:
            raise ScientificObjectiveError(
                "Output variable {} is missing from {}.".format(
                    output["variable"], path
                )
            )
        variable = dataset.variables[output["variable"]]
        if tuple(output["dimensions"]) != variable.dimensions:
            raise ScientificObjectiveError(
                "Output {} dimensions are {}, manifest declares {}.".format(
                    output["variable"], variable.dimensions, output["dimensions"]
                )
            )
        slices, offsets, selected_dimensions = _selection_slices(
            variable, output["selection"]
        )
        selected = variable[slices]
        if np.ma.isMaskedArray(selected):
            if not output["missing_values"]["allowed"] and np.any(selected.mask):
                raise ScientificObjectiveError(
                    "Output {} contains disallowed missing values.".format(
                        output["name"]
                    )
                )
            selected = selected.filled(np.nan)
        actual = _as_array(selected)
        comparison = output["comparison"]
        expected = (
            _as_array(output["expected"])
            if comparison["rule"] != "range"
            else np.zeros(actual.shape)
        )
        if comparison["rule"] != "range" and actual.shape != expected.shape:
            raise ScientificObjectiveError(
                "Output {} selection has shape {}, expected values have shape {}.".format(
                    output["name"], actual.shape, expected.shape
                )
            )
        if not output["missing_values"]["allowed"] and np.any(np.isnan(actual)):
            raise ScientificObjectiveError(
                "Output {} contains disallowed NaN values.".format(output["name"])
            )
        passed, deviation = _comparison(actual, expected, comparison)
        worst_index = np.unravel_index(np.nanargmax(deviation), deviation.shape)
        return {
            "output": output["name"],
            "variable": output["variable"],
            "rule": output["comparison"]["rule"],
            "comparison": output["comparison"],
            "selection": output["selection"],
            "missing_values": output["missing_values"],
            "passed": bool(passed),
            "worst_deviation": float(deviation[worst_index]),
            "location": _location(
                variable, selected_dimensions, worst_index, offsets
            ),
        }


def evaluate_expectation(manifest_file, output_root=".", bundle_lock=None):
    """Evaluate every declared output and return a machine-readable report."""
    manifest = load_expectation_manifest(manifest_file, bundle_lock)
    checks = []
    failures = []
    for output in manifest["outputs"]:
        check = _check_output(output, output_root)
        checks.append(check)
        if not check["passed"]:
            failures.append(check)
    return {
        "schema_version": "1.0",
        "comparison_type": "scientific-subjective",
        "manifest": manifest["id"],
        "scenario": manifest["scenario"],
        "test_data": manifest["test_data"],
        "provenance": manifest["provenance"],
        "owners": manifest["owners"],
        "passed": not failures,
        "checks": len(checks),
        "results": checks,
        "failures": failures,
    }


def serialize_comparison_report(report):
    """Serialize a comparison report into deterministic canonical JSON."""
    return json.dumps(
        report, ensure_ascii=True, separators=(",", ":"), sort_keys=True
    ) + "\n"


def write_comparison_report(report, result_file):
    """Write a canonical comparison report without changing its manifest."""
    path = Path(result_file)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(serialize_comparison_report(report), encoding="utf-8")
    return path


def _parser():
    parser = argparse.ArgumentParser(
        description="Evaluate a Scientific-objective expectation manifest."
    )
    parser.add_argument("manifest", help="JSON expectation manifest.")
    parser.add_argument(
        "--output-root",
        default=".",
        help="Root directory containing declared output files (default: .).",
    )
    parser.add_argument("--bundle-lock", help="Optional pinned bundle lock file.")
    parser.add_argument(
        "--result-json",
        help="Write the canonical comparison report to this JSON file.",
    )
    return parser


def main(argv=None):
    """CLI entry point for Scientific-objective evaluation."""
    args = _parser().parse_args(argv)
    try:
        report = evaluate_expectation(
            args.manifest, args.output_root, args.bundle_lock
        )
    except (ScientificObjectiveError, ValueError) as exc:
        print(str(exc), file=sys.stderr)
        return 1
    if args.result_json:
        write_comparison_report(report, args.result_json)
    print(serialize_comparison_report(report), end="")
    return 0 if report["passed"] else 1


if __name__ == "__main__":
    sys.exit(main())
