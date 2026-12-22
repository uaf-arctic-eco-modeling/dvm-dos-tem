import datetime
import json
import pathlib
import subprocess
import sys


REPO_ROOT = pathlib.Path(__file__).resolve().parents[2]
POLICY_FILE = REPO_ROOT / "testing-data" / "testing-policy.json"
BUNDLE_LOCK = REPO_ROOT / "testing-data" / "bundle-lock.json"
INVENTORY_FILE = REPO_ROOT / "testing-data" / "test-inventory.json"


def _load_json(path):
    with path.open(encoding="utf-8") as handle:
        return json.load(handle)


def test_required_scenarios_and_bundles_have_existing_owners():
    policy = _load_json(POLICY_FILE)

    assert policy["schema_version"] == "1.0"
    assert policy["owners"]["code_maintainer"]

    for scenario in policy["scenarios"]:
        assert scenario["id"]
        assert scenario["owner"]
        assert (REPO_ROOT / scenario["path"]).is_file()

    lock = _load_json(BUNDLE_LOCK)
    bundle = lock["bundle"]
    assert bundle["owners"]["code_maintainer"]
    assert {
        "id": bundle["id"],
        "lock": "testing-data/bundle-lock.json",
    } in [
        {"id": item["id"], "lock": item["lock"]}
        for item in policy["bundles"]
    ]


def test_quarantine_entries_are_owned_and_not_expired():
    policy = _load_json(POLICY_FILE)
    today = datetime.date.today()

    for quarantine in policy["quarantines"]:
        assert quarantine["id"]
        assert quarantine["path"]
        assert quarantine["reason"]
        assert quarantine["owner"]
        expiry = datetime.date.fromisoformat(quarantine["expires_on"])
        assert expiry >= today


def test_coverage_policy_declares_command_and_critical_paths():
    policy = _load_json(POLICY_FILE)
    coverage = policy["coverage"]

    assert coverage["command"] == "./scripts/test.sh coverage"
    assert coverage["critical_paths"]
    assert all(
        (REPO_ROOT / path).is_file() for path in coverage["critical_paths"]
    )


def test_test_inventory_has_unique_owned_paths_and_valid_labels():
    inventory = _load_json(INVENTORY_FILE)
    tests = inventory["tests"]
    assert inventory["schema_version"] == "1.0"
    assert len({test["id"] for test in tests}) == len(tests)

    valid_categories = {
        "mechanical", "scientific-objective", "scientific-subjective",
        "characterization",
    }
    valid_scopes = {"unit", "component", "model", "workflow"}
    valid_sizes = {"fast", "medium", "slow"}
    for test in tests:
        assert test["suites"]
        assert test["category"] in valid_categories
        assert test["scope"] in valid_scopes
        assert test["size"] in valid_sizes
        if test["kind"] == "pytest":
            assert (REPO_ROOT / test["path"]).is_file()


def test_test_inventory_list_includes_suite_column():
    result = subprocess.run(
        [
            sys.executable,
            str(REPO_ROOT / "scripts/test_inventory.py"),
            "list",
            "--suite",
            "mechanical",
        ],
        check=True,
        capture_output=True,
        text=True,
    )

    lines = result.stdout.splitlines()
    assert lines[0].split()[:4] == ["ID", "KIND", "PATH", "/"]
    assert "SUITE" in lines[0]
    assert "python-config" in result.stdout
    assert "mechanical" in result.stdout

    objective_result = subprocess.run(
        [
            sys.executable,
            str(REPO_ROOT / "scripts/test_inventory.py"),
            "list",
            "--suite",
            "objective",
        ],
        check=True,
        capture_output=True,
        text=True,
    )
    assert "sci-obj" in objective_result.stdout
    assert "scientific-objective" not in objective_result.stdout


def test_characterization_is_separate_from_scientific_objectives():
    """Keep known defects out of the scientific acceptance checks."""
    tests = _load_json(INVENTORY_FILE)["tests"]
    for test in tests:
        if test["category"] == "characterization":
            assert "objective" not in test["suites"], test["id"]
