# Testing Data

Model-level tests use immutable releases from the
`uaf-arctic-eco-modeling/dvmdostem-test-data` repository. The repository
contains only small, focused fixtures that are needed to test utility behavior;
it is not the source of truth for model input data.

## Immutable Test-data Bundles

Model-level integration tests use the external
`uaf-arctic-eco-modeling/dvmdostem-test-data` release repository. The
`bundle-lock.json` file pins both the release asset URL and its SHA-256 digest;
a branch or mutable download cannot silently change test inputs.

Fetch and verify the pinned bundle with the same command locally and in CI:

```bash
PYTHONPATH=pyddt/src python -m pyddt.util.test_data \
  testing-data/bundle-lock.json
```

The command stores verified archives and extracted bundles in
`~/.cache/dvmdostem/test-data` by default. Set
`DVMDOSTEM_TEST_DATA_CACHE` or pass `--cache-dir` to use another location.
Missing downloads, invalid cached archives, digest mismatches, and unsafe
archive members fail with a non-zero status and an actionable diagnostic.
The command prints the extracted bundle directory; the model input directory
for the current release is its `data/apex_2km_buffer` child.

The source-controlled Scientific-objective expectation-manifest contract is
documented in [`expectation-manifest.md`](expectation-manifest.md).

The owned executable workflows are documented in
[`integration-scenarios.md`](integration-scenarios.md). They run through
`./scripts/test.sh integration --size medium` and are independent of
documentation rendering.

Testing ownership, quarantine, permissions, and coverage policy is documented
in [`testing-policy.md`](testing-policy.md).

Small deterministic fixtures live under `pyddt/tests/fixtures/`. The setup
workspace Mechanical test uses
`pyddt/tests/fixtures/setup_working_directory/parameters/single_cmt` as its
seed parameter fixture. New model-level tests must use an owned scenario and
the pinned bundle rather than adding another in-repository input-data tier.

## Running Tests

Run the shared commands from the repository root:

```bash
docker compose up -d dvmdostem-dev
./scripts/test.sh mechanical --size fast --size medium
./scripts/test.sh integration --size medium
./scripts/test.sh list mechanical --size fast
```

Filters combine across axes with AND and repeated values within one axis with
OR. The complete labelled inventory is in
[`test-inventory.json`](test-inventory.json). `objective` and `comparison`
remain valid suite names as their owned scenarios are added.
Use `./scripts/test.sh list full --category characterization` to find tests
that document observed behavior, including known errors. These run under
`characterization` and `full` by default. Passing a characterization check
confirms reproduction of the baseline.

`./scripts/test.sh integration --size medium` resolves and verifies
`bundle-lock.json`, then uses the extracted bundle through the owned scenarios.
The same lock, release, and SHA-256 digest are used locally and in CI.

The complete harness design, including test labels, suite selection, pytest
collection, GoogleTest targets, and registration rules, is documented in the
Sphinx [Testing chapter](../docs_src/sphinx/source/testing.rst).

The climate-driver objective tests can optionally write diagnostic plots while
they run:

```bash
docker compose exec -T -e DVMDOSTEM_OBJECTIVE_PLOTS_DIR=/data/workflows/objective-plots \
  dvmdostem-dev pytest -q pyddt/tests/test_scientific_objective_input.py
```

  The tests cover equilibrium, spinup, transient, and scenario ingestion for
  `DRIVINGTAIR`, `DRIVINGNIRR`, and `DRIVINGVAPO`, plus independent rain/snow
  partition checks through `DRIVINGRAINFALL` and `DRIVINGSNOWFALL`. They are
  currently quarantined because they expose known interpolation and input-unit
  behavior. Setup and model-execution failures are not quarantined.

## Adding Test Data

Add a new bundle scenario when a test needs model inputs that are not already
available. Record its owner, command, and expected behavior in
`integration-scenarios.md`, and update the bundle registry and lock only through
the normal review process. Do not add mutable downloads or new implicit data
tiers to this directory.

The migration map for legacy test data, doctests, and comparison helpers is
documented in [`legacy-migration.md`](legacy-migration.md).
