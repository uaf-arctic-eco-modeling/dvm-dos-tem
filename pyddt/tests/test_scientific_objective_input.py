"""Scientific-objective coverage for model's climate data ingestion.

The tests compare daily output variables such as ``DRIVINGTAIR`` and
``DRIVINGNIRR`` with
independently resampled input climate for equilibrium, spinup, transient and
scenario stages, and verifes the following:
 - equlibrium should use a monthly climatology that is built from the first N
   years of the inpput historic climate
 - spinup should recycle the first N years of the historic climate data
 - transient should use the historic climate data for the corresponding years
 - scenario should use the projected climate data for the corresponding years
  - precipitation should be allocated daily and split into rain and snow using
    the independently resampled air temperature
 - all stages should be compared against the independently resampled daily
   climate derived from the monthly values

Set ``DVMDOSTEM_OBJECTIVE_PLOTS_DIR`` to write diagnostic plots without changing
the pass/fail behavior.
"""

import os
import pathlib
import subprocess

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.patches import Patch
import netCDF4 as nc
import numpy as np
import pandas as pd
import pytest
import xarray as xr
from cfunits import Units

from pyddt.util import outspec
import pyddt.util.config as config_util
import pyddt.util.runmask
import pyddt.util.setup_working_directory as swd
from pyddt.util.test_data import ensure_bundle


REPO_ROOT = pathlib.Path(__file__).resolve().parents[2]
BUNDLE_LOCK = REPO_ROOT / "testing-data" / "bundle-lock.json"
PIXEL_X = 1
PIXEL_Y = 1
BASELINE_YEARS = 30
# Number of years shown in diagnostic plot zooms; does not change model runs.
PLOT_YEARS = 8
# Number of transient years executed and compared by the objective test.
TRANSIENT_YEARS = 8
# Number of scenario years executed and compared by the objective test.
SCENARIO_YEARS = 8

CLIMATE_VARIABLES = {
    "tair": {
        "input": "tair",
        "output": "DRIVINGTAIR",
        "units": "degree_C",
        "label": "Temperature",
    },
    "nirr": {
        "input": "nirr",
        "output": "DRIVINGNIRR",
        "units": "W/m2",
        "label": "Near-infrared radiation",
    },
    "vapor_press": {
        "input": "vapor_press",
        "output": "DRIVINGVAPO",
        "units": "hPa",
        "label": "Vapor pressure",
    },
}
PRECIPITATION_OUTPUTS = {
    "rain": {
        "output": "DRIVINGRAINFALL",
        "units": "mm",
    },
    "snow": {
        "output": "DRIVINGSNOWFALL",
        "units": "mm",
    },
}
MONTH_LENGTHS = np.array(
    [31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31]
)


class ObjectiveMismatch(AssertionError):
  """Raised only when model output disagrees with the scientific oracle."""


def _monthly_to_daily(monthly_values):
  """Resample one 12-month series to 365 daily values.

  The independent oracle uses monthly timestamps at the start of each month,
  adds the following January to close the annual cycle, and linearly
  interpolates onto the 365 daily timestamps. This deliberately does not call
  the model's ``Climate::monthly2daily`` implementation.

  This resampling logic was originally transcribed from the C++ climate
  processing code and has since been amended to correct the Python oracle's
  daily indexing. The corresponding C++ indexing has not yet been corrected,
  so an objective mismatch may expose that existing model-code defect.
  """
  monthly_values = np.asarray(monthly_values, dtype=float)
  if monthly_values.shape != (12,):
    raise ValueError("monthly_values must contain exactly 12 values")

  monthly_time = pd.date_range("2001-01-01", periods=13, freq="MS")
  monthly_data = xr.DataArray(
      np.concatenate((monthly_values, [monthly_values[0]])),
      coords={"time": monthly_time},
      dims="time",
  )
  daily_time = pd.date_range("2001-01-01", periods=365, freq="D")
  return monthly_data.interp(time=daily_time).values


def _monthly_years_to_daily(monthly_values):
  """Resample consecutive monthly years to consecutive daily years.

  Each year is interpolated from its January--December values to the
  following January. This keeps the interpolation continuous at year
  boundaries instead of wrapping December back to the same year's January.

  For example, two output years require three years of monthly values and
  have this shape and flow:

  ``(36,) -> reshape(-1, 12) -> (3, 12) -> first 2 years``

  Each row is interpolated across month-start positions from ``(12,)`` plus
  the following January, producing ``(365,)``. Concatenating the two rows
  then produces ``(365,) + (365,) -> (730,)``. No monthly climatology or
  averaging occurs.
  """
  monthly_values = np.asarray(monthly_values, dtype=float).reshape(-1)
  if monthly_values.size % 12 != 0 or monthly_values.size < 24:
    raise ValueError(
        "monthly_values must contain at least two complete years"
    )

  month_starts = np.array(
      [0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365],
      dtype=float,
  )
  daily_positions = np.arange(365, dtype=float)
  years = monthly_values.reshape(-1, 12)
  daily_years = []
  for year_index in range(len(years) - 1):
    year_values = years[year_index]
    next_january = years[year_index + 1, 0]
    interpolation_values = np.concatenate(
        (year_values, np.asarray([next_january]))
    )
    daily_years.append(
        np.interp(daily_positions, month_starts, interpolation_values)
    )
  return np.concatenate(daily_years)


def _historic_climate_file(input_directory):
  matches = sorted(input_directory.glob("*historic*climate*.nc"))
  if len(matches) != 1:
    raise AssertionError(
        "Expected exactly one historic climate file, found: {}".format(matches)
    )
  return matches[0]


def _configure_daily_driving_variables(run_directory):
  """Enable all daily driving variables used by the objective tests."""
  output_spec = run_directory / "config" / "output_spec.csv"
  rows = outspec.csv_file_to_data_dict_list(output_spec)
  outspec.all_vars_off(rows)

  output_variables = {
      variable["output"] for variable in CLIMATE_VARIABLES.values()
  }
  output_variables.update(
      variable["output"] for variable in PRECIPITATION_OUTPUTS.values()
  )
  found_variables = set()
  for row in rows:
    if row["Name"] in output_variables:
      row["Daily"] = "d"
      found_variables.add(row["Name"])

  missing_variables = output_variables - found_variables
  if missing_variables:
    raise AssertionError(
        "Missing driving variables from output specification: {}".format(
            sorted(missing_variables)
        )
    )

  outspec.write_data_to_csv(rows, output_spec)


def _setup_run(tmp_path, bundle_input_directory):
  run_directory = tmp_path / "climate-driving"
  swd.cmdline_run(
      swd.cmdline_parse([
          "--force",
          "--input-data-path",
          str(bundle_input_directory),
          str(run_directory),
      ])
  )
  pyddt.util.runmask.cmdline_run(
      pyddt.util.runmask.cmdline_parse([
          "--reset",
          "--yx",
          str(PIXEL_Y),
          str(PIXEL_X),
          str(run_directory / "run-mask.nc"),
      ])
  )
  _configure_daily_driving_variables(run_directory)
  return run_directory


def _run_stage(
    run_directory, output_directory, arguments, output_flag
):
  config_file = run_directory / "config" / "config.js"
  config_util.set_config_value(
      config_file, "IO.output_dir", str(output_directory), verbose=False
  )
  config_util.set_config_value(
      config_file, "IO.{}".format(output_flag), 1, verbose=False
  )

  result = subprocess.run(
      [
          "dvmdostem",
          "-f",
          str(config_file),
          "-l",
          "disabled",
      ] + arguments,
      cwd=str(run_directory),
      text=True,
      capture_output=True,
  )
  assert result.returncode == 0, result.stdout + result.stderr
  return pathlib.Path(output_directory)


def _run_equilibrium(run_directory):
  return _run_stage(
      run_directory,
      run_directory / "output",
      ["-p", "20", "-e", "100", "-s", "0", "-t", "0", "-n", "0"],
      "output_nc_eq",
  )


def _run_spinup(run_directory):
  return _run_stage(
      run_directory,
      run_directory / "output_spinup",
      ["-p", "2", "-e", "2", "-s", "70", "-t", "0", "-n", "0"],
      "output_nc_sp",
  )


def _run_transient(run_directory):
  return _run_stage(
      run_directory,
      run_directory / "output_transient",
      ["-p", "2", "-e", "2", "-s", "2", "-t", str(TRANSIENT_YEARS),
       "-n", "0"],
      "output_nc_tr",
  )


def _run_scenario(run_directory):
  return _run_stage(
      run_directory,
      run_directory / "output_scenario",
      ["-p", "2", "-e", "2", "-s", "2", "-t", "2",
       "-n", str(SCENARIO_YEARS)],
      "output_nc_sc",
  )


def _daily_output_file(output_directory, stage, climate_variable):
  output_variable = CLIMATE_VARIABLES[climate_variable]["output"]
  return output_directory / "{}_daily_{}.nc".format(output_variable, stage)


def _read_daily_output(output_directory, stage, climate_variable):
  """Read and validate one driving variable from a shared stage output."""
  variable = CLIMATE_VARIABLES[climate_variable]
  return _read_daily_output_variable(
      output_directory,
      stage,
      variable["output"],
      variable["units"],
  )


def _read_daily_output_variable(
    output_directory, stage, output_variable, expected_units
):
  """Read and validate one daily output variable from a shared stage output."""
  output_file = output_directory / "{}_daily_{}.nc".format(
      output_variable, stage
  )
  assert output_file.exists()
  with nc.Dataset(output_file) as dataset:
    _assert_output_units(dataset, output_variable, expected_units)
    return np.asarray(
        dataset.variables[output_variable][:, PIXEL_Y, PIXEL_X]
    )


def _projected_climate_file(run_directory):
  config_file = run_directory / "config" / "config.js"
  config = config_util.load_config(config_file)
  input_file = pathlib.Path(config["IO"]["proj_climate_file"])
  if not input_file.is_file():
    raise AssertionError("Projected climate file does not exist: {}".format(
        input_file
    ))
  return input_file


def _assert_unit_equivalence(actual_units, expected_units, variable_name):
  """Require two unit strings to be physically equivalent via UDUNITS."""
  try:
    equivalent = Units(actual_units).equivalent(Units(expected_units))
  except (TypeError, ValueError) as exc:
    raise AssertionError(
        "Could not parse units for {}: {!r} and {!r}".format(
            variable_name, actual_units, expected_units
        )
    ) from exc

  assert equivalent, "{} uses units {!r}, expected equivalent to {!r}".format(
      variable_name, actual_units, expected_units
  )


def _assert_units(dataset, variable_name, expected_units):
  """Require a variable's metadata to use the expected physical units."""
  actual_units = dataset[variable_name].attrs.get("units")
  assert actual_units is not None, "{} has no units attribute".format(
      variable_name
  )
  _assert_unit_equivalence(
      actual_units, expected_units, variable_name
  )


def _assert_output_units(dataset, variable_name, expected_units):
  """Require a NetCDF output variable to use the expected physical units."""
  actual_units = getattr(dataset.variables[variable_name], "units", None)
  assert actual_units is not None, "{} has no units attribute".format(
      variable_name
  )
  _assert_unit_equivalence(
      actual_units, expected_units, variable_name
  )


def _read_input_values(dataset, input_variable, output_units):
  """Read one input variable and convert it to the requested output units."""
  _assert_units(dataset, input_variable, output_units)
  input_units = dataset[input_variable].attrs["units"]
  try:
    values = Units.conform(
        dataset[input_variable].isel(x=PIXEL_X, y=PIXEL_Y).values,
        Units(input_units),
        Units(output_units),
    )
  except (TypeError, ValueError) as exc:
    raise AssertionError(
        "Could not convert {} from {!r} to {!r}".format(
            input_variable, input_units, output_units
        )
    ) from exc
  return np.asarray(values)


def _read_climate_values(dataset, climate_variable):
  """Read one climate input variable in its output variable's units."""
  variable = CLIMATE_VARIABLES[climate_variable]
  return _read_input_values(
      dataset, variable["input"], variable["units"]
  )


def _monthly_precipitation_to_daily(monthly_temperature, monthly_precip):
  """Independently reproduce the model's daily precipitation allocation.

  The model allocates each monthly precipitation total to event-duration
  slots using the Willmott/Qianlai algorithm before applying the rain/snow
  temperature split. This was originally transcribed from the C++
  implementation, but the Python version has been amended to use correct
  zero-based daily indexing. The C++ implementation is expected to retain the
  corresponding one-based indexing defect until it is fixed separately.


    for each month:

        get month length
        convert precipitation from millimeters to inches

        choose event counts based on precipitation amount and temperature:
            - base events
            - temperature/rain events
            - snow events

        assign durations:
            - snow event duration = 0.635 days
            - rain event duration = 1.778 days
            - remaining duration is calculated from the monthly total

        divide the month into evenly spaced event groups

        create an array of event durations:
            - place the calculated duration at the end of each event group
            - give the first temperature group any leftover days

        normalize the active event durations so that:
            sum(daily precipitation) == monthly precipitation

        append the resulting daily precipitation array

    concatenate all 12 monthly arrays

    Important details:

    • It does not decide rain versus snow. That happens afterward in _split_precipitation_by_temperature.
    • The monthly precipitation total is preserved by distributing it proportionally over the generated event-duration slots.
    • Months with more precipitation produce more event groups and generally more frequent precipitation events.
    • The algorithm is a direct transcription of the model’s C++ event-allocation logic, including its thresholds and event ordering.

  """
  monthly_temperature = np.asarray(monthly_temperature, dtype=float)
  monthly_precip = np.asarray(monthly_precip, dtype=float)
  if monthly_temperature.shape != (12,) or monthly_precip.shape != (12,):
    raise ValueError("monthly temperature and precipitation must have 12 values")

  daily_precipitation = []
  for month_index, (temperature, precipitation) in enumerate(
      zip(monthly_temperature, monthly_precip)
  ):
    days = int(MONTH_LENGTHS[month_index])
    precip_inches = precipitation / 10.0 / 2.54
    rain_duration = 1.778
    snow_duration = 0.635
    event_rate = 0.5

    if temperature <= 0.0:
      if precip_inches <= 1.0:
        base_events, temperature_events, snow_events = 1.0, 0.0, 1.0
      else:
        base_events, temperature_events, snow_events = 1.0, 1.0, 1.0
    elif precip_inches <= 1.0:
      base_events, temperature_events, snow_events = 1.0, 0.0, 1.0
    elif precip_inches <= 2.5:
      base_events, temperature_events, snow_events = 1.0, 1.0, 1.0
    elif precip_inches <= 4.0:
      base_events, snow_events = 1.0, 4.0
      temperature_events = 1.0 if precip_inches < 3.7 else 2.0
    elif precip_inches <= 5.0:
      base_events, snow_events = 1.0, 4.0
      temperature_events = 1.0 if precip_inches < 4.43 else 2.0
    elif precip_inches <= 7.0:
      base_events, snow_events = 2.0, 4.0
      temperature_events = 1.0 if precip_inches < 5.65 else 2.0
    elif precip_inches <= 9.0:
      base_events, snow_events = 2.0, 6.0
      temperature_events = 3.0 if precip_inches < 8.21 else 4.0
    elif precip_inches <= 11.0:
      base_events, snow_events = 3.0, 6.0
      temperature_events = 4.0 if precip_inches < 10.0 else 5.0
    else:
      base_events, snow_events = 4.0, 7.0
      temperature_events = 4.0 if precip_inches < 13.0 else 5.0

    base_duration = snow_duration * snow_events
    temperature_duration = rain_duration * temperature_events
    remainder = (precip_inches * 2.54 - base_duration -
                 rain_duration * temperature_events) / base_events
    remainder_duration = remainder / event_rate
    remainder_duration = max(remainder_duration, 0.01)

    total_events = int(base_events + temperature_events)
    events_per_group = days // total_events
    extra_events = days - total_events * events_per_group
    daily_durations = np.zeros(days)
    event_index = 0
    for group_index in range(1, total_events + 1):
      if group_index <= int(base_events):
        event_count = events_per_group
        for event_index_in_group in range(1, event_count + 1):
          if event_index_in_group == event_count:
            daily_durations[event_index] = remainder_duration
          event_index += 1

      if group_index <= int(temperature_events):
        event_count = events_per_group
        if group_index == 1:
          event_count += extra_events
        for event_index_in_group in range(1, event_count + 1):
          if event_index_in_group == event_count:
            daily_durations[event_index] = rain_duration / event_rate
          event_index += 1

    active_duration = daily_durations.sum()
    if active_duration > 0.0:
      daily_precipitation.append(
          daily_durations * (precipitation / active_duration)
      )
    else:
      daily_precipitation.append(np.zeros(days))

  return np.concatenate(daily_precipitation)


def test_monthly_precipitation_to_daily_uses_zero_based_365_day_events():
  """Precipitation events occupy valid days in a no-leap 365-day year."""
  monthly_temperature = np.zeros(12)
  monthly_precip = np.zeros(12)
  monthly_precip[0] = 10.0

  daily_precipitation = _monthly_precipitation_to_daily(
      monthly_temperature, monthly_precip
  )

  assert daily_precipitation.size == 365
  assert np.flatnonzero(daily_precipitation[:31]).tolist() == [30]
  assert np.isclose(daily_precipitation[:31].sum(), 10.0)
  assert np.all(daily_precipitation[31:] == 0.0)


def _split_precipitation_by_temperature(daily_temperature, daily_precip):
  """Apply the model's Willmott split independently."""
  daily_temperature = np.asarray(daily_temperature)
  daily_precip = np.asarray(daily_precip)
  rain = np.where(daily_temperature > 0.0, daily_precip, 0.0)
  snow = np.where(daily_temperature <= 0.0, daily_precip, 0.0)
  return rain, snow


def _monthly_years_precipitation_to_daily(monthly_temperature, monthly_precip):
  """Allocate precipitation for each consecutive input year."""
  monthly_temperature = np.asarray(monthly_temperature).reshape(-1, 12)
  monthly_precip = np.asarray(monthly_precip).reshape(-1, 12)
  return np.concatenate([
      _monthly_precipitation_to_daily(temperature, precipitation)
      for temperature, precipitation in zip(
          monthly_temperature, monthly_precip
      )
  ])


def _expected_precipitation_outputs(
    monthly_temperature,
    monthly_precip,
    stage,
    output_size,
):
  """Return independently expected daily rain and snow for one stage."""
  if stage == "eq":
    monthly_temperature = monthly_temperature.reshape(-1, 12).mean(axis=0)
    monthly_precip = monthly_precip.reshape(-1, 12).mean(axis=0)
    daily_temperature = _monthly_to_daily(monthly_temperature)
    daily_precip = _monthly_precipitation_to_daily(
        monthly_temperature, monthly_precip
    )
  else:
    daily_temperature = _monthly_years_to_daily(monthly_temperature)
    daily_precip = _monthly_years_precipitation_to_daily(
        monthly_temperature[:-12], monthly_precip
    )

  rain, snow = _split_precipitation_by_temperature(
      daily_temperature, daily_precip
  )
  return np.resize(rain, output_size), np.resize(snow, output_size)


def _check_precipitation_output(
    input_file,
    output_directory,
    stage,
    precip_output,
    monthly_temperature,
    monthly_precip,
):
  """Compare one independently expected rain/snow output with the model."""
  output = PRECIPITATION_OUTPUTS[precip_output]
  actual_rain = _read_daily_output_variable(
      output_directory,
      stage,
      PRECIPITATION_OUTPUTS["rain"]["output"],
      PRECIPITATION_OUTPUTS["rain"]["units"],
  )
  actual_snow = _read_daily_output_variable(
      output_directory,
      stage,
      PRECIPITATION_OUTPUTS["snow"]["output"],
      PRECIPITATION_OUTPUTS["snow"]["units"],
  )
  with xr.open_dataset(input_file) as dataset:
    _assert_units(dataset, "precip", output["units"])
    expected_rain, expected_snow = _expected_precipitation_outputs(
        monthly_temperature,
        monthly_precip,
        stage,
        actual_rain.size,
    )

  plot_directory = os.environ.get("DVMDOSTEM_OBJECTIVE_PLOTS_DIR")
  if plot_directory and precip_output == "rain":
    plot_path = pathlib.Path(plot_directory)
    plot_path.mkdir(parents=True, exist_ok=True)
    _write_precipitation_diagnostic_plot(
        monthly_temperature,
        monthly_precip,
        actual_rain,
        actual_snow,
        expected_rain,
        expected_snow,
        plot_path / "{}-precipitation-partition.png".format(stage),
        stage,
        plot_years=1 if stage == "tr" else PLOT_YEARS,
    )

  expected_values = {
      "rain": expected_rain,
      "snow": expected_snow,
  }[precip_output]
  actual_values = {
      "rain": actual_rain,
      "snow": actual_snow,
  }[precip_output]
  if not np.allclose(actual_values, expected_values, rtol=1e-6, atol=1e-6):
    difference = np.abs(actual_values - expected_values)
    raise ObjectiveMismatch(
        "{} differs from the independently calculated precipitation "
        "partition; maximum absolute difference is {:.6g}".format(
            output["output"], np.nanmax(difference)
        )
    )


def _write_precipitation_diagnostic_plot(
    monthly_temperature,
    monthly_precip,
    actual_rain,
    actual_snow,
    expected_rain,
    expected_snow,
    path,
    stage,
    plot_years=PLOT_YEARS,
):
  """Write diagnostic plots for daily precipitation and its rain/snow split."""
  monthly_temperature = np.asarray(monthly_temperature).reshape(-1)
  monthly_precip = np.asarray(monthly_precip).reshape(-1)
  expected_temperature = (
      _monthly_to_daily(monthly_temperature.reshape(-1, 12).mean(axis=0))
      if stage == "eq"
      else _monthly_years_to_daily(monthly_temperature)
  )
  expected_temperature = np.resize(expected_temperature, actual_rain.size)
  monthly_input_temperature = monthly_temperature[:monthly_precip.size]
  monthly_input_precip = monthly_precip
  monthly_climatology_temperature = (
      monthly_temperature.reshape(-1, 12).mean(axis=0)
  )
  monthly_climatology_precip = monthly_precip.reshape(-1, 12).mean(axis=0)
  monthly_days = np.arange(monthly_input_precip.size)
  full_output_days = np.arange(actual_rain.size)
  plot_months = 24
  plot_month_lengths = np.resize(MONTH_LENGTHS, plot_months)
  zoom_days = min(int(plot_month_lengths.sum()), actual_rain.size)
  output_days = full_output_days[:zoom_days]
  zoom_actual_rain = actual_rain[:zoom_days]
  zoom_actual_snow = actual_snow[:zoom_days]
  zoom_expected_rain = expected_rain[:zoom_days]
  zoom_expected_snow = expected_snow[:zoom_days]
  zoom_expected_temperature = expected_temperature[:zoom_days]

  figure, axes = plt.subplots(
      5 if stage == "eq" else 4,
      1,
      figsize=(22, 13),
      constrained_layout=True,
      gridspec_kw={
          "height_ratios": (
              [1, 1, 0.6, 0.6, 1]
              if stage == "eq"
              else [1, 0.6, 0.6, 1]
          )
      },
  )
  figure.suptitle(
      "Pixel (x={}, y={}): {} precipitation partition".format(
          PIXEL_X, PIXEL_Y, stage
      )
  )
  temperature_axis = axes[0].twinx()
  axes[0].bar(
      monthly_days,
      monthly_input_precip,
      width=0.8 if stage == "tr" else 1.0,
      align="center",
      color="tab:blue",
      alpha=0.7,
      label="Input monthly precip",
  )
  temperature_axis.plot(
      monthly_days,
      monthly_input_temperature,
      color="tab:orange",
      linewidth=0.8,
      label="Input monthly tair",
  )
  axes[0].set(
      title="Monthly precipitation input and air temperature",
      xlabel="Input month index",
      ylabel="Precipitation (mm)",
  )
  covered_months = min(plot_months, monthly_input_precip.size)
  axes[0].axvspan(
      0,
      covered_months,
      color="0.5",
      alpha=0.15,
      label="Daily-panel range",
  )
  axes[0].text(
      covered_months / 2.0,
      0.96,
      "Daily panels cover first {} months".format(covered_months),
      transform=axes[0].get_xaxis_transform(),
      horizontalalignment="center",
      verticalalignment="top",
      color="0.25",
  )
  temperature_axis.set_ylabel("Temperature (degree C)")
  axes[0].legend(loc="upper left")
  temperature_axis.legend(loc="upper right")

  if stage == "eq":
    climatology_temperature_axis = axes[1].twinx()
    climatology_years = 2
    climatology_days = np.arange(12 * climatology_years)
    repeated_climatology_precip = np.tile(
        monthly_climatology_precip, climatology_years
    )
    repeated_climatology_temperature = np.tile(
        monthly_climatology_temperature, climatology_years
    )
    axes[1].bar(
        climatology_days,
        repeated_climatology_precip,
        width=1.0,
        color="tab:blue",
        alpha=0.7,
        label="Monthly precip climatology",
    )
    climatology_temperature_axis.plot(
        climatology_days,
        repeated_climatology_temperature,
        color="tab:orange",
        linewidth=0.8,
        label="Monthly tair climatology",
    )
    axes[1].set(
        title="Monthly precipitation climatology and air temperature",
        xlabel="Climatology month index (2 repeated years)",
        ylabel="Precipitation (mm)",
        xlim=(0, 12 * climatology_years),
        xticks=np.arange(0, 12 * (climatology_years + 1), 12),
    )
    climatology_temperature_axis.set_ylabel("Temperature (degree C)")
    axes[1].legend(loc="upper left")
    climatology_temperature_axis.legend(loc="upper right")
    precipitation_limit = max(
        np.nanmax(monthly_input_precip),
        np.nanmax(repeated_climatology_precip),
    )
    temperature_limit = (
        min(
            np.nanmin(monthly_input_temperature),
            np.nanmin(repeated_climatology_temperature),
        ),
        max(
            np.nanmax(monthly_input_temperature),
            np.nanmax(repeated_climatology_temperature),
        ),
    )
    for axis in axes[:2]:
      axis.set_ylim(0.0, precipitation_limit * 1.05)
    for axis in (temperature_axis, climatology_temperature_axis):
      axis.set_ylim(
          temperature_limit[0] - 0.05 * abs(temperature_limit[0]),
          temperature_limit[1] + 0.05 * abs(temperature_limit[1]),
      )

  expected_axis_index = 2 if stage == "eq" else 1
  actual_axis_index = expected_axis_index + 1
  difference_axis_index = actual_axis_index + 1
  bar_width = 0.8
  expected_temperature_axis = axes[expected_axis_index].twinx()
  axes[expected_axis_index].bar(
      output_days,
      zoom_expected_rain + zoom_expected_snow,
      width=bar_width,
      color="tab:green",
      alpha=0.65,
      label="Expected precipitation",
  )
  expected_temperature_axis.plot(
      output_days,
      zoom_expected_temperature,
      color="tab:orange",
      linewidth=1.0,
      label="Expected daily tair",
  )
  expected_temperature_axis.axhline(
      0.0,
      color="black",
      linestyle="--",
      linewidth=0.7,
      label="0 degree C",
  )
  axes[expected_axis_index].set(
      title="Expected daily precipitation (first {} months)".format(
          plot_months
      ),
      xlabel="Output day index",
      ylabel="Precipitation (mm)",
  )
  expected_temperature_axis.set_ylabel("Temperature (degree C)")
  axes[expected_axis_index].set_xlim(0, zoom_days)
  axes[expected_axis_index].legend()

  actual_temperature_axis = axes[actual_axis_index].twinx()
  axes[actual_axis_index].bar(
      output_days,
      zoom_actual_rain,
      width=bar_width,
      color="#003f8f",
      alpha=0.9,
      label="DRIVINGRAINFALL",
  )
  axes[actual_axis_index].bar(
      output_days,
      zoom_actual_snow,
      width=bar_width,
      bottom=zoom_actual_rain,
      color="#6ec5ff",
      alpha=0.9,
      label="DRIVINGSNOWFALL",
  )
  actual_temperature_axis.plot(
      output_days,
      zoom_expected_temperature,
      color="tab:orange",
      linewidth=1.0,
      label="Expected daily tair",
  )
  actual_temperature_axis.axhline(
      0.0,
      color="black",
      linestyle="--",
      linewidth=0.7,
      label="0 degree C",
  )
  axes[actual_axis_index].set(
      title="Modeled daily rain and snow (first {} months)".format(
          plot_months
      ),
      xlabel="Output day index",
      ylabel="Precipitation (mm)",
  )
  actual_temperature_axis.set_ylabel("Temperature (degree C)")
  axes[actual_axis_index].set_xlim(0, zoom_days)
  axes[actual_axis_index].legend()
  month_boundaries = np.cumsum(plot_month_lengths)[:-1]
  for axis in axes[expected_axis_index:actual_axis_index + 1]:
    for boundary_day in month_boundaries:
      axis.axvline(
          boundary_day,
          color="0.5",
          linewidth=0.6,
          alpha=0.3,
      )

  precipitation_difference = (
      zoom_actual_rain
      + zoom_actual_snow
      - zoom_expected_rain
      - zoom_expected_snow
  )
  axes[difference_axis_index].bar(
      output_days,
      precipitation_difference,
      width=bar_width,
      color=np.where(precipitation_difference >= 0.0, "tab:red", "tab:purple"),
      alpha=0.75,
      label="Modeled minus expected",
  )
  axes[difference_axis_index].set(
      title="Modeled minus expected daily precipitation (first {} months)"
      .format(plot_months),
      xlabel="Output day index",
      ylabel="Difference (mm)",
  )
  axes[difference_axis_index].axhline(0.0, color="black", linewidth=0.7)
  axes[difference_axis_index].set_xlim(0, zoom_days)
  difference_limit = np.nanmax(np.abs(precipitation_difference))
  difference_limit = max(difference_limit, 1.0)
  axes[difference_axis_index].set_ylim(
      -difference_limit * 1.05, difference_limit * 1.05
  )
  axes[difference_axis_index].legend(handles=[
      Patch(
          facecolor="tab:red",
          alpha=0.75,
          label="Positive difference",
      ),
      Patch(
          facecolor="tab:purple",
          alpha=0.75,
          label="Negative difference",
      ),
  ])
  for boundary_day in month_boundaries:
    axes[difference_axis_index].axvline(
        boundary_day,
        color="0.5",
        linewidth=0.6,
        alpha=0.3,
    )
  _write_daily_by_year_precipitation_heatmap(
      actual_rain,
      actual_snow,
      expected_rain,
      expected_snow,
      path.with_name("{}-daily-by-year-heatmap.png".format(path.stem)),
      stage,
  )
  figure.savefig(path)
  plt.close(figure)


def _daily_to_years(daily_values):
  """Arrange a daily series into rows of 365-day years."""
  daily_values = np.asarray(daily_values)
  year_count = int(np.ceil(daily_values.size / 365.0))
  yearly_values = np.full((year_count, 365), np.nan)
  for year_index in range(year_count):
    start = year_index * 365
    end = min(start + 365, daily_values.size)
    yearly_values[year_index, :end - start] = daily_values[start:end]
  return yearly_values


def _write_daily_by_year_precipitation_heatmap(
    actual_rain,
    actual_snow,
    expected_rain,
    expected_snow,
    path,
    stage,
):
  """Write daily precipitation heatmaps with years as columns."""
  expected_daily = np.asarray(expected_rain) + np.asarray(expected_snow)
  actual_rain = np.asarray(actual_rain)
  actual_snow = np.asarray(actual_snow)
  actual_daily = actual_rain + actual_snow
  expected_yearly = _daily_to_years(expected_daily)
  actual_rain_yearly = _daily_to_years(actual_rain)
  actual_snow_yearly = _daily_to_years(actual_snow)
  actual_yearly = _daily_to_years(actual_daily)
  difference_yearly = actual_yearly - expected_yearly
  maximum_precipitation = np.nanmax(
      np.vstack([
          expected_yearly,
          actual_rain_yearly,
          actual_snow_yearly,
          actual_yearly,
      ])
  )
  difference_limit = np.nanmax(np.abs(difference_yearly))
  month_boundaries = np.cumsum(MONTH_LENGTHS)[:-1]
  year_count = expected_yearly.shape[0]

  figure, axes = plt.subplots(
      1,
      5,
      figsize=(30, 10),
      sharey=True,
      constrained_layout=True,
      gridspec_kw={"width_ratios": [1, 0.5, 0.5, 1, 1]},
  )
  figure.suptitle(
      "Pixel (x={}, y={}): {} daily precipitation by year and day".format(
          PIXEL_X, PIXEL_Y, stage
      )
  )
  precipitation_limit = (
      maximum_precipitation if maximum_precipitation > 0.0 else 1.0
  )
  heatmap_definitions = [
      (
          expected_yearly,
          "Expected total",
          "YlGnBu",
          0.0,
          precipitation_limit,
          "Precipitation (mm)",
      ),
      (
          actual_rain_yearly,
          "Modeled rain",
          "Blues",
          0.0,
          precipitation_limit,
          "Rain (mm)",
      ),
      (
          actual_snow_yearly,
          "Modeled snow",
          "Purples",
          0.0,
          precipitation_limit,
          "Snow (mm)",
      ),
      (
          actual_yearly,
          "Modeled total",
          "YlGnBu",
          0.0,
          precipitation_limit,
          "Precipitation (mm)",
      ),
      (
          difference_yearly,
          "Modeled minus expected",
          "RdBu_r",
          -difference_limit if difference_limit > 0.0 else -1.0,
          difference_limit if difference_limit > 0.0 else 1.0,
          "Difference (mm)",
      ),
  ]
  for axis, (
      values,
      title,
      color_map,
      minimum,
      maximum,
      colorbar_label,
  ) in zip(axes, heatmap_definitions):
    image = axis.imshow(
        values.T,
        aspect="auto",
        interpolation="nearest",
        origin="upper",
        cmap=color_map,
        vmin=minimum,
        vmax=maximum,
    )
    axis.set_title(title)
    figure.colorbar(
        image,
        ax=axis,
        label=colorbar_label,
        pad=0.01,
    )

  for axis in axes:
    axis.set(
        ylabel="Day of year",
        yticks=np.arange(0, 366, 30),
        yticklabels=np.arange(0, 366, 30),
        xlim=(-0.5, year_count - 0.5),
        xticks=np.arange(year_count),
        xticklabels=np.arange(1, year_count + 1),
    )
    for boundary_day in month_boundaries:
      axis.axhline(
          boundary_day - 0.5,
          color="0.5",
          linestyle="--",
          linewidth=0.5,
          alpha=0.5,
      )
  for axis in axes:
    axis.set_xlabel("Year index")
  figure.savefig(path)
  plt.close(figure)


def _write_diagnostic_plot(
    input_values,
    actual_values,
    expected_values,
    path,
    stage="equilibrium",
    plot_years=PLOT_YEARS,
    cycle_boundary_years=None,
    use_climatology=True,
    show_monthly_markers=False,
    climate_variable="tair",
):
  variable = CLIMATE_VARIABLES[climate_variable]
  output_variable = variable["output"]
  units = variable["units"]
  label = variable["label"]
  monthly_values = input_values.reshape(-1, 12)
  output_days = np.arange(actual_values.size)
  if use_climatology:
    monthly_climatology = monthly_values.mean(axis=0)
    repeated_climatology = np.tile(
        monthly_climatology, monthly_values.shape[0]
    )

  figure, axes = plt.subplots(
      4,
      1,
      figsize=(13, 13),
      constrained_layout=True,
      gridspec_kw={"height_ratios": [1, 1, 2, 1]},
  )
  figure.suptitle(
      "Pixel (x={}, y={}): input {} vs {} {}".format(
          PIXEL_X, PIXEL_Y, climate_variable, stage, output_variable
      )
  )

  axes[0].plot(
      input_values,
      color="0.7",
      label="Input {} (first 30 years)".format(climate_variable),
  )
  if use_climatology:
    axes[0].plot(
        repeated_climatology,
        color="tab:blue",
        linewidth=1.0,
        label="30-year monthly climatology (repeated)",
    )
  axes[0].set(
      title=(
          "Monthly input and repeated first-30-year climatology"
          if use_climatology
          else "Monthly input used for {} recycling".format(stage)
      ),
      xlabel="Input month index",
      ylabel="{} ({})".format(label, units),
  )
  axes[0].legend()

  month_numbers = np.arange(12)
  for year_values in monthly_values:
    axes[1].plot(
        month_numbers,
        year_values,
        color="0.7",
        linewidth=0.8,
        alpha=0.7,
    )
  if use_climatology:
    axes[1].plot(
        month_numbers,
        monthly_climatology,
        "o-",
        color="tab:blue",
        markersize=3,
        label="30-year monthly climatology",
    )
  axes[1].set(
      title=(
          "Input {} by month of year".format(climate_variable)
          if use_climatology
          else "Input {} by month and year (no climatology)".format(
              climate_variable
          )
      ),
      xlabel="Month",
      ylabel="{} ({})".format(label, units),
      xticks=month_numbers,
      xticklabels=[
          "Jan", "Feb", "Mar", "Apr", "May", "Jun",
          "Jul", "Aug", "Sep", "Oct", "Nov", "Dec",
      ],
  )
  axes[1].legend()

  axes[2].plot(
      output_days,
      actual_values,
      color="tab:orange",
      linewidth=1.5,
      label=output_variable,
  )
  axes[2].plot(
      output_days,
      expected_values,
      color="tab:green",
      linewidth=0.8,
      linestyle="--",
      label="Independent daily interpolation ({})".format(climate_variable),
  )
  if show_monthly_markers:
    month_lengths = np.array(
        [31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31]
    )
    month_starts = np.concatenate([
        np.cumsum(np.r_[0, month_lengths[:-1]]) + year * 365
        for year in range(plot_years)
    ])
    marker_count = min(month_starts.size, input_values.size)
    axes[2].plot(
        month_starts[:marker_count],
        input_values[:marker_count],
        "o",
        color="black",
        markersize=3,
        label="Original monthly {}".format(climate_variable),
    )
  axes[2].set(
      title="Daily {} output compared with input-derived expectation".format(
          "{} {}".format(stage, output_variable)
      ),
      xlabel="Output day index",
      ylabel="{} ({})".format(label, units),
  )
  axes[2].set_xlim(0, 365 * plot_years)
  axes[2].legend()

  difference = actual_values - expected_values
  axes[3].plot(
      output_days,
      difference,
      color="tab:red",
      linewidth=0.8,
      label="{} - expected".format(output_variable),
  )
  axes[3].axhline(0.0, color="black", linewidth=0.7)
  axes[3].set(
      title="Output minus expected daily series",
      xlabel="Output day index",
      ylabel="Difference ({})".format(units),
  )
  axes[3].set_xlim(0, 365 * plot_years)
  axes[3].legend()
  if cycle_boundary_years is not None:
    boundary_day = 365 * cycle_boundary_years
    for axis in axes[2:]:
      axis.axvline(
          boundary_day,
          color="black",
          linestyle=":",
          linewidth=0.8,
          label="30-year recycle boundary",
      )
      axis.legend()
  figure.savefig(path)
  plt.close(figure)


@pytest.fixture(scope="session")
def bundle_input_directory():
  """Fetch the locked bundle and return its model-input directory."""
  bundle_directory = ensure_bundle(BUNDLE_LOCK)
  input_directory = bundle_directory / "data" / "apex_2km_buffer"
  assert input_directory.is_dir()
  return input_directory


@pytest.fixture(scope="module")
def equilibrium_run(bundle_input_directory, tmp_path_factory):
  run_directory = _setup_run(
      tmp_path_factory.mktemp("equilibrium"), bundle_input_directory
  )
  return run_directory, _run_equilibrium(run_directory)


@pytest.fixture(scope="module")
def spinup_run(bundle_input_directory, tmp_path_factory):
  run_directory = _setup_run(
      tmp_path_factory.mktemp("spinup"), bundle_input_directory
  )
  return run_directory, _run_spinup(run_directory)


@pytest.fixture(scope="module")
def transient_run(bundle_input_directory, tmp_path_factory):
  run_directory = _setup_run(
      tmp_path_factory.mktemp("transient"), bundle_input_directory
  )
  return run_directory, _run_transient(run_directory)


@pytest.fixture(scope="module")
def scenario_run(bundle_input_directory, tmp_path_factory):
  run_directory = _setup_run(
      tmp_path_factory.mktemp("scenario"), bundle_input_directory
  )
  return run_directory, _run_scenario(run_directory)


@pytest.mark.xfail(
    strict=True,
    raises=ObjectiveMismatch,
    reason="Known Climate::monthly2daily interpolation defect",
)
@pytest.mark.parametrize("climate_variable", list(CLIMATE_VARIABLES))
def test_equilibrium_driving_variable_matches_monthly_input(
    bundle_input_directory, equilibrium_run, climate_variable
):
  """Equilibrium daily driving data follows the 30-year input climatology."""
  variable = CLIMATE_VARIABLES[climate_variable]
  input_file = _historic_climate_file(bundle_input_directory)
  with xr.open_dataset(input_file) as dataset:
    input_values = _read_climate_values(dataset, climate_variable)

  expected_monthly = input_values[: BASELINE_YEARS * 12].reshape(
      BASELINE_YEARS, 12
  ).mean(axis=0)
  expected_daily = _monthly_to_daily(expected_monthly)
  _, output_directory = equilibrium_run
  actual_values = _read_daily_output(
      output_directory, "eq", climate_variable
  )

  expected_values = np.resize(expected_daily, actual_values.size)
  plot_directory = os.environ.get("DVMDOSTEM_OBJECTIVE_PLOTS_DIR")
  if plot_directory:
    plot_path = pathlib.Path(plot_directory)
    plot_path.mkdir(parents=True, exist_ok=True)
    _write_diagnostic_plot(
        input_values[: BASELINE_YEARS * 12],
        actual_values,
        expected_values,
        plot_path / "equilibrium-driving-{}.png".format(climate_variable),
        climate_variable=climate_variable,
    )

  if not np.allclose(actual_values, expected_values, rtol=1e-6, atol=1e-6):
    difference = np.abs(actual_values - expected_values)
    raise ObjectiveMismatch(
        "{} differs from the independently resampled input; ".format(
            variable["output"]
        )
        + "maximum absolute difference is {:.6g}".format(
            np.nanmax(difference)
        )
    )


@pytest.mark.xfail(
    strict=True,
    raises=ObjectiveMismatch,
    reason="Known Climate::monthly2daily interpolation defect",
)
@pytest.mark.parametrize("climate_variable", list(CLIMATE_VARIABLES))
def test_spinup_driving_variable_recycles_first_30_input_years(
    bundle_input_directory, spinup_run, climate_variable
):
  """Spinup repeats the first 30 input climate years."""
  variable = CLIMATE_VARIABLES[climate_variable]
  input_file = _historic_climate_file(bundle_input_directory)
  with xr.open_dataset(input_file) as dataset:
    input_values = _read_climate_values(dataset, climate_variable)

  first_30_years = input_values[: BASELINE_YEARS * 12]
  expected_values = _monthly_years_to_daily(
      input_values[: (BASELINE_YEARS + 1) * 12]
  )
  _, output_directory = spinup_run
  actual_values = _read_daily_output(
      output_directory, "sp", climate_variable
  )

  cycle_days = BASELINE_YEARS * 365
  assert actual_values.size >= 2 * cycle_days
  assert np.allclose(
      actual_values[:cycle_days],
      actual_values[cycle_days:2 * cycle_days],
      rtol=1e-6,
      atol=1e-6,
  )

  expected_output = np.resize(expected_values, actual_values.size)
  plot_directory = os.environ.get("DVMDOSTEM_OBJECTIVE_PLOTS_DIR")
  if plot_directory:
    plot_path = pathlib.Path(plot_directory)
    plot_path.mkdir(parents=True, exist_ok=True)
    _write_diagnostic_plot(
        first_30_years,
        actual_values,
        expected_output,
        plot_path / "spinup-driving-{}.png".format(climate_variable),
        stage="spinup",
        plot_years=BASELINE_YEARS * 2,
        cycle_boundary_years=BASELINE_YEARS,
        use_climatology=False,
        climate_variable=climate_variable,
    )
    _write_diagnostic_plot(
        first_30_years,
        actual_values,
        expected_output,
        plot_path / "spinup-driving-{}-zoom.png".format(climate_variable),
        stage="spinup",
        plot_years=PLOT_YEARS,
        use_climatology=False,
        show_monthly_markers=True,
        climate_variable=climate_variable,
    )

  if not np.allclose(actual_values, expected_output, rtol=1e-6, atol=1e-6):
    difference = np.abs(actual_values - expected_output)
    raise ObjectiveMismatch(
        "Spinup {} differs from the independently resampled ".format(
            variable["output"]
        )
        + "first-30-year input cycle; maximum absolute difference is {:.6g}"
        .format(np.nanmax(difference))
    )


@pytest.mark.xfail(
    strict=True,
    raises=ObjectiveMismatch,
    reason="Known Climate::monthly2daily interpolation defect",
)
@pytest.mark.parametrize("climate_variable", list(CLIMATE_VARIABLES))
def test_transient_driving_variable_matches_monthly_input(
    bundle_input_directory, transient_run, climate_variable
):
  """Transient daily driving data follows the input climate years."""
  variable = CLIMATE_VARIABLES[climate_variable]
  input_file = _historic_climate_file(bundle_input_directory)
  with xr.open_dataset(input_file) as dataset:
    input_values = _read_climate_values(dataset, climate_variable)

  transient_input = input_values[: TRANSIENT_YEARS * 12]
  expected_values = _monthly_years_to_daily(
      input_values[: (TRANSIENT_YEARS + 1) * 12]
  )
  _, output_directory = transient_run
  actual_values = _read_daily_output(
      output_directory, "tr", climate_variable
  )

  expected_output = np.resize(expected_values, actual_values.size)
  plot_directory = os.environ.get("DVMDOSTEM_OBJECTIVE_PLOTS_DIR")
  if plot_directory:
    plot_path = pathlib.Path(plot_directory)
    plot_path.mkdir(parents=True, exist_ok=True)
    _write_diagnostic_plot(
        transient_input,
        actual_values,
        expected_output,
        plot_path / "transient-driving-{}.png".format(climate_variable),
        stage="transient",
        plot_years=TRANSIENT_YEARS,
        use_climatology=False,
        show_monthly_markers=True,
        climate_variable=climate_variable,
    )

  if not np.allclose(actual_values, expected_output, rtol=1e-6, atol=1e-6):
    difference = np.abs(actual_values - expected_output)
    raise ObjectiveMismatch(
        "Transient {} differs from the independently resampled ".format(
            variable["output"]
        )
        + "input climate; maximum absolute difference is {:.6g}".format(
            np.nanmax(difference)
        )
    )


@pytest.mark.xfail(
    strict=True,
    raises=ObjectiveMismatch,
    reason="Known Climate::monthly2daily interpolation defect",
)
@pytest.mark.parametrize("climate_variable", list(CLIMATE_VARIABLES))
def test_scenario_driving_variable_matches_monthly_input(
    scenario_run, climate_variable
):
  """Scenario daily driving data follows projected input climate years."""
  variable = CLIMATE_VARIABLES[climate_variable]
  run_directory, output_directory = scenario_run
  input_file = _projected_climate_file(run_directory)
  with xr.open_dataset(input_file) as dataset:
    input_values = _read_climate_values(dataset, climate_variable)

  scenario_input = input_values[: SCENARIO_YEARS * 12]
  expected_values = _monthly_years_to_daily(
      input_values[: (SCENARIO_YEARS + 1) * 12]
  )
  actual_values = _read_daily_output(
      output_directory, "sc", climate_variable
  )

  expected_output = np.resize(expected_values, actual_values.size)
  plot_directory = os.environ.get("DVMDOSTEM_OBJECTIVE_PLOTS_DIR")
  if plot_directory:
    plot_path = pathlib.Path(plot_directory)
    plot_path.mkdir(parents=True, exist_ok=True)
    _write_diagnostic_plot(
        scenario_input,
        actual_values,
        expected_output,
        plot_path / "scenario-driving-{}.png".format(climate_variable),
        stage="scenario",
        plot_years=SCENARIO_YEARS,
        use_climatology=False,
        show_monthly_markers=True,
        climate_variable=climate_variable,
    )

  if not np.allclose(actual_values, expected_output, rtol=1e-6, atol=1e-6):
    difference = np.abs(actual_values - expected_output)
    raise ObjectiveMismatch(
        "Scenario {} differs from the independently resampled ".format(
            variable["output"]
        )
        + "projected climate; maximum absolute difference is {:.6g}".format(
            np.nanmax(difference)
        )
    )


@pytest.mark.xfail(
    strict=True,
    raises=ObjectiveMismatch,
    reason="Known precipitation interpolation or partitioning mismatch",
)
@pytest.mark.parametrize("precip_output", list(PRECIPITATION_OUTPUTS))
def test_equilibrium_precipitation_partition(
    bundle_input_directory, equilibrium_run, precip_output
):
  """Equilibrium precipitation is independently partitioned into rain/snow."""
  input_file = _historic_climate_file(bundle_input_directory)
  with xr.open_dataset(input_file) as dataset:
    monthly_temperature = _read_climate_values(dataset, "tair")
    monthly_precip = _read_input_values(dataset, "precip", "mm")

  _, output_directory = equilibrium_run
  _check_precipitation_output(
      input_file,
      output_directory,
      "eq",
      precip_output,
      monthly_temperature[: BASELINE_YEARS * 12],
      monthly_precip[: BASELINE_YEARS * 12],
  )


@pytest.mark.xfail(
    strict=True,
    raises=ObjectiveMismatch,
    reason="Known precipitation interpolation or partitioning mismatch",
)
@pytest.mark.parametrize("precip_output", list(PRECIPITATION_OUTPUTS))
def test_spinup_precipitation_partition(
    bundle_input_directory, spinup_run, precip_output
):
  """Spinup precipitation is independently partitioned into rain/snow."""
  input_file = _historic_climate_file(bundle_input_directory)
  with xr.open_dataset(input_file) as dataset:
    monthly_temperature = _read_climate_values(dataset, "tair")
    monthly_precip = _read_input_values(dataset, "precip", "mm")

  _, output_directory = spinup_run
  _check_precipitation_output(
      input_file,
      output_directory,
      "sp",
      precip_output,
      monthly_temperature[: (BASELINE_YEARS + 1) * 12],
      monthly_precip[: BASELINE_YEARS * 12],
  )


@pytest.mark.xfail(
    strict=True,
    raises=ObjectiveMismatch,
    reason="Known precipitation interpolation or partitioning mismatch",
)
@pytest.mark.parametrize("precip_output", list(PRECIPITATION_OUTPUTS))
def test_transient_precipitation_partition(
    bundle_input_directory, transient_run, precip_output
):
  """Transient precipitation is independently partitioned into rain/snow."""
  input_file = _historic_climate_file(bundle_input_directory)
  with xr.open_dataset(input_file) as dataset:
    monthly_temperature = _read_climate_values(dataset, "tair")
    monthly_precip = _read_input_values(dataset, "precip", "mm")

  _, output_directory = transient_run
  _check_precipitation_output(
      input_file,
      output_directory,
      "tr",
      precip_output,
      monthly_temperature[: (TRANSIENT_YEARS + 1) * 12],
      monthly_precip[: TRANSIENT_YEARS * 12],
  )


@pytest.mark.xfail(
    strict=True,
    raises=ObjectiveMismatch,
    reason="Known precipitation interpolation or partitioning mismatch",
)
@pytest.mark.parametrize("precip_output", list(PRECIPITATION_OUTPUTS))
def test_scenario_precipitation_partition(
    scenario_run, precip_output
):
  """Scenario precipitation is independently partitioned into rain/snow."""
  run_directory, output_directory = scenario_run
  input_file = _projected_climate_file(run_directory)
  with xr.open_dataset(input_file) as dataset:
    monthly_temperature = _read_climate_values(dataset, "tair")
    monthly_precip = _read_input_values(dataset, "precip", "mm")

  _check_precipitation_output(
      input_file,
      output_directory,
      "sc",
      precip_output,
      monthly_temperature[: (SCENARIO_YEARS + 1) * 12],
      monthly_precip[: SCENARIO_YEARS * 12],
  )
