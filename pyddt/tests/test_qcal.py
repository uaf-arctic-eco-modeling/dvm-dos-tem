import json
import sys

import pytest

from pyddt.util import qcal


def test_qcal_rank_reports_signed_relative_deviation():
  # QCal expresses the difference between a modeled value and its calibration
  # target as a signed relative deviation.
  assert qcal.qcal_rank(100.0, 110.0) == pytest.approx(0.1)
  assert qcal.qcal_rank(100.0, 90.0) == pytest.approx(-0.1)


def test_measure_calibration_quality_json_averages_scalar_outputs(
    tmp_path, monkeypatch
):
  # The legacy doctest created several model JSON outputs and compared their
  # average with calibration targets. Keep that behavior here, but use small
  # deterministic files instead of running the model or retired test data.
  output_files = []
  for index, value in enumerate([110.0, 90.0]):
    output_file = tmp_path / "{}.json".format(index)
    output_file.write_text(json.dumps({
        "CMT": "CMT05",
        "MossDeathC": value,
        "CarbonShallow": value,
        "CarbonDeep": value,
        "CarbonMineralSum": value,
        "OrganicNitrogenSum": value,
        "AvailableNitrogenSum": value,
    }))
    output_files.append(str(output_file))

  monkeypatch.setattr(
      qcal.util.param,
      "percent_ecosys_contribution",
      lambda *args, **kwargs: 1.0,
  )
  # Exclude PFT-specific targets so this test focuses on the six whole-
  # ecosystem values handled by the scalar JSON path.
  monkeypatch.setattr(
      qcal.util.param,
      "is_ecosys_contributor",
      lambda *args, **kwargs: False,
  )

  targets = {
      "CMT05": {
          # Calibration targets are grouped by the community type detected in
          # the model output. These values represent the approved reference
          # values used by the legacy QCal workflow.
          "MossDeathC": 100.0,
          "CarbonShallow": 100.0,
          "CarbonDeep": 100.0,
          "CarbonMineralSum": 100.0,
          "OrganicNitrogenSum": 100.0,
          "AvailableNitrogenSum": 100.0,
      }
  }
  results = qcal.measure_calibration_quality_json(
      output_files,
      ref_params_dir=str(tmp_path),
      ref_targets=targets,
  )

  assert len(results) == 6
  assert {result["ctname"] for result in results} == {
      "MossDeathC",
      "CarbonShallow",
      "CarbonDeep",
      "CarbonMineralSum",
      "OrganicNitrogenSum",
      "AvailableNitrogenSum",
  }
  assert all(result["value"] == pytest.approx(100.0) for result in results)
  assert all(result["truth"] == pytest.approx(100.0) for result in results)
  assert all(result["qcr"] == pytest.approx(0.0) for result in results)
  assert all(result["qcr_w"] == pytest.approx(0.0) for result in results)


def test_qcal_loads_targets_and_formats_json_report(tmp_path, monkeypatch):
  # QCal accepts a calibration_targets.py module from the run's calibration
  # directory. The old doctest described this as the reference target file
  # copied alongside a model run.
  targets_dir = tmp_path / "calibration"
  targets_dir.mkdir()
  (targets_dir / "calibration_targets.py").write_text(
      "calibration_targets = {"
      "'meta': {}, "
      "'example': {'cmtnumber': 5, 'CarbonShallow': 100.0}"
      "}\n"
  )
  monkeypatch.delitem(sys.modules, "calibration_targets", raising=False)

  calibration = qcal.QCal(
      jsondata_path=str(tmp_path / "json"),
      ref_targets_dir=str(targets_dir),
      ref_params_dir=str(tmp_path / "parameters"),
  )
  # Report formatting is independent of the model run. Stub the calculation
  # result so the test checks the public report contract without requiring
  # NetCDF or JSON model output files.
  monkeypatch.setattr(
      calibration,
      "json_qcal",
      lambda: [{"cmt": "CMT05", "qcr": 0.1, "qcr_w": 0.05}],
  )

  report = calibration.report("json")

  assert "modeled data: {}/json".format(tmp_path) in report
  assert "pixel(y,x): (n/a,n/a)" in report
  assert "CMT: {'CMT05'}" in report
  assert "QCR: 0.1" in report
  assert "Weighted QCR: 0.05" in report


def test_qcal_report_requires_a_supported_data_source(tmp_path, monkeypatch):
  # QCal supports two model-output sources: calibration JSON files and
  # standard NetCDF output files. Other source names are invalid.
  targets_dir = tmp_path / "calibration"
  targets_dir.mkdir()
  (targets_dir / "calibration_targets.py").write_text(
      "calibration_targets = {'example': {'cmtnumber': 5}}\n"
  )
  monkeypatch.delitem(sys.modules, "calibration_targets", raising=False)
  calibration = qcal.QCal(ref_targets_dir=str(targets_dir))

  with pytest.raises(RuntimeError, match="must specify which data source"):
    calibration.report("csv")
