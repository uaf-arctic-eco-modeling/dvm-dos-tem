"""Validate source-controlled Scientific-objective expectation manifests."""

import argparse
import json
import sys
from pathlib import Path


class ExpectationManifestError(ValueError):
    """Raised when an expectation manifest does not satisfy its contract."""


_COMPARISON_RULES = {"exact", "absolute_tolerance", "relative_tolerance", "range"}


def _is_non_empty_string(value):
    return isinstance(value, str) and bool(value.strip())


def _is_sha256(value):
    return (
        isinstance(value, str)
        and len(value) == 64
        and all(character in "0123456789abcdef" for character in value)
    )


def _add_error(errors, path, message):
    errors.append("{} {}".format(path, message))


def _require_object(value, path, errors):
    if not isinstance(value, dict):
        _add_error(errors, path, "must be an object.")
        return False
    return True


def _require_string(mapping, key, path, errors):
    value = mapping.get(key)
    if not _is_non_empty_string(value):
        _add_error(errors, "{}.{}".format(path, key), "must be a non-empty string.")
        return False
    return True


def _validate_manifest(data):
    errors = []
    if not isinstance(data, dict):
        raise ExpectationManifestError("manifest must be a JSON object.")

    if data.get("schema_version") != "1.0":
        _add_error(errors, "schema_version", 'must be "1.0".')
    _require_string(data, "id", "manifest", errors)

    scenario = data.get("scenario")
    if _require_object(scenario, "scenario", errors):
        _require_string(scenario, "id", "scenario", errors)
        _require_string(scenario, "description", "scenario", errors)

    test_data = data.get("test_data")
    if _require_object(test_data, "test_data", errors):
        _require_string(test_data, "bundle_id", "test_data", errors)
        _require_string(test_data, "release", "test_data", errors)
        digest = test_data.get("sha256")
        if not _is_sha256(digest):
            _add_error(
                errors,
                "test_data.sha256",
                "must be a 64-character lowercase SHA-256 digest.",
            )

    provenance = data.get("provenance")
    if _require_object(provenance, "provenance", errors):
        _require_string(provenance, "model_revision", "provenance", errors)
        configuration = provenance.get("configuration")
        if _require_object(configuration, "provenance.configuration", errors):
            _require_string(
                configuration, "path", "provenance.configuration", errors
            )
            config_digest = configuration.get("sha256")
            if not _is_sha256(config_digest):
                _add_error(
                    errors,
                    "provenance.configuration.sha256",
                    "must be a 64-character lowercase SHA-256 digest.",
                )
        executable = provenance.get("executable")
        if _require_object(executable, "provenance.executable", errors):
            _require_string(executable, "path", "provenance.executable", errors)

    outputs = data.get("outputs")
    if not isinstance(outputs, list) or not outputs:
        _add_error(errors, "outputs", "must be a non-empty array.")
    else:
        for index, output in enumerate(outputs):
            path = "outputs[{}]".format(index)
            if not _require_object(output, path, errors):
                continue
            _require_string(output, "name", path, errors)
            _require_string(output, "path", path, errors)
            _require_string(output, "variable", path, errors)
            dimensions = output.get("dimensions")
            if (
                not isinstance(dimensions, list)
                or not dimensions
                or not all(_is_non_empty_string(item) for item in dimensions)
            ):
                _add_error(
                    errors,
                    "{}.dimensions".format(path),
                    "must be a non-empty array of strings.",
                )

            selection = output.get("selection")
            if _require_object(selection, "{}.selection".format(path), errors):
                for key in ("time_start", "time_end"):
                    value = selection.get(key)
                    if not isinstance(value, int) or isinstance(value, bool):
                        _add_error(
                            errors,
                            "{}.{}".format(path, key),
                            "must be an integer.",
                        )
                if (
                    isinstance(selection.get("time_start"), int)
                    and isinstance(selection.get("time_end"), int)
                    and selection["time_start"] > selection["time_end"]
                ):
                    _add_error(
                        errors,
                        "{}.selection".format(path),
                        "time_start must not exceed time_end.",
                    )

            missing = output.get("missing_values")
            if _require_object(missing, "{}.missing_values".format(path), errors):
                allowed = missing.get("allowed")
                if not isinstance(allowed, bool):
                    _add_error(
                        errors,
                        "{}.missing_values.allowed".format(path),
                        "must be a boolean.",
                    )
                if allowed and "values" not in missing:
                    _add_error(
                        errors,
                        "{}.missing_values.values".format(path),
                        "is required when missing values are allowed.",
                    )

            comparison = output.get("comparison")
            if _require_object(comparison, "{}.comparison".format(path), errors):
                rule = comparison.get("rule")
                if rule not in _COMPARISON_RULES:
                    _add_error(
                        errors,
                        "{}.comparison.rule".format(path),
                        "must be one of {}.".format(
                            ", ".join(sorted(_COMPARISON_RULES))
                        ),
                    )
                if rule in {"absolute_tolerance", "relative_tolerance"}:
                    tolerance = comparison.get("tolerance")
                    if (
                        not isinstance(tolerance, (int, float))
                        or isinstance(tolerance, bool)
                        or tolerance < 0
                    ):
                        _add_error(
                            errors,
                            "{}.comparison.tolerance".format(path),
                            "must be a non-negative number.",
                        )
                if rule == "range":
                    for key in ("minimum", "maximum"):
                        value = comparison.get(key)
                        if (
                            not isinstance(value, (int, float))
                            or isinstance(value, bool)
                        ):
                            _add_error(
                                errors,
                                "{}.comparison.{}".format(path, key),
                                "must be a number.",
                            )
                    if (
                        isinstance(comparison.get("minimum"), (int, float))
                        and isinstance(comparison.get("maximum"), (int, float))
                        and comparison["minimum"] > comparison["maximum"]
                    ):
                        _add_error(
                            errors,
                            "{}.comparison".format(path),
                            "minimum must not exceed maximum.",
                        )
            if (
                isinstance(comparison, dict)
                and comparison.get("rule") != "range"
                and "expected" not in output
            ):
                _add_error(
                    errors,
                    "{}.expected".format(path),
                    "is required for non-range comparison rules.",
                )

    owners = data.get("owners")
    if _require_object(owners, "owners", errors):
        _require_string(owners, "code_maintainer", "owners", errors)
        _require_string(owners, "science_owner", "owners", errors)

    if errors:
        raise ExpectationManifestError(
            "Expectation manifest validation failed:\n- {}".format(
                "\n- ".join(errors)
            )
        )
    return data


def load_expectation_manifest(manifest_file, bundle_lock=None):
    """Load and validate an expectation manifest.

    If ``bundle_lock`` is supplied, the manifest's bundle identity must match
    the lock file's ``id``, ``release``, and ``sha256`` fields.
    """
    path = Path(manifest_file)
    try:
        with path.open(encoding="utf-8") as handle:
            data = json.load(handle)
    except (OSError, ValueError, json.JSONDecodeError) as exc:
        raise ExpectationManifestError(
            "Unable to read expectation manifest {}: {}".format(path, exc)
        ) from exc

    _validate_manifest(data)
    if bundle_lock is not None:
        try:
            with Path(bundle_lock).open(encoding="utf-8") as handle:
                lock_data = json.load(handle)["bundle"]
            declared = data["test_data"]
            mismatches = {
                manifest_key: (declared[manifest_key], lock_data[lock_key])
                for manifest_key, lock_key in (
                    ("bundle_id", "id"),
                    ("release", "release"),
                    ("sha256", "sha256"),
                )
                if declared[manifest_key] != lock_data[lock_key]
            }
        except (OSError, KeyError, TypeError, ValueError, json.JSONDecodeError) as exc:
            raise ExpectationManifestError(
                "Unable to read test-data bundle lock file {}: {}".format(
                    bundle_lock, exc
                )
            ) from exc
        if mismatches:
            details = ", ".join(
                "{} is {}, lock requires {}".format(key, values[0], values[1])
                for key, values in sorted(mismatches.items())
            )
            raise ExpectationManifestError(
                "Expectation manifest bundle identity does not match {}: {}".format(
                    bundle_lock, details
                )
            )
    return data


def _parser():
    parser = argparse.ArgumentParser(
        description="Validate a Scientific-objective expectation manifest."
    )
    parser.add_argument("manifest", help="JSON expectation manifest to validate.")
    parser.add_argument(
        "--bundle-lock",
        help="Optional bundle lock file whose identity must match the manifest.",
    )
    return parser


def main(argv=None):
    """CLI entry point for expectation manifest validation."""
    args = _parser().parse_args(argv)
    try:
        load_expectation_manifest(args.manifest, args.bundle_lock)
    except ExpectationManifestError as exc:
        print(str(exc), file=sys.stderr)
        return 1
    print("Expectation manifest is valid: {}".format(args.manifest))
    return 0


if __name__ == "__main__":
    sys.exit(main())
