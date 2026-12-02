# Legacy testing migration

This document records the replacement required before removing legacy testing
infrastructure. A legacy file is not retired merely because it is old; its
required externally visible behavior must be covered by one of the supported
test tiers first.

## Migration map

| Legacy infrastructure | Current use | Required replacement | Retirement gate |
| --- | --- | --- | --- |
| `testing-data/minimal/` | Seed parameters used by the setup-working-directory doctest | Pinned Test-data bundle plus focused pytest fixtures | Migrate the remaining data-dependent doctest and update documentation paths |
| `testing-data/standard/` | Inputs referenced by historical doctests and legacy examples | `testing-data/bundle-lock.json` and owned Docker integration scenarios | Migrate or retire every remaining doctest/example reference |
| `testing-data/download-test-data.sh` | Optional GCP download referenced by legacy documentation | External immutable Test-data bundle releases | Replace the remaining tracked documentation/workshop instructions that invoke it |
| `pyddt/tests/doctests/doctests_param_util.md` | Historical parameter utility examples | `pyddt/tests/test_param.py` in the Mechanical tier | Remove after remaining documentation references are audited |
| `pyddt/tests/doctests/doctests_outspec_utils.md` | Historical output-specification utility examples | `pyddt/tests/test_outspec.py` in the Mechanical tier | Remove after remaining documentation references are audited |
| `pyddt/tests/doctests/doctests_util_general.md` | Historical output filename parsing examples | `pyddt/tests/test_general.py` in the Mechanical tier | Remove after remaining documentation references are audited |
| `pyddt/tests/run_tests.py` | Custom unittest/doctest runner | Pytest and the shared Mechanical/Integration commands | Retain until the remainder-phase inventory confirms no external users, then delete it |
| `pyddt/tests/pullrequest_test.py` | SHA-to-SHA simulation comparison prototype | Scientific-objective evaluation and Scientific-subjective comparison artifacts | Add objective/comparison harness cases before deleting the prototype |
| `pyddt/tests/simulation_comparison_report.py` | Legacy plot/report generator | `pyddt-publish-comparison` | Add the comparison harness case and CI artifact publication |
| `pyddt/tests/simulation_comparison_output_setup.py` | Legacy output-selection helper | Expectation manifests and scenario setup | Add the comparison harness case and migrate any retained scenario |
| `pyddt/tests/presim_summary.py` | Ad hoc pre-run input checks | Integration scenario setup assertions and policy tests | Identify and migrate any still-required checks |
| `legacy_tests/test-build.sh` and `legacy_tests/test-run.sh` | Standalone build/run smoke scripts | `./scripts/test.sh mechanical` and `./scripts/test.sh integration` | Confirm CI and documented local workflows no longer invoke them |

## Current conclusion

The active CI and developer documentation now use the shared pytest and
Docker-backed harness commands; the old markdown doctest workflow is no longer
required validation. The remaining entries stay in place until their listed
retirement gates are met, including the audit of historical examples and
untracked workshop material. This deliberately avoids deleting legacy files
before their externally visible behavior has an explicit replacement.
