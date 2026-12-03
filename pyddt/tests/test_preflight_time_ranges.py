import json
from datetime import datetime

import netCDF4 as nc

from pyddt.util import preflight


def _write_years(path, years):
    with nc.Dataset(path, "w") as dataset:
        dataset.createDimension("year", len(years))
        coordinate = dataset.createVariable("year", "i4", ("year",))
        coordinate[:] = years


def test_preflight_accepts_contiguous_historical_and_projected_years(tmp_path):
    _write_years(tmp_path / "historic.nc", [2022, 2023])
    _write_years(tmp_path / "projected.nc", [2024, 2025])
    config = {
        "IO": {
            "co2_file": "historic.nc",
            "proj_co2_file": "projected.nc",
        }
    }

    assert preflight.check_input_time_ranges(tmp_path, config) == []


def test_preflight_reports_noncontiguous_projected_years(tmp_path):
    _write_years(tmp_path / "historic.nc", [2022, 2023])
    _write_years(tmp_path / "projected.nc", [2025, 2026])
    config = {
        "IO": {
            "co2_file": "historic.nc",
            "proj_co2_file": "projected.nc",
        }
    }

    issues = preflight.check_input_time_ranges(tmp_path, config)

    assert len(issues) == 1
    assert issues[0].status == preflight.ERROR
    assert "not contiguous" in issues[0].message


def test_preflight_command_reports_time_range_errors(tmp_path, capsys):
    for directory in ("calibration", "config", "parameters", "output"):
        (tmp_path / directory).mkdir()
    (tmp_path / "run-mask.nc").touch()
    (tmp_path / "config" / "output_spec.csv").touch()
    (tmp_path / "config" / "config.js").write_text(
        json.dumps({"IO": {"co2_file": "historic.nc", "proj_co2_file": "projected.nc"}})
    )
    _write_years(tmp_path / "historic.nc", [2022, 2023])
    _write_years(tmp_path / "projected.nc", [2025, 2026])

    assert preflight.cmdline_entry([str(tmp_path)]) == 1
    assert "CO2 time ranges are not contiguous" in capsys.readouterr().out


def test_preflight_supports_time_coordinates_with_different_origins(tmp_path):
    def write_dates(path, dates, calendar):
        units = "days since 1901-01-01"
        with nc.Dataset(path, "w") as dataset:
            dataset.createDimension("time", len(dates))
            coordinate = dataset.createVariable("time", "f8", ("time",))
            coordinate.units = units
            coordinate.calendar = calendar
            coordinate[:] = nc.date2num(dates, units, calendar)

    write_dates(
        tmp_path / "historic.nc",
        [datetime(2023, 12, 1)],
        "360_day",
    )
    write_dates(
        tmp_path / "projected.nc",
        [datetime(2024, 1, 1), datetime(2024, 2, 1)],
        "360_day",
    )
    config = {
        "IO": {
            "hist_climate_file": "historic.nc",
            "proj_climate_file": "projected.nc",
        }
    }

    assert preflight.check_input_time_ranges(tmp_path, config) == []
