.. _sensitivity-analysis-tutorial:

######################
Sensitivity Analysis
######################

This tutorial demonstrates the basic workflow for using the
``pyddt.drivers.sensitivity.Sensitivity`` module. The example creates a small
experiment in which two parameters are varied:

* ``cmax`` for PFT 1;
* ``micbnup`` as a soil parameter.

The workflow creates one initial-parameter run and one sample-specific run for
each row in the sample matrix. Model execution is deliberately optional:
designing an experiment is useful on its own, while running every sample
requires the ``dvmdostem`` executable and can take considerably longer.

For the broader calibration workflow, including how Sensitivity Analysis can
constrain a subsequent MADS optimization, see
:ref:`MADS Assisted Calibration <mads-assisted-calibration>`.
This page focuses on the current Python interface for creating and running a
Sensitivity experiment.

.. note::

   This example is intended for the ``dvmdostem-dev`` Docker service. It uses
   the immutable, SHA-256-pinned test-data bundle from
   ``testing-data/bundle-lock.json``. It does not use the retired
   ``testing-data/standard`` or ``testing-data/minimal`` directories.

************************
Run the example
************************

From the repository root, start the development container and run the example
with the package source on ``PYTHONPATH``:

.. code-block:: shell

   $ docker compose up -d dvmdostem-dev
   $ docker compose exec -T dvmdostem-dev \
       python pyddt/examples/sensitivity_analysis.py

By default, this creates three samples under
``/data/workflows/sensitivity-example`` and prints the generated sample matrix.
The setup-only invocation creates:

* ``initial_params_run_dir/`` for the seed parameter values;
* ``sample_000000000/`` and subsequent sample directories;
* ``sample_matrix.csv`` with the sampled values;
* ``param_props.csv`` with parameter names, bounds, and initial values;
* ``info.txt`` with experiment metadata;
* ``sample_matrix_distributions.png`` with a distribution plot.

To run the model after preparing all sample directories, pass ``--run``:

.. code-block:: shell

   $ docker compose exec -T dvmdostem-dev \
       python pyddt/examples/sensitivity_analysis.py --run

Completed samples contain ``results.csv`` and equilibrium-quality CSV files for
the configured outputs. Use ``--work-dir`` to choose another output directory
and ``--samples`` to change the number of sampled parameter sets:

.. code-block:: shell

   $ docker compose exec -T dvmdostem-dev \
       python pyddt/examples/sensitivity_analysis.py \
       --work-dir /data/workflows/my-sensitivity \
       --samples 5

The example refuses to overwrite a non-empty experiment directory. Remove the
old directory or choose a new one before starting another experiment.

************************
What the example does
************************

The complete executable source is included below. Keeping the documented
example and the runnable program in one file makes the usage instructions
copyable without making the documentation build execute a model run.

.. literalinclude:: ../../../../pyddt/examples/sensitivity_analysis.py
   :language: python
   :linenos:

The important public steps are:

.. code-block:: python

   driver = build_driver(input_directory, work_directory, sample_count=3)
   driver.setup_multi()
   driver.run_all_samples()

``build_driver`` configures the input data, seed parameters, CMT, pixel,
parameters, and requested outputs. ``setup_multi`` turns that configuration
into independent run directories. ``run_all_samples`` invokes the model in
each sample directory and writes the result summaries.

************************
How this is tested
************************

This page is a usage guide, not the source of regression assertions.
Mechanical Sensitivity behavior is tested in
``pyddt/tests/test_sensitivity.py``. Preparation of model-run directories and
sample execution are covered by the Integration suite:

.. code-block:: shell

   $ ./scripts/test.sh integration --size medium

The documentation build does not execute this example. That keeps ordinary
documentation builds independent of Docker, model runtime, and downloaded
model outputs while preserving a single runnable source file for users and
developers.
