# Testing ownership and reliability policy

Every required integration scenario and Test-data bundle has a code maintainer.
Every approved Expectation manifest has both a code maintainer and a
model-science owner. The machine-readable registry is
[`testing-policy.json`](testing-policy.json).

## Ownership

Scenario and bundle ownership is recorded in the registry and in the
scenario/lock metadata. Expectation manifests must include:

```json
{
  "owners": {
    "code_maintainer": "@model-maintainers",
    "science_owner": "@science-owner"
  }
}
```

Ownership changes are ordinary reviewable source changes; CI does not infer or
silently replace an owner.

## Quarantine

Quarantine is an explicit exception, not an automatic retry. Each entry in the
`quarantines` array must have:

- `id`
- `path`
- `reason`
- `owner`
- `expires_on` in ISO `YYYY-MM-DD` form

Expired quarantine entries fail the Mechanical policy test. An empty array is
the preferred state.

Quarantined Scientific-objective tests should still execute. A quarantine
should suppress only the known scientific mismatch; setup failures, missing
outputs, bundle failures, and executable failures must remain ordinary test
failures. Remove the quarantine when the underlying model behavior is fixed and
the objective is ready to become blocking.

## Pull-request permissions and scientific records

Pull-request test workflows use read-only repository and package permissions.
They may generate comparison evidence as local workflow artifacts, but they
cannot publish scientific records or modify approved Expectation manifests.
Expectation changes require a separate reviewed source change.

## Coverage

The `coverage` harness case produces non-blocking `coverage.txt` and
`coverage.xml` artifacts for the Python test suite, including the critical
utility paths listed in `testing-policy.json`. Coverage is evidence for
changed and critical code, not an initial merge threshold.
