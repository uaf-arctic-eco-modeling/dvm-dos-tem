import os

import pytest

import pyddt.util.general as general


def test_breakdown_outfile_name_returns_output_parts(tmp_path):
    output_file = tmp_path / "ALD_yearly_sc.nc"

    path_prefix, varname, timeres, stage = (
        general.breakdown_outfile_name(output_file)
    )

    assert path_prefix == os.path.realpath(str(tmp_path))
    assert (varname, timeres, stage) == ("ALD", "yearly", "sc")


@pytest.mark.parametrize(
    "filename, message",
    [
        ("ALD_sc.nc", "not enough values to unpack"),
        ("ALD_yearly_l_sc.nc", "too many values to unpack"),
    ],
)
def test_breakdown_outfile_name_rejects_malformed_names(filename, message):
    with pytest.raises(ValueError, match=message):
        general.breakdown_outfile_name("/work/output/" + filename)
