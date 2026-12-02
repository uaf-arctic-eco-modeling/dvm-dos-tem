import netCDF4 as nc
import numpy as np

import pyddt.util.runmask as runmask


def _write_runmask(path):
    with nc.Dataset(path, "w") as dataset:
        dataset.createDimension("Y", 4)
        dataset.createDimension("X", 4)
        variable = dataset.createVariable("run", "i8", ("Y", "X"))
        variable[:] = 1


def _read_run_values(path):
    with nc.Dataset(path) as dataset:
        return dataset.variables["run"][:]


def test_runmask_commands_modify_and_display_enabled_cells(tmp_path, capsys):
    runmask_path = tmp_path / "run-mask.nc"
    _write_runmask(runmask_path)

    assert runmask.cmdline_run(
        runmask.cmdline_parse(["--reset", str(runmask_path)])
    ) == 0
    assert runmask.cmdline_run(
        runmask.cmdline_parse(["--yx", "0", "0", str(runmask_path)])
    ) == 0
    assert runmask.cmdline_run(
        runmask.cmdline_parse(["--yx", "1", "1", str(runmask_path)])
    ) == 0

    values = _read_run_values(runmask_path)
    assert np.count_nonzero(values) == 2
    assert values[0, 0] == 1
    assert values[1, 1] == 1

    runmask.show_mask(str(runmask_path), "Just a note")
    output = capsys.readouterr().out
    assert "========== Just a note" in output
    assert "origin is the upper" in output
    assert "[[1 0 0 0]" in output

    assert runmask.cmdline_run(
        runmask.cmdline_parse(["--reset", str(runmask_path)])
    ) == 0
    assert np.count_nonzero(_read_run_values(runmask_path)) == 0
