"""Integration tests for Sensitivity model-run preparation."""

from pathlib import Path

import netCDF4 as nc
import pytest

from pyddt.drivers.sensitivity import Sensitivity
from pyddt.util import config as config_util
from pyddt.util import outspec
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


def test_setup_multi_prepares_model_run_directories(
    bundle_input_directory, tmp_path
):
  work_dir = tmp_path / "sensitivity"
  driver = Sensitivity(
      config={
          "site": str(bundle_input_directory),
          "work_dir": str(work_dir),
          "PXx": 1,
          "PXy": 1,
          "params": ["cmax", "micbnup"],
          "pftnums": [1, None],
          "sampling_method": "uniform",
          "seed_path": str(REPO_ROOT / "parameters"),
          "cmtnum": 4,
          "N_samples": 1,
      }
  )
  driver.load_target_data(str(REPO_ROOT / "pyddt/src/pyddt/calibration"))
  driver.setup_outputs(["GPPAllIgnoringNitrogen", "VegCarbon"])

  driver.setup_multi()

  initial_directory = work_dir / "initial_params_run_dir"
  sample_directory = work_dir / "sample_000000000"
  assert {
      path.name for path in work_dir.iterdir()
  } >= {
      "info.txt",
      "initial_params_run_dir",
      "param_props.csv",
      "sample_000000000",
      "sample_matrix.csv",
      "sample_matrix_distributions.png",
  }
  for run_directory in (initial_directory, sample_directory):
    assert (run_directory / "config" / "config.js").is_file()
    assert (run_directory / "config" / "output_spec.csv").is_file()
    assert (run_directory / "parameters" / "cmt_calparbgc.txt").is_file()
    assert (run_directory / "run-mask.nc").is_file()

  with nc.Dataset(sample_directory / "run-mask.nc") as dataset:
    assert dataset.variables["run"][1, 1] == 1

  config = config_util.load_config(
      sample_directory / "config" / "config.js"
  )
  assert config["IO"]["output_nc_eq"] == 1

  output_rows = outspec.csv_file_to_data_dict_list(
      sample_directory / "config" / "output_spec.csv"
  )
  output_by_name = {row["Name"]: row for row in output_rows}
  assert output_by_name["CMTNUM"]["Yearly"] == "y"
  assert output_by_name["INGPP"]["Yearly"] == "y"
  assert output_by_name["VEGC"]["Yearly"] == "y"

  parameter_data = pyddt.util.param.get_CMT_datablock(
      sample_directory / "parameters" / "cmt_calparbgc.txt",
      driver.cmtnum,
  )
  parameters = pyddt.util.param.cmtdatablock2dict(parameter_data)
  sample_value = driver.sample_matrix["cmax_pft1"].iloc[0]
  assert parameters["pft1"]["cmax"] == pytest.approx(sample_value)
  assert parameters["micbnup"] == pytest.approx(
      driver.sample_matrix["micbnup"].iloc[0]
  )

  with pytest.raises(
      RuntimeError,
      match="Sensitivity.work_dir is not empty",
  ):
    driver.setup_multi()

  driver.setup_multi(force=True)
  assert (sample_directory / "config" / "config.js").is_file()
