#!/usr/bin/env bash

# Configure strict Bash behavior: -e exits on command failure, -u errors on
# unset variables, and -o pipefail makes a pipeline fail if any command fails.
set -euo pipefail

usage() {
  cat <<'EOF'
Usage: ./scripts/test.sh [EXECUTION OPTIONS] SUITE [FILTER ...]

Run a supported dvm-dos-tem test suite inside a development container.

Execution options (before SUITE):
  --local            Run in the current environment; never forward
  --project PROJECT  Select a Compose project (default: dvm-dos-tem)
  --service SERVICE  Select a Compose service (default: dvmdostem-dev)
  --index INDEX      Select a positive replica index (default: 1)
  --rootful          Forward using sudo and the approved execution wrapper
  --direct           Forward using docker compose exec (default)
  -h, --help         Show this help

DDT_TEST_PROJECT, DDT_TEST_SERVICE, and DDT_TEST_INDEX supply defaults;
command-line options take precedence over environment defaults.
DDT_TEST_ROOTFUL=true selects the wrapper by default (false selects Compose).
Without execution options, run locally inside a container and forward from
the host. Explicit project/service/index or --rootful/--direct options select
forwarding; --local overrides environment defaults and cannot be combined
with forwarding options.

Suites:
  mechanical   Operational checks without scientific judgments
  integration  Executable multi-component and multi-stage workflows
  objective    Approved numerical scientific expectations
  comparison   Reviewer-facing scientific-subjective comparisons
  full         All registered tests
  list         Show the tests selected by a suite and its filters

Diagnostic command:
  coverage     Run the Python Mechanical tests under coverage and write
               coverage.txt and coverage.xml. Use this to inspect coverage
               evidence after changing Python utilities; it is not a separate
               test suite and does not enforce a percentage threshold.

Filters may be repeated within an axis (OR) and combine across axes (AND):
  --category mechanical|scientific-objective|scientific-subjective
  --scope unit|component|model|workflow
  --size fast|medium|slow

Inside dvmdostem-dev, for example:

  ./scripts/test.sh mechanical --size fast

From the host, use project dvm-dos-tem and service dvmdostem-dev:

  ./scripts/test.sh mechanical --size fast

Select another service or replica:

  ./scripts/test.sh --project experiment-a --service dvmdostem-hpcdev \
    --index 2 mechanical --size fast

Host execution uses docker compose exec without sudo by default. For setups
requiring the privileged wrapper:

  ./scripts/test.sh --rootful mechanical --size fast

The wrapper is /usr/local/sbin/codex-container-exec-compose.
This script never starts or recreates containers.
EOF
}

if [[ $# -eq 0 || $1 == "--help" || $1 == "-h" ]]; then
  usage
  [[ $# -gt 0 && ($1 == "--help" || $1 == "-h") ]] && exit 0
  exit 2
fi

project=${DDT_TEST_PROJECT:-dvm-dos-tem}
service=${DDT_TEST_SERVICE:-dvmdostem-dev}
replica=${DDT_TEST_INDEX:-1}
rootful=${DDT_TEST_ROOTFUL:-false}
local_mode=false
explicit_target=false
while [[ $# -gt 0 ]]; do
  case $1 in
    --local) local_mode=true; shift ;;
    --rootful) rootful=true; explicit_target=true; shift ;;
    --direct) rootful=false; explicit_target=true; shift ;;
    --project|--service|--index)
      if [[ $# -lt 2 || -z $2 || $2 == --* ]]; then
        printf 'Missing value for %s\n' "$1" >&2
        exit 2
      fi
      case $1 in
        --project) project=$2 ;;
        --service) service=$2 ;;
        --index) replica=$2 ;;
      esac
      explicit_target=true
      shift 2
      ;;
    -h|--help) usage; exit 0 ;;
    --*) printf 'Unknown execution option: %s\n' "$1" >&2; exit 2 ;;
    *) break ;;
  esac
done
if [[ $# -eq 0 ]]; then
  usage
  exit 2
fi
if $local_mode && $explicit_target; then
  echo '--local cannot be combined with forwarding options' >&2
  exit 2
fi

# Re-enter before selecting tests. --local prevents recursive forwarding even
# when container markers are unavailable or environment defaults are inherited.
if ! $local_mode && { $explicit_target || [[ -n ${DDT_TEST_SERVICE:-} ]] ||
    [[ ! -f /.dockerenv && ! -f /run/.containerenv ]]; }; then
  case $rootful in
    true|false) ;;
    *) echo 'DDT_TEST_ROOTFUL must be true or false' >&2; exit 2 ;;
  esac
  if [[ ! $project =~ ^[a-z0-9][a-z0-9_-]*$ ]]; then
    printf 'Invalid Compose project name: %s\n' "$project" >&2
    exit 2
  fi
  case $service in
    cpp-dev|dvmdostem-dev|dvmdostem-hpcdev|dvmdostem-gcpcluster|\
    dvmdostem-autocal|dvmdostem-build|dvmdostem-run|dvmdostem-mapping-support) ;;
    *) printf 'Unsupported service: %s\n' "$service" >&2; exit 2 ;;
  esac
  if [[ ! $replica =~ ^[1-9][0-9]*$ ]]; then
    echo '--index / DDT_TEST_INDEX must be a positive integer' >&2
    exit 2
  fi
  if $rootful; then
    executor=(sudo -n /usr/local/sbin/codex-container-exec-compose
      "$project" "$service" "$replica")
  else
    repository_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
    executor=(docker compose --project-name "$project"
      --project-directory "$repository_dir" --file "$repository_dir/docker-compose.yml"
      exec -T --index "$replica" "$service")
  fi
  exec "${executor[@]}" \
    bash -c 'cd /work && exec bash scripts/test.sh --local "$@"' \
    bash "$@"
fi

cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.."

# All commands now execute in the current container, without nested Docker.
run_test_command() {
  "$@"
}

suite=$1
shift
command="select"

if [[ $suite == "coverage" ]]; then
    if [[ $# -ne 0 ]]; then
      usage
      exit 2
    fi
    run_test_command \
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
    run_test_command \
      sh -lc 'coverage report --include="pyddt/src/pyddt/util/*.py" | tee coverage.txt'
    run_test_command \
      coverage xml -o coverage.xml
  exit 0
fi

case $suite in
  mechanical|integration|objective|comparison|full|list) ;;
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
  run_test_command \
    pytest -q "${pytest_files[@]}"
fi

for target in "${targets[@]}"; do
  case $target in
    make-googletest)
      run_test_command make test
      run_test_command \
        ./dvmdostem-tests --gtest_filter=ParameterFileParserTest.*
      ;;
    scons-googletest)
      run_test_command scons test
      run_test_command \
        ./dvmdostem-tests --gtest_filter=ParameterFileParserTest.*
      ;;
    make-calendar-googletest)
      run_test_command make test
      run_test_command \
        ./dvmdostem-tests '--gtest_filter=*Calendar*'
      ;;
    scons-calendar-googletest)
      run_test_command scons test
      run_test_command \
        ./dvmdostem-tests '--gtest_filter=*Calendar*'
      ;;
    *)
      echo "Unknown test target: $target" >&2
      exit 2
      ;;
  esac
done
