import pathlib
import shutil

import pytest

import pyddt.util.param as param


REPO_ROOT = pathlib.Path(__file__).resolve().parents[2]
PARAMETERS = REPO_ROOT / "parameters"
CALPARBGC = PARAMETERS / "cmt_calparbgc.txt"


def test_parameter_file_lists_known_community_types():
    cmts, repeats = param.get_CMTs_in_file(str(CALPARBGC))

    assert repeats == []
    assert [(cmt["cmtnum"], cmt["cmtname"]) for cmt in cmts[:3]] == [
        (0, "BARE GROUND OPEN WATER SNOW AND ICE"),
        (1, "Boreal Black Spruce"),
        (2, "Boreal White Spruce Forest"),
    ]


def test_parameter_lookup_indexes_all_parameter_files():
    lookup = param.build_param_lookup(str(PARAMETERS))

    assert {pathlib.Path(path).name for path in lookup} == {
        "cmt_bgcsoil.txt",
        "cmt_bgcvegetation.txt",
        "cmt_calparbgc.txt",
        "cmt_dimground.txt",
        "cmt_dimvegetation.txt",
        "cmt_envcanopy.txt",
        "cmt_envground.txt",
        "cmt_firepar.txt",
    }


def test_parameter_helper_lists_parameters(tmp_path):
    parameter_directory = tmp_path / "parameters"
    parameter_directory.mkdir()
    shutil.copy(CALPARBGC, parameter_directory / CALPARBGC.name)

    helper = param.ParamUtilSpeedHelper(str(parameter_directory))
    listing = helper.list_params(cmtnum=5, pftnum=1)

    assert "CMT5 PFT1" in listing
    assert "cmax" in listing


def test_parameter_files_use_consistent_community_type_numbers_and_names():
    parameter_files = sorted(PARAMETERS.glob("cmt_*.txt"))
    expected_numbers = [
        0, 1, 2, 3, 4, 5, 6, 7, 12, 13, 14, 15, 20, 21, 31, 44,
        50, 51, 52, 55, 56, 57, 60, 65, 66, 67, 69, 70, 71, 73, 74,
        75, 76, 82, 90, 92, 93,
    ]

    for parameter_file in parameter_files:
        cmts, repeats = param.get_CMTs_in_file(str(parameter_file))
        assert repeats == []
        assert [cmt["cmtnum"] for cmt in cmts] == expected_numbers

    for cmt_number in [0, 1, 2, 3, 4, 5, 6, 7, 12, 20, 21, 31, 44]:
        names = {
            param.cmtdatablock2dict(
                param.get_CMT_datablock(str(parameter_file), cmt_number)
            )["cmtname"]
            for parameter_file in parameter_files
        }
        assert len(names) == 1


@pytest.mark.parametrize(
    "value, expected, kwargs",
    [
        ("   34.56", "     34.5600 ", {}),
        ("  0.00000000056", "   5.600e-10 ", {}),
        (" 40.0000000", "     40.0000 ", {}),
        ("  04000.00000", "   4000.0000 ", {}),
        (50.23, "     50.2300 ", {}),
        ("  0000050.340500", "     50.3405 ", {"n": 7}),
        ("0", "      0.0000 ", {}),
        ("0.000", "      0.0000 ", {}),
    ],
)
def test_smart_format_uses_stable_parameter_format(value, expected, kwargs):
    assert param.smart_format(value, **kwargs) == expected


def test_smart_format_rejects_non_numeric_values():
    with pytest.raises(ValueError, match="could not convert string to float"):
        param.smart_format("0.00not a number0")


@pytest.mark.parametrize(
    "cmt_number, expected_name",
    [
        (0, "BARE GROUND OPEN WATER SNOW AND ICE"),
        (1, "Boreal Black Spruce"),
    ],
)
def test_cmt_data_block_preserves_names_and_comments(cmt_number, expected_name):
    data = param.cmtdatablock2dict(
        param.get_CMT_datablock(str(CALPARBGC), cmt_number)
    )

    assert data["cmtname"] == expected_name
    assert "comment" in data


def test_cmt_data_block_preserves_comments_for_pft_and_non_pft_files():
    calpar_data = param.cmtdatablock2dict(
        param.get_CMT_datablock(str(CALPARBGC), 0)
    )
    dimground_data = param.cmtdatablock2dict(
        param.get_CMT_datablock(str(PARAMETERS / "cmt_dimground.txt"), 0)
    )

    assert calpar_data["comment"] == "##THESE ARE JUNK VALUES###"
    assert dimground_data["comment"] == ""

    calpar_cmt01 = param.cmtdatablock2dict(
        param.get_CMT_datablock(str(CALPARBGC), 1)
    )
    dimground_cmt01 = param.cmtdatablock2dict(
        param.get_CMT_datablock(str(PARAMETERS / "cmt_dimground.txt"), 1)
    )
    assert calpar_cmt01["comment"] == (
        "6/29/20 boreal black spruce with Murphy Dome climate"
    )
    assert dimground_cmt01["comment"] == (
        "JSC 6/18/20  JSC based Melvin et al. 2015 and Ruess et al. "
        "1996. Calibrated for Murphy Dome."
    )


def test_report_cmt_names_command_prints_matching_community_type(capsys):
    assert param.cmdline_entry(["--report-cmt-names", str(PARAMETERS), "5"]) == 0

    output = capsys.readouterr().out
    assert "CMT05" in output
    assert "Tussock Tundra" in output


def test_extract_cmt_command_writes_only_requested_community_type(
    tmp_path, capsys
):
    destination = tmp_path / "extracted"

    assert param.cmdline_entry(
        ["--extract-cmt", str(PARAMETERS), "cmt04", str(destination)]
    ) == 0

    extracted = destination / "CMT04"
    assert extracted.is_dir()
    assert {
        path.name for path in extracted.iterdir()
    } == {path.name for path in PARAMETERS.glob("cmt_*.txt")}

    assert param.cmdline_entry(
        ["--report-cmt-names", str(extracted), "1"]
    ) == 0
    output = capsys.readouterr().out
    assert sum("n/a   n/a" in line for line in output.splitlines()) == 8
