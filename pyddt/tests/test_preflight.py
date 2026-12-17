'''Tests for historical/projected input time-range checks.'''

import json
from datetime import datetime

import netCDF4 as nc
import numpy as np
import pytest

from pyddt.util import preflight
from pyddt.util.test import SUCCESS, WARNING


PAIRS = [
  ('climate', 'hist_climate_file', 'proj_climate_file', 'monthly'),
  ('explicit fire', 'hist_exp_fire_file', 'proj_exp_fire_file', 'yearly'),
  ('CO2', 'co2_file', 'proj_co2_file', 'yearly'),
]


def write_coordinate(path, name, values, units=None, calendar=None):
  with nc.Dataset(path, 'w') as ds:
    ds.createDimension(name, len(values))
    coord = ds.createVariable(name, 'f8', (name,))
    if units is not None:
      coord.units = units
    if calendar is not None:
      coord.calendar = calendar
    coord[:] = values


def write_dates(path, dates, calendar='noleap'):
  units = 'days since 1901-01-01'
  write_coordinate(path, 'time', nc.date2num(dates, units, calendar), units, calendar)


def check_pair(tmp_path, pair):
  _, hist_key, proj_key, _ = pair
  config = {'IO': {hist_key: 'historic.nc', proj_key: 'projected.nc'}}
  return preflight.check_input_time_ranges(tmp_path, config)


@pytest.mark.parametrize('pair', PAIRS)
@pytest.mark.parametrize('projected,problem', [(2024, None), (2023, 'overlap'), (2025, 'not contiguous')])
def test_boundary(tmp_path, pair, projected, problem):
  label, _, _, resolution = pair
  hist = tmp_path / 'historic.nc'
  proj = tmp_path / 'projected.nc'
  if resolution == 'monthly':
    write_dates(hist, [datetime(2023, 11, 1), datetime(2023, 12, 1)])
    write_dates(proj, [datetime(projected, 1, 1), datetime(projected, 2, 1)])
  elif label == 'explicit fire':
    write_coordinate(hist, 'time', [122], 'years since 1901-01-01', '365_day')
    write_dates(proj, [datetime(projected, 1, 1)])
  else:
    write_coordinate(hist, 'year', [2022, 2023])
    write_coordinate(proj, 'year', [projected])
  issues = check_pair(tmp_path, pair)
  if problem is None:
    assert issues == []
  else:
    assert len(issues) == 1
    assert issues[0].level == preflight.ERROR
    assert label in issues[0].message
    assert problem in issues[0].message
    assert '2024' in issues[0].message


@pytest.mark.parametrize('periods', [[2021, 2023], [2023, 2023], [2023, 2022]])
def test_internal_year_discontinuity(tmp_path, periods):
  write_coordinate(tmp_path / 'historic.nc', 'year', periods)
  write_coordinate(tmp_path / 'projected.nc', 'year', [2024])
  issues = check_pair(tmp_path, PAIRS[2])
  assert len(issues) == 1
  assert 'not consecutive' in issues[0].message


@pytest.mark.parametrize('dates', [
  [datetime(2023, 1, 1), datetime(2023, 3, 1)],
  [datetime(2023, 1, 2)],
])
def test_invalid_monthly_coordinate(tmp_path, dates):
  write_dates(tmp_path / 'historic.nc', dates)
  write_dates(tmp_path / 'projected.nc', [datetime(2024, 1, 1)])
  assert len(check_pair(tmp_path, PAIRS[0])) == 1


@pytest.mark.parametrize('values,units', [
  ([], 'days since 1901-01-01'),
  ([np.nan], 'days since 1901-01-01'),
  ([0], None),
  ([0], 'invalid units'),
  ([0.5], 'years since 1901-01-01'),
  ([0], 'years since 1901-02-01'),
])
def test_malformed_time_coordinate(tmp_path, values, units):
  write_coordinate(tmp_path / 'historic.nc', 'time', values, units)
  write_dates(tmp_path / 'projected.nc', [datetime(2024, 1, 1)])
  issues = check_pair(tmp_path, PAIRS[1])
  assert len(issues) == 1
  assert 'IO.hist_exp_fire_file' in issues[0].message


def test_missing_file_is_left_to_config_check(tmp_path):
  write_coordinate(tmp_path / 'historic.nc', 'year', [2023])
  assert check_pair(tmp_path, PAIRS[2]) == []


def test_nonstandard_calendar_and_different_origins(tmp_path):
  write_dates(tmp_path / 'historic.nc', [datetime(2023, 12, 1)], '360_day')
  write_coordinate(tmp_path / 'projected.nc', 'time', [0, 30],
                   'days since 2024-01-01', '360_day')
  assert check_pair(tmp_path, PAIRS[0]) == []


def test_masked_year_is_reported(tmp_path):
  write_coordinate(tmp_path / 'historic.nc', 'year', np.ma.array([2023], mask=[True]))
  write_coordinate(tmp_path / 'projected.nc', 'year', [2024])
  issues = check_pair(tmp_path, PAIRS[2])
  assert len(issues) == 1
  assert 'missing or non-finite' in issues[0].message


def test_input_catalog_path_mapping(tmp_path):
  write_coordinate(tmp_path / 'historic.nc', 'year', [2023])
  write_coordinate(tmp_path / 'projected.nc', 'year', [2025])
  config = {'IO': {'co2_file': '/data/input-catalog/historic.nc',
                   'proj_co2_file': '/data/input-catalog/projected.nc'}}
  issues = preflight.check_input_time_ranges(tmp_path, config, input_catalog_dir=tmp_path)
  assert len(issues) == 1
  assert 'not contiguous' in issues[0].message


def test_run_preflight_and_cli_report_time_errors(tmp_path, monkeypatch, capsys):
  for directory in ('calibration', 'config', 'parameters', 'output'):
    (tmp_path / directory).mkdir()
  (tmp_path / 'run-mask.nc').touch()
  (tmp_path / 'config' / 'output_spec.csv').touch()
  io = {key: key + '.nc' for key in preflight.INPUT_FILE_KEYS}
  io['runmask_file'] = 'run-mask.nc'
  for key, path in io.items():
    if key != 'runmask_file':
      (tmp_path / path).touch()
  write_dates(tmp_path / io['hist_climate_file'], [datetime(2023, 12, 1)])
  write_dates(tmp_path / io['proj_climate_file'], [datetime(2024, 1, 1)])
  write_coordinate(tmp_path / io['hist_exp_fire_file'], 'year', [2023])
  write_coordinate(tmp_path / io['proj_exp_fire_file'], 'year', [2024])
  write_coordinate(tmp_path / io['co2_file'], 'year', [2023])
  write_coordinate(tmp_path / io['proj_co2_file'], 'year', [2024])
  (tmp_path / 'config' / 'config.js').write_text(json.dumps({'IO': io}))
  monkeypatch.setattr(preflight, 'check_output_spec', lambda path: [])
  monkeypatch.setattr(preflight, 'check_cmt_coverage', lambda *args: [])

  assert preflight.cmdline_entry([str(tmp_path)]) == 0
  assert 'No issues found' in capsys.readouterr().out
  write_coordinate(tmp_path / io['proj_co2_file'], 'year', [2025])
  assert preflight.cmdline_entry([str(tmp_path)]) == 1
  assert 'CO2 time ranges are not contiguous' in capsys.readouterr().out


def write_run_mask(path, values):
  with nc.Dataset(path, 'w') as ds:
    ds.createDimension('Y', len(values))
    ds.createDimension('X', len(values[0]))
    run = ds.createVariable('run', 'i4', ('Y', 'X'))
    run[:] = values


def test_check_run_mask_reports_cell_counts(tmp_path):
  run_mask = tmp_path / 'run-mask.nc'
  write_run_mask(run_mask, [[1, 0], [1, 0]])

  findings = preflight.check_run_mask(run_mask)

  assert findings[0].status == SUCCESS
  assert '2 active cell(s)' in findings[0].message
  assert '2 inactive cell(s)' in findings[0].message


def test_check_run_mask_reports_invalid_values(tmp_path):
  run_mask = tmp_path / 'run-mask.nc'
  write_run_mask(run_mask, [[1, 2], [0, 0]])

  findings = preflight.check_run_mask(run_mask)

  assert findings[0].status == WARNING
  assert 'invalid values' in findings[0].message
  assert '2' in findings[0].message
