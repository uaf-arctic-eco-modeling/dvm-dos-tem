# Legacy testing migration

This document records the replacement required before removing legacy testing
infrastructure. A legacy file is not retired merely because it is old; its
required externally visible behavior must be covered by one of the supported
test tiers first.

## Migration map

| Legacy infrastructure | Current use | Required replacement | Retirement gate |
| --- | --- | --- | --- |
| `testing-data/minimal/` | Legacy location for the setup-workspace seed parameters | `pyddt/tests/fixtures/setup_working_directory/` and the pinned Test-data bundle | Complete; legacy directory removed |
| `testing-data/standard/` | Retired inputs for historical doctests and legacy examples | `testing-data/bundle-lock.json` and owned Docker integration scenarios | Complete; legacy consumers marked retired and data removed |
| `testing-data/download-test-data.sh` | Retired GCP download script referenced only by a WIP doctest | External immutable Test-data bundle releases | Retired; use the pinned bundle workflow |
| `pyddt/tests/doctests/doctests_param_util.md` | Historical parameter utility examples | `pyddt/tests/test_param.py` in the Mechanical tier | Remove after remaining documentation references are audited |
| `pyddt/tests/doctests/doctests_outspec_utils.md` | Historical output-specification utility examples | `pyddt/tests/test_outspec.py` in the Mechanical tier | Remove after remaining documentation references are audited |
| `pyddt/tests/doctests/doctests_util_general.md` | Historical output filename parsing examples | `pyddt/tests/test_general.py` in the Mechanical tier | Remove after remaining documentation references are audited |
| `pyddt/tests/doctests/doctests_MadsTEMDriver.rst` | MadsTEMDriver target vectors, parameter vectors, and model-output gathering | `pyddt/tests/test_madstem.py` and `pyddt/tests/test_madstem_workflow.py` | Complete; remove the doctest during legacy-infrastructure retirement |
| `pyddt/tests/doctests/doctests_MadsTEMDriver_alltypestargets.rst` | Soil, PFT, and PFT-compartment target handling and model outputs | `pyddt/tests/test_madstem.py` and `pyddt/tests/test_madstem_workflow.py` | Complete; remove the doctest during legacy-infrastructure retirement |
| `pyddt/tests/doctests/doctests_MadsTEMDriver_onlysoiltarget.rst` | Soil-only target selection and model-output gathering | `pyddt/tests/test_madstem.py` and `pyddt/tests/test_madstem_workflow.py` | Complete; remove the doctest during legacy-infrastructure retirement |
| `pyddt/tests/doctests/doctests_Sensitivity_RETIRED.md` | Historical sensitivity experiment-design examples | `pyddt/tests/test_sensitivity.py` for stable design, lifecycle, and save/load behavior, plus `pyddt/tests/test_sensitivity_setup.py` for model-run preparation | Complete; remove the doctest during legacy-infrastructure retirement |
| `pyddt/tests/doctests/doctests_Sensitivity_calib_mode.md` | Sensitivity equilibrium module settings for calibration modes, including case-insensitive GPP calibration mode handling | `pyddt/tests/test_sensitivity_calib_mode.py` in the Integration tier | Complete; remove the doctest during legacy-infrastructure retirement |
| `pyddt/tests/doctests/doctests_Sensitivity_PFT_compartment_params.md` | Sensitivity setup and sample execution with PFT-compartment parameters | `pyddt/tests/test_sensitivity_pft_compartment.py` in the Integration tier | Complete; remove the doctest during legacy-infrastructure retirement |
| `pyddt/tests/doctests/doctests_Sensitivity.md` | Sensitivity lifecycle, design strategies, seed-derived bounds, save/load, and multi-PFT setup | `pyddt/tests/test_sensitivity.py`, `pyddt/tests/test_sensitivity_setup.py`, and related Sensitivity Integration tests | Complete; remove the doctest during legacy-infrastructure retirement |
| `pyddt/tests/doctests/doctests_Sensitivity_PFT_params.md` | Sensitivity setup and execution with one parameter varied across all PFTs | `pyddt/tests/test_sensitivity.py` and `pyddt/tests/test_sensitivity_pft_compartment.py` | Complete; remove the doctest during legacy-infrastructure retirement |
| `pyddt/tests/doctests/doctests_Sensitivity_bounds.md` | Explicit per-parameter bounds for Sensitivity experiments | `pyddt/tests/test_sensitivity.py` | Complete; remove the doctest during legacy-infrastructure retirement |
| `pyddt/tests/doctests/doctests_qcal.md` | QCal calibration-quality calculations and report formatting | `pyddt/tests/test_qcal.py` in the Mechanical tier | Complete; remove the doctest during legacy-infrastructure retirement |
| `pyddt/tests/run_tests.py` | Custom unittest/doctest runner | Pytest and the shared Mechanical/Integration commands | Retain until the remainder-phase inventory confirms no external users, then delete it |
| `pyddt/tests/pullrequest_test.py` | SHA-to-SHA simulation comparison prototype | Scientific-objective evaluation and Scientific-subjective comparison artifacts | Add objective/comparison harness cases before deleting the prototype |
| `pyddt/tests/simulation_comparison_report.py` | Legacy plot/report generator | `pyddt-publish-comparison` | Add the comparison harness case and CI artifact publication |
| `pyddt/tests/simulation_comparison_output_setup.py` | Legacy output-selection helper | Expectation manifests and scenario setup | Add the comparison harness case and migrate any retained scenario |
| `pyddt/tests/presim_summary.py` | Ad hoc pre-run input checks | Integration scenario setup assertions and policy tests | Identify and migrate any still-required checks |
| `legacy_tests/test-build.sh` and `legacy_tests/test-run.sh` | Standalone build/run smoke scripts | `./scripts/test.sh mechanical` and `./scripts/test.sh integration` | Confirm CI and documented local workflows no longer invoke them |

## Current conclusion

The active CI and developer documentation now use the shared pytest and
Docker-backed harness commands; the old markdown doctest workflow is no longer
required validation. The legacy `minimal/` and `standard/` data directories
have been removed: small deterministic data lives with the focused pytest
fixtures, and model inputs come from the pinned bundle. The remaining entries
are separate legacy tools whose retirement gates still need to be handled.
