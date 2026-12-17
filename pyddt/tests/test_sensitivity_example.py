"""Integration coverage for the documented Sensitivity example."""

import os
from pathlib import Path
import subprocess
import sys


REPO_ROOT = Path(__file__).resolve().parents[2]
EXAMPLE = REPO_ROOT / "pyddt" / "examples" / "sensitivity_analysis.py"
BUNDLE_LOCK = REPO_ROOT / "testing-data" / "bundle-lock.json"


def test_sensitivity_example_prepares_experiment(tmp_path):
  """Run the documented setup-only command and verify its artifacts."""
  work_directory = tmp_path / "sensitivity-example"
  environment = os.environ.copy()
  source_directory = str(REPO_ROOT / "pyddt" / "src")
  environment["PYTHONPATH"] = os.pathsep.join(
      filter(None, [source_directory, environment.get("PYTHONPATH")])
  )

  result = subprocess.run(
      [
          sys.executable,
          str(EXAMPLE),
          "--bundle-lock",
          str(BUNDLE_LOCK),
          "--work-dir",
          str(work_directory),
          "--samples",
          "1",
      ],
      cwd=str(REPO_ROOT),
      env=environment,
      capture_output=True,
      text=True,
  )

  assert result.returncode == 0, result.stdout + result.stderr
  assert "Model execution skipped" in result.stdout
  assert (work_directory / "initial_params_run_dir").is_dir()
  assert (work_directory / "sample_000000000").is_dir()
  assert (work_directory / "sample_matrix.csv").is_file()
  assert (work_directory / "param_props.csv").is_file()
  assert (work_directory / "info.txt").is_file()
  assert (work_directory / "sample_matrix_distributions.png").is_file()
