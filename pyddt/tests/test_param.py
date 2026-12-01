import pathlib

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


@pytest.mark.parametrize(
    "value, expected",
    [
        ("   34.56", "     34.5600 "),
        ("  0.00000000056", "   5.600e-10 "),
        ("0", "      0.0000 "),
    ],
)
def test_smart_format_uses_stable_parameter_format(value, expected):
    assert param.smart_format(value) == expected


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
