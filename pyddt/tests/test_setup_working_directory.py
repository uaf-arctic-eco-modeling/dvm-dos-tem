import pathlib

import netCDF4 as nc
import pytest

import pyddt.util.param as param
import pyddt.util.setup_working_directory as swd
from pyddt.util.test_data import ensure_bundle


REPO_ROOT = pathlib.Path(__file__).resolve().parents[2]
BUNDLE_LOCK = REPO_ROOT / "testing-data" / "bundle-lock.json"
SEEDED_PARAMETERS = (
    REPO_ROOT
    / "pyddt"
    / "tests"
    / "fixtures"
    / "setup_working_directory"
    / "parameters"
    / "single_cmt"
)


@pytest.fixture(scope="session")
def bundle_input_directory():
    bundle_directory = ensure_bundle(BUNDLE_LOCK)
    input_directory = bundle_directory / "data" / "apex_2km_buffer"
    assert input_directory.is_dir()
    return input_directory


def _setup_run(run_directory, input_directory, *extra_arguments):
    arguments = [
        "--input-data-path",
        str(input_directory),
    ]
    arguments.extend(extra_arguments)
    arguments.append(str(run_directory))
    return swd.cmdline_entry(arguments)


def test_setup_working_directory_creates_a_reusable_run_workspace(
    tmp_path, bundle_input_directory
):
    run_directory = tmp_path / "model-run"

    _setup_run(run_directory, bundle_input_directory)

    assert (run_directory / "config" / "config.js").is_file()
    assert (run_directory / "run-mask.nc").is_file()
    assert (run_directory / "parameters" / "cmt_calparbgc.txt").is_file()
    with nc.Dataset(run_directory / "run-mask.nc") as dataset:
        assert dataset.variables["run"][:].max() >= 0


def test_setup_working_directory_requires_force_for_existing_workspace(
    tmp_path, bundle_input_directory
):
    run_directory = tmp_path / "model-run"
    _setup_run(run_directory, bundle_input_directory)

    with pytest.raises(FileExistsError):
        _setup_run(run_directory, bundle_input_directory)


def test_setup_working_directory_accepts_a_seed_parameter_directory(
    tmp_path, bundle_input_directory
):
    run_directory = tmp_path / "seeded-model-run"

    _setup_run(
        run_directory,
        bundle_input_directory,
        "--force",
        "--seed-parameters",
        str(SEEDED_PARAMETERS),
    )

    cmts, repeats = param.get_CMTs_in_file(
        str(run_directory / "parameters" / "cmt_calparbgc.txt")
    )
    assert repeats == []
    assert cmts == [
        {
            "cmtkey": "CMT01",
            "cmtnum": 1,
            "cmtname": "Boreal Black Spruce",
            "cmtcomment": "6/29/20 boreal black spruce with Murphy Dome climate",
        }
    ]
