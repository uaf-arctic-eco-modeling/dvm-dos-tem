{
    "general": {
        "output_global_attributes": {
            "run_name": "Demo dvmdostem run",
            "description": "A basic test run. Data is not scientifically sound."
        }
    },
    "IO": {
        "parameter_dir": "/mnt/exacloud/ejafarov_woodwellclimate_org/wiemip/Special_spin_Wetland_split/batch_1/parameters/",
        "hist_climate_file": "/mnt/exacloud/ejafarov_woodwellclimate_org/wiemip/Special_spin_Wetland_split/batch_1/input/historic-climate.nc",
        "proj_climate_file": "/mnt/exacloud/ejafarov_woodwellclimate_org/wiemip/Special_spin_Wetland_split/batch_1/input/projected-climate.nc",
        "veg_class_file": "/mnt/exacloud/ejafarov_woodwellclimate_org/wiemip/Special_spin_Wetland_split/batch_1/input/vegetation.nc",
        "drainage_file": "/mnt/exacloud/ejafarov_woodwellclimate_org/wiemip/Special_spin_Wetland_split/batch_1/input/drainage.nc",
        "soil_texture_file": "/mnt/exacloud/ejafarov_woodwellclimate_org/wiemip/Special_spin_Wetland_split/batch_1/input/soil-texture.nc",
        "co2_file": "/mnt/exacloud/ejafarov_woodwellclimate_org/wiemip/Special_spin_Wetland_split/batch_1/input/co2.nc",
        "proj_co2_file": "/mnt/exacloud/ejafarov_woodwellclimate_org/wiemip/Special_spin_Wetland_split/batch_1/input/projected-co2.nc",
        "ch4_file": "/mnt/exacloud/ejafarov_woodwellclimate_org/wiemip/Special_spin_Wetland_split/batch_1/input/ch4.nc",
        "proj_ch4_file": "/mnt/exacloud/ejafarov_woodwellclimate_org/wiemip/Special_spin_Wetland_split/batch_1/input/projected-ch4.nc",
        "topo_file": "/mnt/exacloud/ejafarov_woodwellclimate_org/wiemip/Special_spin_Wetland_split/batch_1/input/topo.nc",
        "fri_fire_file": "/mnt/exacloud/ejafarov_woodwellclimate_org/wiemip/Special_spin_Wetland_split/batch_1/input/fri-fire.nc",
        "hist_exp_fire_file": "/mnt/exacloud/ejafarov_woodwellclimate_org/wiemip/Special_spin_Wetland_split/batch_1/input/historic-explicit-fire.nc",
        "proj_exp_fire_file": "/mnt/exacloud/ejafarov_woodwellclimate_org/wiemip/Special_spin_Wetland_split/batch_1/input/projected-explicit-fire.nc",
        "runmask_file": "/mnt/exacloud/ejafarov_woodwellclimate_org/wiemip/Special_spin_Wetland_split/batch_1/input/run-mask.nc",
        "output_dir": "/mnt/exacloud/ejafarov_woodwellclimate_org/wiemip/Special_spin_Wetland_split/batch_1/output/",
        "output_spec_file": "/mnt/exacloud/ejafarov_woodwellclimate_org/wiemip/Special_spin_Wetland_split/batch_1/config/output_spec.csv",
        "output_monthly": 1,
        "output_nc_eq": 0,
        "output_nc_sp": 1,
        "output_nc_tr": 1,
        "output_nc_sc": 1,
        "output_interval": 10
    },
    "calibration-IO": {
        "unique_pid_tag": "",
        "caldata_tree_loc": "/tmp/batch_1"
    },
    "stage_settings": {
        "restart_mode": "restart",
        "inter_stage_pause": false,
        "pr": {
            "env": true,
            "bgc": false,
            "nfeed": false,
            "avlnflg": false,
            "baseline": false,
            "dsb": false,
            "dsl": false,
            "dyn_lai": false
        },
        "eq": {
            "env": true,
            "bgc": true,
            "nfeed": true,
            "avlnflg": true,
            "baseline": true,
            "dsb": false,
            "dsl": true,
            "dyn_lai": true
        },
        "sp": {
            "env": true,
            "bgc": true,
            "nfeed": true,
            "avlnflg": true,
            "baseline": true,
            "dsb": false,
            "dsl": true,
            "dyn_lai": true
        },
        "tr": {
            "env": true,
            "bgc": true,
            "nfeed": true,
            "avlnflg": true,
            "baseline": true,
            "dsb": false,
            "dsl": true,
            "dyn_lai": true
        },
        "sc": {
            "env": true,
            "bgc": true,
            "nfeed": true,
            "avlnflg": true,
            "baseline": true,
            "dsb": false,
            "dsl": true,
            "dyn_lai": true
        }
    },
    "model_settings": {
        "cell_timelimit": 0,
        "dynamic_lai": 1,
        "baseline_start": 1901,
        "baseline_end": 1931,
        "ch4": true,
        "run-on": false,
        "groundwater": false
    }
}
