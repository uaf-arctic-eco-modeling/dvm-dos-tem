-------
Testing
-------

The repository uses a Docker-backed test harness for local development and
continuous integration. The harness combines Python tests run by ``pytest``,
C++ tests run by GoogleTest, executable model workflows, and scientific output
evaluation. Documentation rendering does not execute model examples.

Test organization
=================

Every registered test has three independent labels:

* **Category** describes the purpose of the assertion:
  ``mechanical``, ``scientific-objective``, or ``scientific-subjective``.
* **Scope** describes the breadth of execution: ``unit``, ``component``,
  ``model``, or ``workflow``.
* **Size** describes approximate execution cost: ``fast``, ``medium``, or
  ``slow``. Size is currently advisory.

Named suites are views over the inventory and may overlap:

* ``mechanical`` checks operational contracts without judging scientific
  acceptability. It includes Python utility tests and C++ GoogleTests.
* ``integration`` runs executable multi-component or multi-stage workflows,
  such as restart and runnable-example scenarios.
* ``objective`` checks approved numerical expectations. Scenarios are added as
  expectation manifests become available.
* ``comparison`` produces reviewer-facing evidence for intentional scientific
  changes. It does not update approved expectations automatically.
* ``full`` runs all registered tests.

The category, scope, and size labels are independent from suite membership.
For example, a restart scenario can be both ``mechanical`` and
``integration`` while having ``mechanical`` category, ``workflow`` scope, and
``medium`` size.

Running the harness
===================

Start the development service, then run commands from the repository root:

.. code:: shell

   $ docker compose up -d dvmdostem-dev
   $ ./scripts/test.sh mechanical --size fast --size medium
   $ ./scripts/test.sh integration --size medium

The same commands are used by CI. Use ``--help`` for the complete interface.
Filters combine across axes with AND; repeating a filter within one axis means
OR:

.. code:: shell

   $ ./scripts/test.sh mechanical --category mechanical --size fast
   $ ./scripts/test.sh list mechanical --scope component --size fast

The ``list`` command shows the selected tests before execution. A selector
that matches no tests fails rather than silently succeeding. ``coverage`` is a
diagnostic command, not a suite; it runs the Python Mechanical tests under
coverage and writes ``coverage.txt`` and ``coverage.xml`` without enforcing a
percentage threshold.

Discovery and registration
==========================

The authoritative inventory is
``testing-data/test-inventory.json``. Each entry names a pytest file or an
external target and records its suites, category, scope, and size.

When adding tests:

1. Add focused Python tests to ``pyddt/tests/`` or add a GoogleTest to the C++
   test target.
2. Add one inventory entry for a new pytest file or external target. Tests
   added to an already registered pytest file do not need another entry.
3. Assign the test's suite membership and all three labels.
4. Run ``./scripts/test.sh list <suite>`` to verify discovery, then run the
   smallest applicable suite.

The ``pyddt/tests/conftest.py`` collection hook applies inventory labels to
pytest items. The root ``pytest.ini`` registers the marker names. C++ and other
non-Python targets are selected directly from the inventory by
``scripts/test_inventory.py``.

Test data and scientific checks
===============================

Small deterministic fixtures belong under ``pyddt/tests/fixtures/``. Model
workflows use immutable releases from
``uaf-arctic-eco-modeling/dvmdostem-test-data``. The
``testing-data/bundle-lock.json`` file pins the release URL, archive digest,
and size; it is the reproducibility boundary for model inputs.

Scientific-objective tests use expectation manifests to declare approved
values, selected outputs, tolerances, missing-value policy, provenance, and
owners. Scientific-subjective comparisons produce reviewable JSON, Markdown,
and plot artifacts; they do not change expectation manifests as a side effect.
See ``testing-data/README.md``, ``testing-data/expectation-manifest.md``, and
``testing-data/integration-scenarios.md`` for the detailed contracts.

Legacy doctests
===============

Do not add new tests under ``pyddt/tests/doctests/`` or depend on the retired
``testing-data/minimal`` and ``testing-data/standard`` directories. Retained
doctest files are historical archives. Migrate useful behavior to pytest,
GoogleTest, or an owned executable scenario and register the replacement in
the inventory.
