"""Apply the shared test-inventory labels to pytest tests."""

import json
from pathlib import Path

import pytest


INVENTORY = (
    Path(__file__).parents[2] / "testing-data" / "test-inventory.json"
)


def _inventory_by_path():
  with INVENTORY.open() as stream:
    return {
        test["path"]: test
        for test in json.load(stream)["tests"]
        if test["kind"] == "pytest"
    }


def pytest_collection_modifyitems(config, items):
  inventory = _inventory_by_path()
  for item in items:
    relative_path = Path(item.fspath).resolve().relative_to(
        INVENTORY.parents[1]
    ).as_posix()
    metadata = inventory.get(relative_path)
    if metadata is None:
      continue
    labels = (
        metadata["category"].replace("-", "_"),
        metadata["scope"],
        metadata["size"],
    )
    for label in labels:
      item.add_marker(getattr(pytest.mark, label))
