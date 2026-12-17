"""Integration tests for Sensitivity PFT-compartment parameter workflows."""

from pathlib import Path

import pandas as pd
import pytest

from pyddt.drivers.sensitivity import Sensitivity
import pyddt.util.param
from pyddt.util.test_data import ensure_bundle


REPO_ROOT = Path(__file__).resolve().parents[2]
BUNDLE_LOCK = REPO_ROOT / "testing-data" / "bundle-lock.json"


@pytest.fixture(scope="session")
def bundle_input_directory():
  """Fetch the locked bundle and return its model-input directory."""
  bundle_directory = ensure_bundle(BUNDLE_LOCK)
  input_directory = bundle_directory / "data" / "apex_2km_buffer"
  assert input_directory.is_dir()
  return input_directory


def test_pft_compartment_parameters_prepare_and_run_samples(
    bundle_input_directory, tmp_path
):
  work_dir = tmp_path / "sensitivity"
  driver = Sensitivity(
      config={
          "site": str(bundle_input_directory),
          "work_dir": str(work_dir),
          "PXx": 1,
          "PXy": 1,
          "seed_path": str(REPO_ROOT / "parameters"),
          "observations": str(REPO_ROOT / "pyddt/src/pyddt/calibration"),
          "N_samples": 2,
          "calib_mode": "OFF",
          "sampling_method": "lhc",
          "target_names": ["NPPAll"],
          "cmtnum": 6,
          "opt_run_setup": (
              "--pr-yrs 1 --eq-yrs 10 --sp-yrs 0 --tr-yrs 0 --sc-yrs 0"
          ),
          "params": (
              ["nmax"] * 7
              + ["krb(0)"] * 7
              + ["krb(1)"]
              + ["krb(2)"] * 4
          ),
          "pftnums": (
              list(range(7))
              + list(range(7))
              + [0]
              + list(range(4))
          ),
      }
  )

  driver.setup_multi()

  expected_columns = [
      "nmax_pft0",
      "nmax_pft1",
      "nmax_pft2",
      "nmax_pft3",
      "nmax_pft4",
      "nmax_pft5",
      "nmax_pft6",
      "krb(0)_pft0",
      "krb(0)_pft1",
      "krb(0)_pft2",
      "krb(0)_pft3",
      "krb(0)_pft4",
      "krb(0)_pft5",
      "krb(0)_pft6",
      "krb(1)_pft0",
      "krb(2)_pft0",
      "krb(2)_pft1",
      "krb(2)_pft2",
      "krb(2)_pft3",
  ]
  assert list(driver.sample_matrix.columns) == expected_columns
  assert driver.sample_matrix.shape == (2, len(expected_columns))

  for sample_number in range(2):
    sample_directory = work_dir / "sample_{:09d}".format(sample_number)
    parameter_data = pyddt.util.param.get_CMT_datablock(
        sample_directory / "parameters" / "cmt_calparbgc.txt",
        driver.cmtnum,
    )
    parameters = pyddt.util.param.cmtdatablock2dict(parameter_data)
    for column in expected_columns:
      parameter_name, pft_number = column.rsplit("_pft", 1)
      assert parameters["pft{}".format(pft_number)][parameter_name] == pytest.approx(
          driver.sample_matrix[column].iloc[sample_number]
      )

  driver.run_all_samples()

  for sample_number in range(2):
    sample_directory = work_dir / "sample_{:09d}".format(sample_number)
    assert (sample_directory / "results.csv").is_file()
    assert (sample_directory / "eq_NPP_quality.csv").is_file()
    results = pd.read_csv(sample_directory / "results.csv")
    assert list(results.columns) == [
        "NPP_pft{}".format(pft_number) for pft_number in range(7)
    ]
