"""Mechanical tests for the MadsTEMDriver public data interfaces."""

from pathlib import Path

import pandas as pd

from pyddt.drivers.madstem import MadsTEMDriver


REPO_ROOT = Path(__file__).resolve().parents[2]
PARAMETER_PATH = REPO_ROOT / "parameters"
CALIBRATION_PATH = REPO_ROOT / "pyddt/src/pyddt/calibration"


def _driver(target_names):
  return MadsTEMDriver(
      {
          "work_dir": "/tmp/madstem-test",
          "site": "unused-by-target-interfaces",
          "PXx": 0,
          "PXy": 0,
          "calib_mode": "GPPAllIgnoringNitrogen",
          "target_names": target_names,
          "cmtnum": 6,
          "opt_run_setup": "",
          "params": ["cmax"] * 7,
          "pftnums": list(range(7)),
      }
  )


def _load_driver(target_names):
  driver = _driver(target_names)
  driver.set_seed_path(str(PARAMETER_PATH))
  driver.set_params_from_seed()
  driver.load_target_data(str(CALIBRATION_PATH))
  driver.setup_outputs(target_names)
  return driver


def test_observed_and_parameter_vectors_preserve_target_order():
  driver = _load_driver(["GPPAllIgnoringNitrogen", "VegCarbon"])

  flat_targets = driver.observed_vec(format="flat")
  labeled_targets = pd.DataFrame(driver.observed_vec(format="labeled"))

  assert flat_targets[:7] == [
      11.833,
      197.867,
      42.987,
      10.667,
      3.375,
      16.0,
      6.0,
  ]
  assert labeled_targets.loc[
      labeled_targets["ctname"] == "GPPAllIgnoringNitrogen", "observed"
  ].tolist() == flat_targets[:7]
  assert flat_targets[7:10] == [2.0, 4.0, 0.297]
  assert labeled_targets.loc[
      (labeled_targets["ctname"] == "VegCarbon")
      & (labeled_targets["pft"] == 0),
      "observed",
  ].tolist() == flat_targets[7:10]
  assert driver.params_vec() == [
      22.8,
      250.6,
      65.0,
      38.5,
      7.8,
      21.0,
      36.3,
  ]


def test_observed_vector_supports_soil_only_targets():
  driver = _load_driver(["CarbonShallow"])

  assert driver.observed_vec(format="flat") == [3358.0]
  assert driver.observed_vec(format="labeled") == [
      {"cmtnum": 6, "ctname": "CarbonShallow", "observed": 3358.0}
  ]
