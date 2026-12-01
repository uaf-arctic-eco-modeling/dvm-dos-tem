import pathlib

import pyddt.util.outspec as outspec


REPO_ROOT = pathlib.Path(__file__).resolve().parents[2]
OUTPUT_SPEC = REPO_ROOT / "config" / "output_spec.csv"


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
