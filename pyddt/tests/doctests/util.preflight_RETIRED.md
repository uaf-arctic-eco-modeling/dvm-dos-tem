# Preflight time range checks

The preflight check requires consecutive monthly climate and yearly explicit
fire and CO2 coordinates, including across the historical/projected boundary.
It reports malformed coordinates, gaps, and overlaps as errors.

This example uses the importable API with temporary CO2 files:

    >>> import tempfile
    >>> from pathlib import Path
    >>> import netCDF4 as nc
    >>> from pyddt.util import preflight
    >>> tmp = tempfile.TemporaryDirectory()
    >>> root = Path(tmp.name)
    >>> def write_years(path, years):
    ...   with nc.Dataset(path, 'w') as ds:
    ...     dim = ds.createDimension('year', len(years))
    ...     coord = ds.createVariable('year', 'i4', ('year',))
    ...     coord[:] = years
    >>> write_years(root / 'historic.nc', [2022, 2023])
    >>> write_years(root / 'projected.nc', [2024, 2025])
    >>> config = {'IO': {'co2_file': 'historic.nc', 'proj_co2_file': 'projected.nc'}}
    >>> preflight.check_input_time_ranges(root, config)
    []
    >>> write_years(root / 'projected.nc', [2025, 2026])
    >>> issues = preflight.check_input_time_ranges(root, config)
    >>> issues[0].level
    'ERROR'
    >>> 'not contiguous' in issues[0].message
    True
    >>> tmp.cleanup()

The command-line interface runs the same check as part of the full report.
Tests can call `cmdline_parse` and `cmdline_run` directly; normally users run
`pyddt-preflight RUN_DIR` from the shell. Use `--input-catalog-dir` and
`--workflows-dir` when container paths need to be mapped to host paths.
