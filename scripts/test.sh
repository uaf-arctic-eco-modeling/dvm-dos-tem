#!/usr/bin/env bash

# Configure strict Bash behavior: -e exits on command failure, -u errors on
# unset variables, and -o pipefail makes a pipeline fail if any command fails.
set -euo pipefail

usage() {
  cat <<'EOF'
Usage: ./scripts/test.sh SUITE [FILTER ...]

Run a supported dvm-dos-tem test suite in the dvmdostem-dev Docker service.

Suites:
  mechanical   Operational checks without scientific judgments
  integration  Executable multi-component and multi-stage workflows
  objective    Approved numerical scientific expectations
  characterization  Reproduce observed behavior, including known defects
  ch4          CH4 scientific objectives and characterization checks
  comparison   Reviewer-facing scientific-subjective comparisons
  full         All registered tests
  list         Show the tests selected by a suite and its filters

Diagnostic command:
  coverage     Run the Python Mechanical tests under coverage and write
               coverage.txt and coverage.xml. Use this to inspect coverage
               evidence after changing Python utilities; it is not a separate
               test suite and does not enforce a percentage threshold.

Filters may be repeated within an axis (OR) and combine across axes (AND):
  --category mechanical|scientific-objective|scientific-subjective|characterization
  --scope unit|component|model|workflow
  --size fast|medium|slow

The dvmdostem-dev service must already be running. Build it with
./docker-build-wrapper.sh dev and start it with:

  docker compose up -d dvmdostem-dev
EOF
}

if [[ $# -eq 0 || $1 == "--help" || $1 == "-h" ]]; then
  usage
  [[ $# -gt 0 && ($1 == "--help" || $1 == "-h") ]] && exit 0
  exit 2
fi

suite=$1
shift
command="select"

if [[ $suite == "coverage" ]]; then
    if [[ $# -ne 0 ]]; then
      usage
      exit 2
    fi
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
  exit 0
fi

case $suite in
  mechanical|integration|objective|characterization|ch4|comparison|full|list) ;;
  *)
    usage
    exit 2
    ;;
esac

inventory_args=(python3 scripts/test_inventory.py)
if [[ $suite == "list" ]]; then
  if [[ $# -eq 0 ]]; then
    usage
    exit 2
  fi
  suite=$1
  shift
  command="list"
  inventory_args+=(list)
else
  inventory_args+=(select)
fi
inventory_args+=(--suite "$suite")

while [[ $# -gt 0 ]]; do
  case $1 in
    --category|--scope|--size)
      if [[ $# -lt 2 ]]; then
        echo "Missing value for $1" >&2
        exit 2
      fi
      inventory_args+=("$1" "$2")
      shift 2
      ;;
    *)
      echo "Unknown filter: $1" >&2
      exit 2
      ;;
  esac
done

if [[ $command == "list" ]]; then
  "${inventory_args[@]}"
  exit 0
fi

selection=$("${inventory_args[@]}")
pytest_files=()
targets=()
while IFS=$'\t' read -r kind value; do
  if [[ $kind == "pytest" ]]; then
    pytest_files+=("$value")
  else
    targets+=("$value")
  fi
done <<< "$selection"

if [[ ${#pytest_files[@]} -gt 0 ]]; then
  docker compose exec -T --workdir /work dvmdostem-dev \
    pytest -q "${pytest_files[@]}"
fi

for target in "${targets[@]}"; do
  case $target in
    make-googletest)
      docker compose exec -T --workdir /work dvmdostem-dev make test
      docker compose exec -T --workdir /work dvmdostem-dev \
        ./dvmdostem-tests --gtest_filter=ParameterFileParserTest.*
      ;;
    scons-googletest)
      docker compose exec -T --workdir /work dvmdostem-dev scons test
      docker compose exec -T --workdir /work dvmdostem-dev \
        ./dvmdostem-tests --gtest_filter=ParameterFileParserTest.*
      ;;
    make-calendar-googletest)
      docker compose exec -T --workdir /work dvmdostem-dev make test
      docker compose exec -T --workdir /work dvmdostem-dev \
        ./dvmdostem-tests '--gtest_filter=*Calendar*'
      ;;
    scons-calendar-googletest)
      docker compose exec -T --workdir /work dvmdostem-dev scons test
      docker compose exec -T --workdir /work dvmdostem-dev \
        ./dvmdostem-tests '--gtest_filter=*Calendar*'
      ;;
    make-soil-ch4-googletest)
      run_test_command make test
      run_test_command \
        ./dvmdostem-tests '--gtest_filter=SoilCH4.*'
      ;;
    scons-soil-ch4-googletest)
      run_test_command scons test
      run_test_command \
        ./dvmdostem-tests '--gtest_filter=SoilCH4.*'
      ;;
    make-soil-ch4-characterization-googletest|scons-soil-ch4-characterization-googletest)
      echo "CH4 characterization: passing tests reproduce known defects."
      run_test_command "${target%%-*}" test
      run_test_command \
        ./dvmdostem-tests '--gtest_filter=SoilCH4Characterization.*'
      ;;
    *)
      echo "Unknown test target: $target" >&2
      exit 2
      ;;
  esac
done
