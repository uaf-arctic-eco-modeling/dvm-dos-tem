import json
from pathlib import Path

from pyddt.util.comparison_artifacts import write_comparison_artifacts
from pyddt.util.scientific_objective import evaluate_expectation
from test_scientific_objective import BUNDLE_LOCK, _write_fixture


MANIFEST = (
    Path(__file__).parent / "fixtures/scientific_objective/stage_balances.json"
)


def test_write_comparison_artifacts_creates_markdown_and_plot(tmp_path):
    _write_fixture(
        tmp_path,
        [0.0, 0.0001, 0.25],
        [0.0, 0.0002, -0.0001],
    )
    report = evaluate_expectation(MANIFEST, tmp_path, BUNDLE_LOCK)
    report_path = tmp_path / "comparison.json"
    report_path.write_text(json.dumps(report))

    artifacts = write_comparison_artifacts(report_path, tmp_path / "artifacts")

    markdown = artifacts["markdown"].read_text()
    assert artifacts["plot"].is_file()
    assert "# Scientific-subjective comparison" in markdown
    assert "restart-stage-workflow" in markdown
    assert "dvmdostem-standard" in markdown
    assert "git:0123456789abcdef" in markdown
    assert "absolute_tolerance" in markdown
    assert "0.2502" in markdown
    assert "![Worst deviations](worst-deviations.png)" in markdown
