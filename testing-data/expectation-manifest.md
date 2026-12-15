# Scientific-objective expectation manifests

An expectation manifest is the source-controlled contract for one
Scientific-objective scenario. Validate one with:

```bash
pyddt-validate-expectation path/to/expectation.json \
  --bundle-lock testing-data/bundle-lock.json
```

The optional bundle lock check prevents a manifest from silently referring to
a different release than the repository's pinned test-data bundle.

## Required shape

```json
{
  "schema_version": "1.0",
  "id": "standard-stage-outputs",
  "scenario": {
    "id": "restart-stage-workflow",
    "description": "Small one-pixel run through all model stages."
  },
  "test_data": {
    "bundle_id": "dvmdostem-standard",
    "release": "v0.1.0",
    "sha256": "<64 lowercase hexadecimal characters>"
  },
  "provenance": {
    "model_revision": "git:<revision>",
    "configuration": {
      "path": "config/config.js",
      "sha256": "<64 lowercase hexadecimal characters>"
    },
    "executable": {
      "path": "dvmdostem"
    }
  },
  "outputs": [
    {
      "name": "carbon-balance",
      "path": "output/carbon_balance.nc",
      "variable": "carbon_balance",
      "dimensions": ["time", "y", "x"],
      "selection": {
        "time_start": 0,
        "time_end": 4,
        "indices": {
          "y": 0,
          "x": 0
        }
      },
      "missing_values": {
        "allowed": false
      },
      "comparison": {
        "rule": "absolute_tolerance",
        "tolerance": 1e-8
      },
      "expected": [0.0, 0.0001, -0.0002, 0.0001, 0.0]
    }
  ],
  "owners": {
    "code_maintainer": "@model-maintainers",
    "science_owner": "@science-owner"
  }
}
```

Supported comparison rules are `exact`, `absolute_tolerance`,
`relative_tolerance`, and `range`. Tolerances must be non-negative. Range
rules require `minimum` and `maximum`, with the minimum no greater than the
maximum. Non-range rules require independent expected values with the same
shape as the selected output. Output selection declares an inclusive integer
time window and optional fixed indices for other dimensions. Evaluate a
manifest with:

```bash
pyddt-evaluate-expectation path/to/expectation.json \
  --output-root path/to/model/output \
  --bundle-lock testing-data/bundle-lock.json \
  --result-json comparison.json
```

The result is canonical JSON containing the scenario, bundle and executable
provenance, selected rules, checks, and worst deviations. Evaluation only
reads the expectation manifest; it never updates the manifest or its expected
values.

Generate reviewer-facing artifacts from that result with:

```bash
pyddt-publish-comparison comparison.json --output-dir comparison-artifacts
```

This writes `comparison.md` and `worst-deviations.png`. These compact artifacts
are suitable for CI upload; full NetCDF and CSV outputs are not required for
routine review.
