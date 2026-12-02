import datetime
import json
import pathlib


REPO_ROOT = pathlib.Path(__file__).resolve().parents[2]
POLICY_FILE = REPO_ROOT / "testing-data" / "testing-policy.json"
BUNDLE_LOCK = REPO_ROOT / "testing-data" / "bundle-lock.json"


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
