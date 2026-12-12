"""Mechanical tests for the Sensitivity experiment-design API."""

from pathlib import Path

import pandas as pd
import pytest

from pyddt.drivers.sensitivity import Sensitivity


REPO_ROOT = Path(__file__).resolve().parents[2]
PARAMETER_PATH = REPO_ROOT / "parameters"


def _config():
  return {
      "site": "unused-by-experiment-design",
      "PXx": 0,
      "PXy": 0,
      "params": ["cmax", "micbnup"],
      "pftnums": [0, None],
      "sampling_method": "uniform",
      "seed_path": str(PARAMETER_PATH),
      "cmtnum": 4,
      "N_samples": 4,
  }


def test_working_directory_can_be_set_and_cleaned(tmp_path):
  driver = Sensitivity(config=_config())
  work_dir = tmp_path / "sensitivity"

  assert driver.work_dir is None
  driver.set_work_dir(str(work_dir))

  assert driver.work_dir == str(work_dir)
  assert driver.get_initial_params_dir() == str(
      work_dir / "initial_params_run_dir"
  )

  work_dir.mkdir()
  (work_dir / "stale-output.txt").write_text("stale")
  driver.clean()

  assert list(work_dir.iterdir()) == []


def test_design_experiment_creates_bounded_sample_matrix(tmp_path):
  driver = Sensitivity(config=_config())
  driver.set_work_dir(str(tmp_path / "sensitivity"))

  driver.design_experiment(
      5,
      4,
      params=["cmax", "micbnup", "nfall(1)"],
      pftnums=[1, None, 3],
      sampling_method="uniform",
  )

  assert driver.cmtnum == 4
  assert driver.sample_matrix.shape == (5, 3)
  assert list(driver.sample_matrix.columns) == [
      "cmax_pft1",
      "micbnup",
      "nfall(1)_pft3",
  ]

  for parameter in driver.params:
    column = (
        parameter["name"]
        if parameter["pftnum"] is None
        else "{}_pft{}".format(parameter["name"], parameter["pftnum"])
    )
    assert driver.sample_matrix[column].between(
        parameter["bounds"][0], parameter["bounds"][1]
    ).all()


def test_design_experiment_rejects_nonempty_working_directory(tmp_path):
  driver = Sensitivity(config=_config())
  work_dir = tmp_path / "sensitivity"
  work_dir.mkdir()
  (work_dir / "existing-file").write_text("existing")
  driver.set_work_dir(str(work_dir))

  with pytest.raises(
      RuntimeError,
      match="Sensitivity.work_dir .* is not empty",
  ):
    driver.design_experiment(
        2,
        4,
        params=["cmax"],
        pftnums=[0],
        sampling_method="uniform",
    )


def test_design_experiment_expands_multi_pft_parameters(tmp_path):
  driver = Sensitivity(config=_config())
  driver.set_work_dir(str(tmp_path / "sensitivity"))

  driver.design_experiment(
      6,
      4,
      params=["cmax", "micbnup", "nfall(1)"],
      pftnums=[1, None, [0, 2, 5]],
      sampling_method="uniform",
  )

  assert driver.sample_matrix.shape == (6, 5)
  assert list(driver.sample_matrix.columns) == [
      "cmax_pft1",
      "micbnup",
      "nfall(1)_pft0",
      "nfall(1)_pft2",
      "nfall(1)_pft5",
  ]


def test_target_data_configures_requested_model_outputs():
  driver = Sensitivity(config=_config())
  calibration_path = REPO_ROOT / "pyddt/src/pyddt/calibration"

  driver.load_target_data(str(calibration_path))
  driver.setup_outputs(["GPPAllIgnoringNitrogen", "VegCarbon"])

  assert [output["ncname"] for output in driver.outputs] == ["INGPP", "VEGC"]
  assert [output["ctname"] for output in driver.outputs] == [
      "GPPAllIgnoringNitrogen",
      "VegCarbon",
  ]
  assert [output["type"] for output in driver.outputs] == ["flux", "pool"]


def test_saved_experiment_can_be_loaded_into_another_driver(tmp_path):
  driver = Sensitivity(config=_config())
  work_dir = tmp_path / "sensitivity"
  driver.set_work_dir(str(work_dir))
  driver.save_experiment()

  loaded = Sensitivity(config=_config())
  loaded.load_experiment(
      work_dir / "param_props.csv",
      work_dir / "sample_matrix.csv",
      work_dir / "info.txt",
  )

  assert driver.params == loaded.params
  pd.testing.assert_frame_equal(
      driver.sample_matrix.round(9),
      loaded.sample_matrix.round(9),
  )
  assert loaded.sampling_method == driver.sampling_method
  assert loaded.cmtnum == driver.cmtnum
