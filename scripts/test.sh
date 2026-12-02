#!/usr/bin/env bash

# Configure strict Bash behavior: -e exits on command failure, -u errors on
# unset variables, and -o pipefail makes a pipeline fail if any command fails.
set -euo pipefail

usage() {
  cat <<'EOF'
Usage: ./scripts/test.sh mechanical|integration|coverage

Run a supported dvm-dos-tem test tier in the dvmdostem-dev Docker service.

The dvmdostem-dev service must already be running. Build it with
./docker-build-wrapper.sh dev and start it with:

  docker compose up -d dvmdostem-dev
EOF
}

if [[ $# -ne 1 || $1 == "--help" || $1 == "-h" ]]; then
  usage
  [[ $# -eq 1 ]] && [[ $1 == "--help" || $1 == "-h" ]] && exit 0
  exit 2
fi

case $1 in
  mechanical)
    docker compose exec -T --workdir /work dvmdostem-dev \
      pytest -q \
        pyddt/tests/test_comparison_artifacts.py \
        pyddt/tests/test_config.py \
        pyddt/tests/test_expectations.py \
        pyddt/tests/test_general.py \
        pyddt/tests/test_outspec.py \
        pyddt/tests/test_param.py \
        pyddt/tests/test_runmask.py \
        pyddt/tests/test_scientific_objective.py \
        pyddt/tests/test_preflight_time_ranges.py \
        pyddt/tests/test_setup_working_directory.py \
        pyddt/tests/test_test_data.py \
        pyddt/tests/test_testing_policy.py

    docker compose exec -T --workdir /work dvmdostem-dev \
      make test
    docker compose exec -T --workdir /work dvmdostem-dev \
      ./dvmdostem-tests

    docker compose exec -T --workdir /work dvmdostem-dev \
      scons test
    docker compose exec -T --workdir /work dvmdostem-dev \
      ./dvmdostem-tests
    ;;
  coverage)
    docker compose exec -T --workdir /work dvmdostem-dev \
      sh -lc 'coverage run --branch --source=pyddt/src/pyddt/util -m pytest -q \
        pyddt/tests/test_comparison_artifacts.py \
        pyddt/tests/test_config.py \
        pyddt/tests/test_expectations.py \
        pyddt/tests/test_general.py \
        pyddt/tests/test_outspec.py \
        pyddt/tests/test_param.py \
        pyddt/tests/test_runmask.py \
        pyddt/tests/test_scientific_objective.py \
        pyddt/tests/test_preflight_time_ranges.py \
        pyddt/tests/test_test_data.py \
        pyddt/tests/test_testing_policy.py'
    docker compose exec -T --workdir /work dvmdostem-dev \
      sh -lc 'coverage report --include="pyddt/src/pyddt/util/*.py" | tee coverage.txt'
    docker compose exec -T --workdir /work dvmdostem-dev \
      coverage xml -o coverage.xml
    ;;
  integration)
    docker compose exec -T --workdir /work dvmdostem-dev \
      pytest -q pyddt/tests/test_restart_run_mechanics.py
    docker compose exec -T --workdir /work dvmdostem-dev \
      pytest -q pyddt/tests/test_runnable_example.py
    ;;
  *)
    usage
    exit 2
    ;;
esac
