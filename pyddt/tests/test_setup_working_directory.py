import pathlib
from contextlib import redirect_stderr
from io import StringIO

import commentjson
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


def test_setup_working_directory_parses_ssp_filenames():
    for filename in ("ssp245.nc", "SSP2_4_5.nc", "ssp2-4.5.nc"):
        assert swd.input_ssp(filename) == "245"
    assert swd.input_ssp("projected-co2.nc") is None


def test_setup_working_directory_selects_scenario_inputs_with_fallbacks(tmp_path):
    mismatch = tmp_path / "projected-ssp1_2_6-co2.nc"
    mismatch.touch()
    warnings = StringIO()
    with redirect_stderr(warnings):
        result = swd.pick_input_file(
            tmp_path,
            [("projected", "co2")],
            "projected-co2.nc",
            "projected CO2",
            scenario="245",
        )
    assert result == str(tmp_path / "projected-co2.nc")
    assert "matching SSP245" in warnings.getvalue()

    unlabeled = tmp_path / "projected-co2.nc"
    unlabeled.touch()
    warnings = StringIO()
    with redirect_stderr(warnings):
        result = swd.pick_input_file(
            tmp_path,
            [("projected", "co2")],
            "projected-co2.nc",
            "projected CO2",
            scenario="245",
        )
    assert result == str(unlabeled)
    assert "scenario cannot be verified" in warnings.getvalue()

    matching = tmp_path / "projected-ssp245-co2.nc"
    matching.touch()
    result = swd.pick_input_file(
        tmp_path,
        [("projected", "co2")],
        "projected-co2.nc",
        "projected CO2",
        scenario="245",
    )
    assert result == str(matching)


def test_setup_working_directory_matches_projected_scenarios(tmp_path):
    input_directory = REPO_ROOT / "demo-data" / "crujra-v2.5_cmip6_EML_4x3"
    run_directory = tmp_path / "work"

    swd.cmdline_entry([
        "--input-data-path",
        str(input_directory),
        "--no-cal-targets",
        str(run_directory),
    ])

    with (run_directory / "config" / "config.js").open(encoding="utf-8") as config_file:
        config = commentjson.load(config_file)

    assert "ssp245" in config["IO"]["proj_climate_file"].lower()
    assert "ssp2_4_5" in config["IO"]["proj_co2_file"].lower()


def test_setup_working_directory_copies_matching_scenario_inputs(tmp_path):
    input_directory = tmp_path / "source"
    input_directory.mkdir()
    for filename in (
        "run-mask.nc",
        "projected-ssp245-climate.nc",
        "projected-ssp1_2_6-co2.nc",
        "projected-ssp2_4_5-co2.nc",
    ):
        (input_directory / filename).touch()
    run_directory = tmp_path / "work"

    with redirect_stderr(StringIO()):
        swd.cmdline_entry([
            "--input-data-path",
            str(input_directory),
            "--copy-inputs",
            "--no-cal-targets",
            str(run_directory),
        ])

    with (run_directory / "config" / "config.js").open(encoding="utf-8") as config_file:
        config = commentjson.load(config_file)
    assert config["IO"]["proj_climate_file"] == "inputs/source/projected-ssp245-climate.nc"
    assert config["IO"]["proj_co2_file"] == "inputs/source/projected-ssp2_4_5-co2.nc"
