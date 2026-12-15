"""Integration coverage for the supported basic model-run example."""

import pathlib
import subprocess

import netCDF4 as nc
import pytest

import pyddt.util.runmask
import pyddt.util.setup_working_directory as swd
from pyddt.util.test_data import ensure_bundle


REPO_ROOT = pathlib.Path(__file__).resolve().parents[2]
BUNDLE_LOCK = REPO_ROOT / "testing-data" / "bundle-lock.json"


def test_basic_model_run_example(bundle_input_directory, tmp_path):
    """Run the documented short example through the model executable."""
    run_directory = tmp_path / "basic-model-run"
    swd.cmdline_run(
        swd.cmdline_parse(
            [
                "--force",
                "--input-data-path",
                str(bundle_input_directory),
                str(run_directory),
            ]
        )
    )
    pyddt.util.runmask.cmdline_run(
        pyddt.util.runmask.cmdline_parse(
            [
                "--reset",
                "--yx",
                "1",
                "1",
                str(run_directory / "run-mask.nc"),
            ]
        )
    )

    result = subprocess.run(
        [
            "dvmdostem",
            "--force-cmt",
            "5",
            "-p",
            "1",
            "-e",
            "1",
            "-s",
            "1",
            "-t",
            "1",
            "-n",
            "1",
            "-l",
            "monitor",
        ],
        cwd=str(run_directory),
        text=True,
        capture_output=True,
    )

    assert result.returncode == 0, result.stdout + result.stderr
    status_file = run_directory / "output" / "run_status.nc"
    assert status_file.exists()
    with nc.Dataset(status_file) as dataset:
        assert dataset.variables["run_status"][1, 1] == 100


@pytest.fixture(scope="session")
def bundle_input_directory():
    """Fetch the locked bundle and return its model-input directory."""
    bundle_directory = ensure_bundle(BUNDLE_LOCK)
    input_directory = bundle_directory / "data" / "apex_2km_buffer"
    assert input_directory.is_dir()
    return input_directory
