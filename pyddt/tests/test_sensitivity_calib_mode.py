"""Integration tests for Sensitivity calibration-mode configuration."""

from pathlib import Path

import pytest

from pyddt.drivers.sensitivity import Sensitivity
from pyddt.util import config as config_util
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


@pytest.mark.parametrize(
    "calib_mode, expected_flags",
    [
        ("OFF", (True, True)),
        ("GppAlLignoringNitroGen", (False, False)),
    ],
)
def test_setup_multi_applies_calibration_mode(
    bundle_input_directory, tmp_path, calib_mode, expected_flags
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
          "N_samples": 3,
          "calib_mode": calib_mode,
          "sampling_method": "uniform",
          "target_names": ["NPPAll"],
          "cmtnum": 4,
          "params": ["cmax", "micbnup"],
          "pftnums": [1, None],
      }
  )

  driver.setup_multi()

  run_directories = [
      path for path in work_dir.iterdir() if path.is_dir()
  ]
  assert {
      path.name for path in run_directories
  } == {
      "initial_params_run_dir",
      "sample_000000000",
      "sample_000000001",
      "sample_000000002",
  }
  for run_directory in run_directories:
    config = config_util.load_config(
        run_directory / "config" / "config.js"
    )
    assert (
        config["stage_settings"]["eq"]["dsl"],
        config["stage_settings"]["eq"]["nfeed"],
    ) == expected_flags

  for sample_number in range(3):
    sample_directory = work_dir / "sample_{:09d}".format(sample_number)
    parameter_data = pyddt.util.param.get_CMT_datablock(
        sample_directory / "parameters" / "cmt_calparbgc.txt",
        driver.cmtnum,
    )
    parameters = pyddt.util.param.cmtdatablock2dict(parameter_data)
    assert parameters["pft1"]["cmax"] == pytest.approx(
        driver.sample_matrix["cmax_pft1"].iloc[sample_number]
    )
    assert parameters["micbnup"] == pytest.approx(
        driver.sample_matrix["micbnup"].iloc[sample_number],
        abs=1e-6,
    )
