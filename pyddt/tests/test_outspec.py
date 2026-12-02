import pathlib
import shutil

import pyddt.util.outspec as outspec


REPO_ROOT = pathlib.Path(__file__).resolve().parents[2]
OUTPUT_SPEC = REPO_ROOT / "config" / "output_spec.csv"


def _copy_output_spec(tmp_path):
    tmp_path.mkdir(parents=True, exist_ok=True)
    output_spec = tmp_path / "output_spec.csv"
    shutil.copy(OUTPUT_SPEC, output_spec)
    return output_spec


def test_output_spec_can_disable_and_enable_a_variable(tmp_path):
    data = outspec.csv_file_to_data_dict_list(str(OUTPUT_SPEC))
    disabled = outspec.all_vars_off(data)

    assert all(
        line[resolution] in ("", "invalid", "forced")
        for line in disabled
        for resolution in (
            "Yearly",
            "Monthly",
            "Daily",
            "PFT",
            "Compartments",
            "Layers",
        )
    )

    outspec.toggle_on_variable(disabled, "AVLN", "yearly layer")
    output_file = tmp_path / "output_spec.csv"
    outspec.write_data_to_csv(disabled, str(output_file))
    reloaded = outspec.csv_file_to_data_dict_list(str(output_file))

    avln = next(line for line in reloaded if line["Name"] == "AVLN")
    assert avln["Yearly"] == "y"
    assert avln["Layers"] == "l"
    assert avln["Monthly"] == ""
    assert avln["Daily"] == "invalid"


def test_output_spec_reports_available_variable_options():
    data = outspec.csv_file_to_data_dict_list(str(OUTPUT_SPEC))
    avln = next(line for line in data if line["Name"] == "AVLN")

    assert outspec.list_var_options(avln, "AVLN") == [
        "Yearly",
        "Monthly",
        "Layers",
    ]


def test_output_spec_summary_reports_only_enabled_variables(tmp_path, capsys):
    output_spec = _copy_output_spec(tmp_path)

    assert outspec.cmdline_entry(["--summary", str(output_spec)]) == 0
    original_summary = capsys.readouterr().out
    assert "GPP" in original_summary
    assert "AVLN" not in original_summary

    assert outspec.cmdline_entry(["--empty", str(output_spec)]) == 0
    assert outspec.cmdline_entry(["--summary", str(output_spec)]) == 0
    empty_summary = capsys.readouterr().out
    assert "GPP" not in empty_summary

    assert outspec.cmdline_entry(
        [str(output_spec), "--on", "AVLN", "yearly", "layer"]
    ) == 0
    assert outspec.cmdline_entry(["--summary", str(output_spec)]) == 0
    enabled_summary = capsys.readouterr().out
    assert "AVLN" in enabled_summary


def test_output_spec_maximum_resolution_commands_enable_available_outputs(
    tmp_path, capsys
):
    yearly_spec = _copy_output_spec(tmp_path / "yearly")
    assert outspec.cmdline_entry(
        ["--max-yearly", str(yearly_spec)]
    ) == 0
    capsys.readouterr()
    yearly_data = outspec.csv_file_to_data_dict_list(str(yearly_spec))
    assert all(
        line["Yearly"] != ""
        for line in yearly_data
        if line["Yearly"] != "invalid"
    )

    monthly_spec = _copy_output_spec(tmp_path / "monthly")
    assert outspec.cmdline_entry(
        ["--max-monthly", str(monthly_spec)]
    ) == 0
    capsys.readouterr()
    monthly_data = outspec.csv_file_to_data_dict_list(str(monthly_spec))
    assert all(
        line["Monthly"] != ""
        for line in monthly_data
        if line["Monthly"] != "invalid"
    )

    maximum_spec = _copy_output_spec(tmp_path / "maximum")
    assert outspec.cmdline_entry(
        ["--max-output", str(maximum_spec)]
    ) == 0
    capsys.readouterr()
    maximum_data = outspec.csv_file_to_data_dict_list(str(maximum_spec))
    assert all(
        value != ""
        for line in maximum_data
        for key, value in line.items()
        if key in (
            "Yearly",
            "Monthly",
            "Daily",
            "PFT",
            "Compartments",
            "Layers",
        )
        and value not in ("invalid", "forced")
    )


def test_output_spec_empty_command_disables_all_optional_resolutions(tmp_path):
    output_spec = _copy_output_spec(tmp_path)

    assert outspec.cmdline_entry(["--empty", str(output_spec)]) == 0

    data = outspec.csv_file_to_data_dict_list(str(output_spec))
    assert all(
        value in ("", "invalid", "forced")
        for line in data
        for key, value in line.items()
        if key in (
            "Yearly",
            "Monthly",
            "Daily",
            "PFT",
            "Compartments",
            "Layers",
        )
    )


def test_output_spec_reports_npp_options(capsys):
    assert outspec.cmdline_entry(
        ["--show-options", "NPP", str(OUTPUT_SPEC)]
    ) == 0

    assert capsys.readouterr().out.strip() == (
        "['Yearly', 'Monthly', 'PFT', 'Compartments']"
    )
