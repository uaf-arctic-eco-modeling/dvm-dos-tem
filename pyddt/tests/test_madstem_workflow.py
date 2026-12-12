"""Integration tests for the MadsTEMDriver model-run workflow."""

from pathlib import Path
import math

import pytest

from pyddt.drivers.madstem import MadsTEMDriver
from pyddt.util.test_data import ensure_bundle


REPO_ROOT = Path(__file__).resolve().parents[2]
BUNDLE_LOCK = REPO_ROOT / "testing-data" / "bundle-lock.json"
PARAMETER_PATH = REPO_ROOT / "parameters"
CALIBRATION_PATH = REPO_ROOT / "pyddt/src/pyddt/calibration"


@pytest.fixture(scope="session")
def bundle_input_directory():
  """Fetch the locked bundle and return its model-input directory."""
  bundle_directory = ensure_bundle(BUNDLE_LOCK)
  input_directory = bundle_directory / "data" / "apex_2km_buffer"
  assert input_directory.is_dir()
  return input_directory


def _driver(bundle_input_directory, work_dir, target_names):
  driver = MadsTEMDriver(
      {
          "work_dir": str(work_dir),
          "site": str(bundle_input_directory),
          "PXx": 1,
          "PXy": 1,
          "calib_mode": "GPPAllIgnoringNitrogen",
          "target_names": target_names,
          "cmtnum": 6,
          "opt_run_setup": "--pr-yrs 1 --eq-yrs 10 --sp-yrs 0 --tr-yrs 0 --sc-yrs 0",
          "params": ["cmax"] * 7,
          "pftnums": list(range(7)),
      }
  )
  driver.set_seed_path(str(PARAMETER_PATH))
  driver.set_params_from_seed()
  driver.load_target_data(str(CALIBRATION_PATH))
  driver.setup_outputs(target_names)
  return driver


@pytest.mark.parametrize(
    "target_names, expected_count",
    [
        (["GPPAllIgnoringNitrogen", "MossDeathC", "VegCarbon"], 20),
        (["CarbonShallow"], 1),
    ],
)
def test_driver_runs_and_gathers_requested_targets(
    bundle_input_directory, tmp_path, target_names, expected_count
):
  driver = _driver(
      bundle_input_directory,
      tmp_path / "madstem",
      target_names,
  )

  driver.setup_run_dir()
  driver.run()
  outputs = driver.gather_model_outputs()

  assert len(outputs) == expected_count
  assert {output["cmt"] for output in outputs} == {"CMT06"}
  assert {output["ctname"] for output in outputs} == set(target_names)
  for output in outputs:
    assert math.isfinite(output["value"])
    assert math.isfinite(output["truth"])

  if target_names == ["GPPAllIgnoringNitrogen", "MossDeathC", "VegCarbon"]:
    moss_output = next(
        output for output in outputs if output["ctname"] == "MossDeathC"
    )
    assert moss_output["truth"] == pytest.approx(178.0)
    assert "pft" not in moss_output
    assert "cmprt" not in moss_output
    gpp_outputs = [
        output for output in outputs
        if output["ctname"] == "GPPAllIgnoringNitrogen"
    ]
    assert [output["pft"] for output in gpp_outputs] == list(range(7))
    vegcarbon_outputs = [
        output for output in outputs if output["ctname"] == "VegCarbon"
    ]
    assert [
        (output["pft"], output["cmprt"]) for output in vegcarbon_outputs
    ] == [
        (0, "Leaf"),
        (0, "Stem"),
        (0, "Root"),
        (1, "Leaf"),
        (1, "Root"),
        (2, "Leaf"),
        (2, "Root"),
        (3, "Leaf"),
        (3, "Root"),
        (4, "Leaf"),
        (5, "Leaf"),
        (6, "Leaf"),
    ]
