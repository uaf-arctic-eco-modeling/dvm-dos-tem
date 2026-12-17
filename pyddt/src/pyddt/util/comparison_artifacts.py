"""Generate reviewer-facing artifacts from a comparison report."""

import argparse
import json
import sys
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt


class ComparisonArtifactError(ValueError):
    """Raised when a comparison report cannot produce reviewer artifacts."""


def load_comparison_report(report_file):
    """Load one machine-readable comparison report."""
    path = Path(report_file)
    try:
        with path.open(encoding="utf-8") as handle:
            report = json.load(handle)
    except (OSError, ValueError, json.JSONDecodeError) as exc:
        raise ComparisonArtifactError(
            "Unable to read comparison report {}: {}".format(path, exc)
        ) from exc
    if not isinstance(report, dict):
        raise ComparisonArtifactError("Comparison report must be a JSON object.")
    for key in ("scenario", "test_data", "provenance", "results", "passed"):
        if key not in report:
            raise ComparisonArtifactError(
                "Comparison report is missing required field: {}".format(key)
            )
    return report


def _format_location(location):
    return ", ".join(
        "{}={}".format(dimension, index)
        for dimension, index in location.items()
    )


def render_comparison_markdown(report, plot_name="worst-deviations.png"):
    """Render a concise reviewer summary from a comparison report."""
    status = "PASSED" if report["passed"] else "FAILED"
    scenario = report["scenario"]
    bundle = report["test_data"]
    provenance = report["provenance"]
    lines = [
        "# Scientific-subjective comparison",
        "",
        "| Field | Value |",
        "| --- | --- |",
        "| Status | **{}** |".format(status),
        "| Scenario | `{}` — {} |".format(
            scenario["id"], scenario.get("description", "")
        ),
        "| Manifest | `{}` |".format(report.get("manifest", "")),
        "| Test-data bundle | `{}` `{}` |".format(
            bundle["bundle_id"], bundle["release"]
        ),
        "| Bundle SHA-256 | `{}` |".format(bundle["sha256"]),
        "| Model revision | `{}` |".format(provenance["model_revision"]),
        "| Executable | `{}` |".format(provenance["executable"]["path"]),
        "",
        "## Selected rules and deviations",
        "",
        "| Output | Variable | Rule | Status | Worst deviation | Location |",
        "| --- | --- | --- | --- | ---: | --- |",
    ]
    for result in report["results"]:
        lines.append(
            "| `{output}` | `{variable}` | `{rule}` | {status} | "
            "`{deviation}` | `{location}` |".format(
                output=result["output"],
                variable=result["variable"],
                rule=result["rule"],
                status="PASS" if result["passed"] else "FAIL",
                deviation=result["worst_deviation"],
                location=_format_location(result["location"]),
            )
        )
    lines.extend(
        [
            "",
            "## Worst-deviation plot",
            "",
            "![Worst deviations]({})".format(plot_name),
            "",
            "This report is generated from the comparison JSON. It does not "
            "modify the approved expectation manifest.",
        ]
    )
    return "\n".join(lines) + "\n"


def write_worst_deviation_plot(report, plot_file):
    """Write a standard bar plot of per-output worst deviations."""
    path = Path(plot_file)
    path.parent.mkdir(parents=True, exist_ok=True)
    results = report["results"]
    labels = [result["output"] for result in results]
    deviations = [result["worst_deviation"] for result in results]
    colors = ["#c0392b" if not result["passed"] else "#2e8b57"
              for result in results]

    figure, axis = plt.subplots(figsize=(8, max(3, len(results) * 0.5)))
    axis.barh(labels, deviations, color=colors)
    axis.set_xlabel("Worst deviation")
    axis.set_title("Worst deviation by selected output")
    figure.tight_layout()
    figure.savefig(path, dpi=150)
    plt.close(figure)
    return path


def write_comparison_artifacts(report_file, output_dir):
    """Write Markdown and standard plots for one comparison report."""
    report = load_comparison_report(report_file)
    output_dir = Path(output_dir)
    output_dir.mkdir(parents=True, exist_ok=True)
    plot = write_worst_deviation_plot(
        report, output_dir / "worst-deviations.png"
    )
    markdown = output_dir / "comparison.md"
    markdown.write_text(
        render_comparison_markdown(report, plot.name), encoding="utf-8"
    )
    return {"markdown": markdown, "plot": plot}


def _parser():
    parser = argparse.ArgumentParser(
        description="Generate reviewer artifacts from comparison JSON."
    )
    parser.add_argument("report", help="Machine-readable comparison JSON.")
    parser.add_argument(
        "--output-dir",
        required=True,
        help="Directory for generated Markdown and plot artifacts.",
    )
    return parser


def main(argv=None):
    """CLI entry point for reviewer comparison artifacts."""
    args = _parser().parse_args(argv)
    try:
        artifacts = write_comparison_artifacts(args.report, args.output_dir)
    except ComparisonArtifactError as exc:
        print(str(exc), file=sys.stderr)
        return 1
    for artifact in artifacts.values():
        print(artifact)
    return 0


if __name__ == "__main__":
    sys.exit(main())
