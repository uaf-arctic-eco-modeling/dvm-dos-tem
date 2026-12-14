#!/usr/bin/env python
'''Set up and optionally run a small Sensitivity experiment.

This example is intended to run inside the ``dvmdostem-dev`` container. It
uses the repository's pinned test-data bundle by default, prepares a small
experiment, and leaves model execution opt-in because it is more expensive
than experiment design.
'''

import argparse
from pathlib import Path
import sys
import textwrap

from pyddt.drivers.sensitivity import Sensitivity
from pyddt.util.test_data import ensure_bundle


REPO_ROOT = Path(__file__).resolve().parents[2]
BUNDLE_LOCK = REPO_ROOT / 'testing-data' / 'bundle-lock.json'
SEED_PATH = REPO_ROOT / 'parameters'
TARGET_PATH = REPO_ROOT / 'pyddt' / 'src' / 'pyddt' / 'calibration'


def build_driver(input_directory, work_directory, sample_count):
  '''Create a Sensitivity driver for the example experiment.

  Parameters
  ----------
  input_directory : pathlib.Path
    Directory containing the model input NetCDF files.
  work_directory : pathlib.Path
    Directory where the experiment and sample runs will be created.
  sample_count : int
    Number of sampled parameter sets to create.

  Returns
  -------
  Sensitivity
    A configured driver ready for ``setup_multi()``.
  '''
  config = {
      'site': str(input_directory),
      'work_dir': str(work_directory),
      'PXx': 1,
      'PXy': 1,
      'params': ['cmax', 'micbnup'],
      'pftnums': [1, None],
      'sampling_method': 'uniform',
      'seed_path': str(SEED_PATH),
      'cmtnum': 4,
      'N_samples': sample_count,
  }
  driver = Sensitivity(config=config)
  driver.load_target_data(str(TARGET_PATH))
  driver.setup_outputs(['GPPAllIgnoringNitrogen', 'VegCarbon'])
  return driver


def prepare_experiment(input_directory, work_directory, sample_count):
  '''Create the initial and sampled model-run directories.'''
  driver = build_driver(input_directory, work_directory, sample_count)
  driver.setup_multi()
  return driver


def cmdline_define():
  '''Define the command-line interface for the example.'''
  parser = argparse.ArgumentParser(
      formatter_class=argparse.RawDescriptionHelpFormatter,
      description=textwrap.dedent('''
        Prepare a small Sensitivity experiment using the pinned
        dvmdostem test-data bundle.
      '''),
  )
  parser.add_argument(
      '--work-dir',
      type=Path,
      default=Path('/data/workflows/sensitivity-example'),
      help='Directory where experiment files and model runs will be created.',
  )
  parser.add_argument(
      '--bundle-lock',
      type=Path,
      default=BUNDLE_LOCK,
      help='Path to the pinned test-data bundle lock file.',
  )
  parser.add_argument(
      '--samples',
      type=int,
      default=3,
      help='Number of sampled parameter sets to create.',
  )
  parser.add_argument(
      '--run',
      action='store_true',
      help='Run the model in every prepared sample directory.',
  )
  return parser


def cmdline_parse(argv=None):
  '''Parse command-line arguments for the example.'''
  parser = cmdline_define()
  args = parser.parse_args(argv)
  if args.samples < 1:
    parser.error('--samples must be at least 1')
  return args


def cmdline_run(args):
  '''Prepare the example experiment and optionally run its samples.'''
  bundle_directory = ensure_bundle(args.bundle_lock)
  input_directory = bundle_directory / 'data' / 'apex_2km_buffer'
  driver = prepare_experiment(
      input_directory,
      args.work_dir,
      args.samples,
  )

  if args.run:
    driver.run_all_samples()

  print('Experiment directory: {}'.format(args.work_dir))
  print('Sample matrix:')
  print(driver.sample_matrix)
  if args.run:
    print('Model samples completed.')
  else:
    print('Model execution skipped; rerun with --run to execute samples.')
  return 0


def cmdline_entry(argv=None):
  '''Parse arguments and run the example.'''
  args = cmdline_parse(argv)
  return cmdline_run(args)


def main(argv=None):
  '''Run the Sensitivity example from the command line.'''
  return cmdline_entry(argv=argv)


if __name__ == '__main__':
  sys.exit(cmdline_entry())
