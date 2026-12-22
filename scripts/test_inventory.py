#!/usr/bin/env python3
"""Select and list the repository's labelled test inventory."""

import argparse
import json
from pathlib import Path


INVENTORY = Path(__file__).parents[1] / "testing-data" / "test-inventory.json"
AXES = ("category", "scope", "size")
SUITES = ("mechanical", "integration", "objective", "characterization",
          "ch4", "comparison", "full")


def load_inventory():
  with INVENTORY.open() as stream:
    return json.load(stream)["tests"]


def select_tests(suite, filters):
  tests = load_inventory()
  if suite == "full":
    selected = tests
  else:
    selected = [test for test in tests if suite in test["suites"]]

  for axis, values in filters.items():
    if values:
      selected = [test for test in selected if test[axis] in values]
  return selected


def parse_args(argv=None):
  parser = argparse.ArgumentParser(description=__doc__)
  subparsers = parser.add_subparsers(dest="command", required=True)

  for command in ("list", "select"):
    subparser = subparsers.add_parser(command)
    subparser.add_argument("--suite", choices=SUITES, required=True)
    for axis in AXES:
      subparser.add_argument("--" + axis, action="append", choices={
          "category": ("mechanical", "scientific-objective",
                       "scientific-subjective", "characterization"),
          "scope": ("unit", "component", "model", "workflow"),
          "size": ("fast", "medium", "slow"),
      }[axis])
  return parser.parse_args(argv)


def main(argv=None):
  args = parse_args(argv)
  filters = {axis: getattr(args, axis) for axis in AXES}
  selected = select_tests(args.suite, filters)
  if not selected:
    raise SystemExit(
        "No tests matched suite={} filters={}".format(args.suite, filters))

  if args.command == "list":
    category_labels = {
        "scientific-objective": "sci-obj",
    }
    rows = [
        (
            test["id"],
            test["kind"],
            test.get("path", test.get("target")),
            ",".join(test["suites"]),
            category_labels.get(test["category"], test["category"]),
            "{}/{}".format(test["scope"], test["size"]),
        )
        for test in selected
    ]
    headers = (
        "ID",
        "KIND",
        "PATH / TARGET",
        "SUITE",
        "CATEGORY",
        "SCOPE / SIZE",
    )
    widths = [
        max(len(header), *(len(row[index]) for row in rows))
        for index, header in enumerate(headers)
    ]
    print("  ".join(
        header.ljust(widths[index])
        for index, header in enumerate(headers)
    ))
    print("  ".join("-" * width for width in widths))
    for row in rows:
      print("  ".join(
          value.ljust(widths[index])
          for index, value in enumerate(row)
      ))
  else:
    for test in selected:
      print("{}\t{}".format(test["kind"], test.get("path", test.get("target"))))
  return 0


if __name__ == "__main__":
  main()
