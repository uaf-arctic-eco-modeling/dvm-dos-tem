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
      "variable": "cmt_npp",
      "dimensions": ["time", "y", "x"],
      "selection": {
        "time_start": 0,
        "time_end": 4
      },
      "missing_values": {
        "allowed": false
      },
      "comparison": {
        "rule": "absolute_tolerance",
        "tolerance": 1e-8
      }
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
maximum. Output selection currently declares an inclusive integer time
window; ticket #09 will add the evaluator that applies these rules to model
outputs.
