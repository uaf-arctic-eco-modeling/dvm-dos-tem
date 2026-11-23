  /*
 *  Cohort.cpp
 *
 * Purpose: call TEM core processes at community (cohort)-level within a common grid
 *
 * History:
 *   June 28, 2011, by F.-M. Yuan:
 *     (1) Recoding based on DOS-TEM's code;
 *     (2) DVM concepts added
 *
 * Important Notes:
 *   (1) There are two sets of 'ed', 'bd': one set is for 'vegetation'
 *       with multiple PFTs; and another set is the integrated for all.
 *       These two is not same for PFTs, but same for 'ground'
 *
 */

#include <string>
#include <map>

#include <boost/assign/list_of.hpp> // for 'list_of()'

#include "../include/TEMLogger.h"
#include "../include/TEMUtilityFunctions.h"

#include "../include/Cohort.h"

extern src::severity_logger< severity_level > glg;

Cohort::Cohort() {
  BOOST_LOG_SEV(glg, info) << "Cohort constructor; instantiating a cohort object.";
}

Cohort::Cohort(int y, int x, ModelData* modeldatapointer):
    y(y), x(x), md(modeldatapointer) {

  BOOST_LOG_SEV(glg, info) << "Cohort constructor NEW STYLE!";
  
  BOOST_LOG_SEV(glg, info) << "Looking up and setting lat/lon for cohort...";
  std::pair<float, float> latlon = temutil::get_latlon(modeldatapointer->hist_climate_file, y, x);
  this->lat = latlon.first;
  this->lon = latlon.second;

  BOOST_LOG_SEV(glg, info) << "Make a CohortData...";
  this->cd = CohortData(); // empty? / uninitialized? / undefined? values...

  if (modeldatapointer->force_cmt >= 0) {
    this->cd.cmttype = modeldatapointer->force_cmt;
  } else {
    this->cd.cmttype = temutil::get_veg_class(modeldatapointer->veg_class_file, y, x);
  }
  this->cd.drainage_type = temutil::get_drainage_class(modeldatapointer->drainage_file, y, x);
  this->cd.cell_slope = temutil::get_scalar<double>(modeldatapointer->topo_file, "slope", y, x);
  this->cd.cell_aspect = temutil::get_scalar<double>(modeldatapointer->topo_file, "aspect", y, x);
  this->cd.cell_elevation = temutil::get_scalar<double>(modeldatapointer->topo_file, "elevation", y, x);

  BOOST_LOG_SEV(glg, info) << "Next, we build a CohortLookup object, properly configured with parameter directory and community type.";
  this->chtlu = CohortLookup( modeldatapointer->parameter_dir, temutil::cmtnum2str(cd.cmttype) );
  
  BOOST_LOG_SEV(glg, info) << "Create the vegetation object...";
  this->veg = Vegetation(this->cd.cmttype, modeldatapointer);
  this->soilbgc = Soil_Bgc();

  // might need to set the cd* and the ed* ???

  BOOST_LOG_SEV(glg, debug) << "Construct Climate object ...";

  //On construction we assume historic climate, which will be
  // overwritten by projected climate later when necessary.
  this->climate = Climate(modeldatapointer->hist_climate_file, modeldatapointer->co2_file, y, x);

  if(modeldatapointer->get_ch4_module()){
    this->climate.load_ch4(modeldatapointer->ch4_file);
  }

    // adding catch for regional simulations to circumvent config file and minimize additional ch4 related processes in non-wetlands
  if(this->cd.cmttype == 6 || this->cd.cmttype == 31 || this->cd.cmttype == 32 || this->cd.cmttype == 55 || this->cd.cmttype == 61 || this->cd.cmttype == 75 || this->cd.cmttype == 92 || this->cd.cmttype == 93){
    modeldatapointer->set_ch4_module(true);
  } else {
    modeldatapointer->set_ch4_module(false);
  }

  cd.groundwater_status = modeldatapointer->get_groundwater_status();
  cd.runon_status = modeldatapointer->get_runon_status();

  this->climate.baseline_start = modeldatapointer->baseline_start;
  this->climate.baseline_end = modeldatapointer->baseline_end;
  //Prepare averaged input set for EQ stage
  this->climate.prep_avg_climate();

  // Build a mineral info object
  MineralInfo mineral_info = MineralInfo(modeldatapointer->soil_texture_file, y, x);

  // setup the ground with the mineral info object
  this->ground = Ground(mineral_info);

  BOOST_LOG_SEV(glg, debug) << "Setup the fire information, defaulting to HISTORIC explicit data.";
  this->fire = WildFire(modeldatapointer->fri_fire_file, 
    modeldatapointer->hist_exp_fire_file, this->cd.cell_slope, this->cd.cell_aspect, this->cd.cell_elevation, y, x);
  
  if (modeldatapointer->get_thermokarst_module()){
    BOOST_LOG_SEV(glg, debug) << "Setup the thermokarst information.";
    this->thermokarst = Thermokarst(modeldatapointer->hist_exp_thermokarst_file, 
    this->cd.cell_slope, this->cd.cell_aspect, this->cd.cell_elevation, y, x);
    // Load ground ice content from input to calculate excess ice
    this->cd.ground_ice_percentage = temutil::get_ground_ice(modeldatapointer->ground_ice_file, y, x);
  }

  this->soilenv = Soil_Env();
  
  // this seems to set a lot of pointers...
  // This might need to be the last step in creating a cohort...
  // after all the other components are ready...
  this->initialize_internal_pointers();
  
  // using initialize_internal_pointers() should obviate the need for this:
  // hack...
  //CohortData* cdp = &(this->cd);
  this->veg.setCohortData( &(this->cd) );

  
/*

  // domain
  Ground ground;

  // processes
  Vegetation_Env vegenv[NUM_PFT];
  Snow_Env snowenv;
  Soil_Env soilenv;
  SoilParent_Env solprntenv;

  Vegetation_Bgc vegbgc[NUM_PFT];

  // data
  EnvData ed[NUM_PFT];
  BgcData bd[NUM_PFT];
  EnvData * edall;
  BgcData * bdall;

  //FirData * fd;   // this for all PFTs and their soil

  Integrator vegintegrator[NUM_PFT];
  Integrator solintegrator;

*/

}

Cohort::~Cohort() {
};

/** Loads data from the projected explicit fire input file into internal datastructures. */
void Cohort::load_proj_explicit_fire(const std::string& proj_exp_fire_file){
  fire.load_projected_explicit_data(proj_exp_fire_file, y, x);
}

void Cohort::load_proj_explicit_thermokarst(const std::string& proj_exp_thermokarst_file){
  thermokarst.load_projected_explicit_data(proj_exp_thermokarst_file, y, x);
}

/** Provides necessary data to Climate for loading projected climate data*/
void Cohort::load_proj_climate(const std::string& proj_climate_file){
  climate.load_proj_climate(proj_climate_file, y, x);
}

void Cohort::load_proj_co2(const std::string& proj_co2_file){
  climate.load_proj_co2(proj_co2_file);
}

void Cohort::load_ch4(const std::string& ch4_file){
  climate.load_ch4(ch4_file);
}


// initialization of pointers used in modules called here
void Cohort::initialize_internal_pointers() {

  // FIX: what if edall, bdall and fd are all NULL at this point!!!
  //      ?? This may not be a problem...they seem to get re-pointed later...

  // ecosystem domain
  veg.setCohortData(&cd);
  veg.setCohortLookup(&chtlu);
  ground.setBgcData(bdall);
  ground.setCohortLookup(&chtlu);

  // vegetation module pointers
  for (int i=0; i<NUM_PFT; i++) {
    veg.setEnvData(i, &ed[i]);
    veg.setBgcData(i, &bd[i]);
    vegenv[i].setCohortLookup(&chtlu);
    vegenv[i].setEnvData(&ed[i]);
    vegenv[i].setFirData(fd);
    vegbgc[i].setCohortLookup(&chtlu);
    vegbgc[i].setCohortData(&cd);
    vegbgc[i].setEnvData(&ed[i]);
    vegbgc[i].setBgcData(&bd[i]);
  }

  //snow-soil module pointers
  snowenv.setGround(&ground);
  snowenv.setCohortLookup(&chtlu);
  snowenv.setCohortData(&cd);
  snowenv.setEnvData(edall);
  soilenv.setGround(&ground);
  soilenv.setCohortLookup(&chtlu);
  soilenv.setCohortData(&cd);
  soilenv.setEnvData(edall);
  solprntenv.setGround(&ground);
  solprntenv.setEnvData(edall);
  soilbgc.setGround(&ground);
  soilbgc.setCohortLookup(&chtlu);
  soilbgc.setCohortData(&cd);
  soilbgc.setEnvData(edall);
  soilbgc.setBgcData(bdall);
  soilbgc.setFirData(fd);
  //fire module pointers
  fire.setCohortLookup(&chtlu);
  fire.setCohortData(&cd);
  fire.setAllEnvBgcData(edall, bdall);

  for (int i=0; i<NUM_PFT; i++) {
    fire.setBgcData(&bd[i], i);
  }

  fire.setFirData(fd);

  // thermokarst module pointers
  thermokarst.setCohortLookup(&chtlu);
  thermokarst.setCohortData(&cd);
  thermokarst.setAllEnvBgcData(edall, bdall);

  for (int i=0; i<NUM_PFT; i++) {
    thermokarst.setBgcData(&bd[i], i);
  }
  thermokarst.setThermokarstData(tkdata);

  //BGC states change integration module pointers
  for (int i=0; i<NUM_PFT; i++) {
    vegintegrator[i].setBgcData(&bd[i]);
    vegintegrator[i].setVegetation_Bgc(&vegbgc[i]);
  }

  solintegrator.setBgcData(bdall);
  solintegrator.setSoil_Bgc(&soilbgc);
};

//The following 'set...' functions allow initialized data pointers
//  outside be used here
void Cohort::setModelData(ModelData* mdp) {
  md = mdp;
};

void Cohort::setProcessData(EnvData * alledp, BgcData * allbdp, FirData *fdp, ThermokarstData * tdp) {
  edall = alledp;
  bdall = allbdp;
  fd = fdp;
  tkdata = tdp;
  bdall->cd = &cd;
  edall->cd = &cd;

  for (int i=0; i<NUM_PFT; i++) {
    bd[i].cd = &cd;
    ed[i].cd = &cd;
  }
};

//re-initializing for a new community of all PFTs sharing same
//  atm/snow-soil domains within a grid
void Cohort::initialize_state_parameters() {

  // 7/10/2015 EXPERIMENT. Seems to help with soil temperature, but TDeep still comes out nan
  edall->update_from_climate(this->climate, 0, 0);
  for (int ipft = 0; ipft < NUM_PFT; ++ipft) {
    this->ed[ipft].update_from_climate(this->climate, 0, 0);
  }

  veg.initializeState();      // <==== mostly set values from chtlu...
  veg.initializeParameter();  // <==== mostly set values from chtlu...

  // pft needs to be initialized individually for 'envmodule' and 'bgcmodule'
  for (int ip=0; ip<NUM_PFT; ip++) {
    vegenv[ip].ipft = ip;
    vegbgc[ip].ipft = ip;
    //set-up paramters for vegetation processes
    vegenv[ip].initializeParameter();
    vegbgc[ip].initializeParameter();

    vegbgc[ip].initializeState();
    vegenv[ip].initializeState();
  }

  // initialize dimension/structure for snow-soil
  // first read in the default initial parameter for snow/soil
  ground.initParameter(); // doesn't seem to touch any Layers...

  snowenv.initializeParameter();
  soilenv.initializeParameter();
  soilbgc.initializeParameter();
  ground.initDimension();   // read-in snow/soil structure from 'chtlu', does not appear to touch Layer objects...?

  // FIX THIS!
  // reset the soil texture data from grid-level soil.nc, rather than 'chtlu',
  // Note that the mineral layer structure is already defined above
  //if (md->runmode.compare("multi") == 0) {
  //  float z = 0;
  //
  //  for (int i = 0; i < ground.mineralinfo.num; i++) {
  //    z += ground.mineralinfo.dz[i];
  //
  //    if (z <= 0.30) {   //assuming the grid top-soil texture is for top 30 cm
  //      BOOST_LOG_SEV(glg, warn) << "NOT IMPLEMENTED YET!!! Setting mineral texture...";
  //      //ground.mineralinfo.texture[i] = gd->topsoil;
  //    } else {
  //      BOOST_LOG_SEV(glg, warn) << "NOT IMPLEMENTED YET!!! Setting mineral texture...";
  //      //ground.mineralinfo.texture[i] = gd->botsoil;
  //    }
  //  }
  //}


  // Set-up the snow-soil-soilparent structure
  // snow updated daily, while soil dimension at monthly
  ground.initLayerStructure(&cd.d_snow, &cd.m_soil);

  cd.d_soil = cd.m_soil;

  //initializing snow/soil/soilparent env state
  //  conditions after layerStructure done
  snowenv.initializeNewSnowState(); //Note: ONE initial snow layer as new snow

  soilenv.initializeState();

  solprntenv.initializeState();

  this->getSoilFineRootFrac_Monthly();

  // initializing soil bgc state conditions
  soilbgc.initializeState();

  //integrating the individual 'bd' initial conditions into
  //  'bdall' initial conditions, if veg involved
  getBd4allveg_monthly();

  // fire processes
  fd->init();

  fire.initializeState();

  fire.initializeParameter();

  // thermokarst processes - these do not do anything but following convention
  tkdata->init();

  thermokarst.initializeState();
  
  BOOST_LOG_SEV(glg, debug) << "Done with Cohort::initStatepar()!  " << ground.layer_report_string("depth thermal ptr desc");
}

//void Cohort::prepareAllDrivingData() {
//
//  // FIX: as of 8/13/2015, this function is never being called...
//  // climate monthly data for all atm years
//
//  //fire driving data (if input) for all years
//  if (!md->get_friderived() && !md->runeq) {
//    fire.prepareDrivingData();
//  }
//};

// climate daily data for one year
// 08-27-2015 UNUSED
//void Cohort::prepareDayDrivingData(const int & yrindx, const int & usedatmyr) {
//  //default climate/co2 setting
//  bool changeclm = true;
//  bool changeco2 = true;
//
//  if (md->runeq) {
//    changeclm = false;
//    changeco2 = false;
//  } else if (md->runsp) {
//    changeco2 = false;
//  }
//
//  // preparing ONE year daily driving data
//  if (true/*timer->eqend*/) {
//    //run the model after eq stage, climate and co2
//    //  driver controlled by setting in control file.
//    if (md->changeclimate == 1) {
//      changeclm = true;
//    } else if (md->changeclimate == -1) {
//      changeclm = false;
//    }
//
//    if (md->changeco2 == 1) {
//      changeco2 = true;
//    } else if (md->changeco2 == -1) {
//      changeco2 = false;
//    }
//
//  } else {
//    //run the model at eq stage, climate and co2
//    //  driver not controlled by setting in control file.
//  }
//};

void Cohort::updateMonthly(const int & yrcnt, const int & currmind,
                           const int & dinmcurr, std::string stage) {

  BOOST_LOG_SEV(glg, info) << "Cohort::updateMonthly. Year: "
                            << yrcnt << " Month: " << currmind << " dinmcurr: "
                            << dinmcurr;

  //
  if(currmind==0) {

    cd.beginOfYear();

    // cd.dsbinterpolationcounter/ dsbinterpolationyrs
    // localized counter to not be confused with ysd used
    // exclusively for cmt change related parameter interpolation

    if(cd.dsbinterpolation){
      interpolateSoilParameters();
    }

    // if(>x_years_from_disturbance){ // come up with a way of working out if dsb has occurred... 
    //   interpolateSoilParameters(); // variable DISTURBANCE_HAS_HAPPENED?
    //                                // LAST_DISTURBANCE_MNTH == -9999
    //                                // LAST_DISTURBANCE_YEAR == -9999
    // }
    // updateDSB record somewhere maybe runnner that a disturbance has happened
    // if we record year and month of disturbance (will need to compare both)
    // Do we need to track multiple disturbance (many years and months)
    // OR most recent disturbance (just months)
    // we want to know how long since disturbance for interpolation
    // IF we store year and month of disturbance
    // initialize to an invalid value or track both year and month of disturbance
    // 
    // months since disturbance!
  }

  BOOST_LOG_SEV(glg, debug) << "Clean up before a month starts.";
  cd.beginOfMonth();
  if(md->get_envmodule()) {
  
    BOOST_LOG_SEV(glg, debug) << "RIGHT BEFORE updateMonthlyEnv()"
                              << ground.layer_report_string("depth thermal ptr");
  
    BOOST_LOG_SEV(glg, info) << "Run the environmental module - updates water/thermal processes to get (bio)physical conditions.";
    updateMonthly_Env(currmind, dinmcurr);
    
    BOOST_LOG_SEV(glg, debug) << "RIGHT AFTER updateMonthlyEnv() yr:"
                              << yrcnt << " m:" << currmind << " "
                              << ground.layer_report_string("depth thermal ptr");

  }

  BOOST_LOG_SEV(glg, debug) << "Update the current dimension/structure of veg-snow/soil column (domain).";
  updateMonthly_DIMveg(currmind, md->get_dynamic_lai_module());
  updateMonthly_DIMgrd(currmind, md->get_dslmodule());

  if(md->get_bgcmodule()) {
    BOOST_LOG_SEV(glg, debug) << "Run the BGC processes to get the C/N fluxes.";
    BOOST_LOG_SEV(glg, debug) << "RIGHT BEFORE updateMonthly_Bgc()" << ground.layer_report_string("depth CN");
    updateMonthly_Bgc(currmind, dinmcurr);
    BOOST_LOG_SEV(glg, debug) << "RIGHT AFTER updateMonthly_Bgc()" << ground.layer_report_string("depth CN");

  }

  if(md->get_dsbmodule()) {
    BOOST_LOG_SEV(glg, debug) << "Run the disturbance model.";
    updateMonthly_Dsb(yrcnt, currmind, stage);
  }

  BOOST_LOG_SEV(glg, debug) << "Clean up at the end of the month";
  cd.endOfMonth();
  BOOST_LOG_SEV(glg, debug) << "Soil aggregation at end of month";
  //This call clears m_soid and updates it to the proper summed values
  // from m_sois. This is especially important after fire, because
  // otherwise the model enters the next month's integration with
  // old values.
  this->bdall->soil_updatePools(currmind);

  if(currmind == 11) {
    BOOST_LOG_SEV(glg, debug) << "Clean up at end of year.";

    cd.endOfYear();
  }

  BOOST_LOG_SEV(glg, debug) << "Synchronize the RestartData object with the model's state...";
  this->set_restartdata_from_state();
  BOOST_LOG_SEV(glg, debug) << "TODO: ouput some data!";
};

/////////////////////////////////////////////////////////////////////////////////

/////////////////////////////////////////////////////////
//Environment Module Calling at monthly time-step, but involving daily time-step loop
/////////////////////////////////////////////////////////
void Cohort::updateMonthly_Env(const int & currmind, const int & dinmcurr) {
  BOOST_LOG_NAMED_SCOPE("env")
  //Yuan: note that the Veg-Env module calling is for a few PFTs within ONE cohort
  //  1) ed calling is done for each PFTs within the module
  //  2) Env-module calling is done for one PFT, so needs loop for vegetation-relevant processes

  // (i) the n factor for soil temperature calculation from Tair

  //20180913
  //Prior to this, there was an attempt to modify nfactor based on
  //season and whether the pft was coniferous or deciduous. While that
  //might be more accurate if done correctly, that code had been commented 
  //out for years, and so was removed. 
  //Value from Klene 2001 (summer values) and Kade 2006.
  //edall->d_soid.nfactor = 0.9; //using seasonally dynamic nfactors (below)

  // (ii)Initialize the yearly/monthly accumulators, which are accumulating at the end of month/day in 'ed'
  for (int ip=0; ip<NUM_PFT; ip++) {
    // PROBLEM: looks like cd.d_veg.vegcov is not initialized yet??? (-77777).
    // Looks like the m_veg.vegcov is...so we will use it instead...
    if (cd.m_veg.vegcov[ip] > 0.0) {
      if(currmind==0) {
        ed[ip].atm_beginOfYear();
        ed[ip].veg_beginOfYear();
        ed[ip].grnd_beginOfYear();
      }

      ed[ip].atm_beginOfMonth();
      ed[ip].veg_beginOfMonth();
      ed[ip].grnd_beginOfMonth();
    }
  }

  //
  if(currmind==0) { // zero all (most?) of the EnvData.y_atms values...
    edall->atm_beginOfYear();
    edall->veg_beginOfYear();
    edall->grnd_beginOfYear();
  }

  edall->atm_beginOfMonth();
  edall->veg_beginOfMonth();
  edall->grnd_beginOfMonth();

  // (iii) daily light/water processes at plant canopy
  double tdrv, daylength;
  BOOST_LOG_NAMED_SCOPE("D") {
  for(int id = 0; id < dinmcurr; id++) {
    int doy = temutil::day_of_year(currmind, id);

    BOOST_LOG_SEV(glg, debug) << "Beginning of Env module's day loop."
                              << " midx=" << currmind
                              << " id=" << id
                              << " doy=" << doy << ground.layer_report_string("depth thermal hydro ptr");

    daylength = temutil::length_of_day(this->lat, doy);

    //Kade 2006 found summer nfactors of 1.17-1.24 for undisturbed tundra
    // and winter nfactors ~0.38-0.57 (for soil, not snow)
    // Karunaratne and Burn 2003 found that winter nfactors depend on
    // snow thickness, especially for snow thickness < 60cm.
    // When there is snow cover in dvm-dos-tem, the nfactor determines the
    // relationship between the air temp and the snow surface temp.
    // Raleigh et al 2013 showed that dewpoint temperature is the best
    // proxy for snow surface temperature. In the future we can bring in
    // that calculation; for now, just use air surface temp in winter (Raleigh
    // shows it's well-correlated but air tends to be warmer by ~5 deg C).

    edall->d_soid.nfactor = soilenv.envpar.nfactor_s; //summer nfactor (max nfactor)
    //If airtemp is freezing, use winter nfactor
    if(tdrv <= 0.0){
      edall->d_soid.nfactor = soilenv.envpar.nfactor_w;
    }


    /* Daily processes for a Cohort, Environmental module...
       Have to use our Climate object to update our EnvData objects's daily
       climate arrays.

       Climate carries daily data for a whole year in 1D vectors

       EnvData carries single values for temp, co2, prec, rainfall, snowfall,
       nirr, par, and vapor pressure.

       NOTE: Climate must have already setup its daily structures!

    */
    this->edall->update_from_climate(climate, currmind, id);

    //Initialize some daily variables for 'ground'
    cd.beginOfDay();
    edall->grnd_beginOfDay();
    for(int ip=0; ip<NUM_PFT; ip++){
      ed[ip].grnd_beginOfDay();
    }
    //'edall' in 'atm' must be assgined to that in 'ed' for each PFT
    assignAtmEd2pfts_daily();

    for (int ip=0; ip<NUM_PFT; ip++) {
      if (cd.d_veg.vegcov[ip] > 0.0) {
        if (cd.d_veg.nonvascular[ip] <= 0) {   // for vascular plants
          // get the soil moisture controling factor on plant transpiration
          double frootfr[MAX_SOI_LAY];

          for (int i=0; i<MAX_SOI_LAY; i++) {
            frootfr[i] = cd.m_soil.frootfrac[i][ip];
          }

          //d_vegd.btran and d_soid.r_e_ij are outputs
          ed[ip].d_vegd.btran = soilenv.getSoilTransFactor(
                                     ed[ip].d_soid.r_e_ij,
                                     ground.fstsoill, frootfr);
          //ed[ip].d_vegd.btran = 0.0;

          //for (int il=0; il<MAX_SOI_LAY; il++) {
          //  ed[ip].d_vegd.btran += ed[ip].d_soid.fbtran[il];
          //}

        } else {
        // for NON-VASCULAR plants - needs further algorithm development
          double rh = ed[ip].d_atmd.vp / ed[ip].d_atmd.svp;

          if ( rh >= 0.60 || (ed[ip].d_soid.sws[0] > 0.60) ) {
            ed[ip].d_vegd.btran = 1.0;
          } else {
            ed[ip].d_vegd.btran = 0.0;
          }
        }

        // calculate vegetation light/water dynamics at daily timestep
        vegenv[ip].updateRadiation(cd.m_veg.lai[ip], cd.m_veg.fpc[ip]);
        vegenv[ip].updateWaterBalance(daylength, cd.m_veg.lai[ip], cd.m_veg.fpc[ip]);
      }
    }

    //CLM3 Equation 7.82
    //Effective root fraction per layer as a weighted sum over PFTs
    double eq782_num[MAX_SOI_LAY];
    double eq782_den[MAX_SOI_LAY];
    //il starts at one to skip the moss layer
    for(int il=0; il<MAX_SOI_LAY; il++){
      eq782_num[il] = 0.;
      eq782_den[il] = 0.;
      for(int ip=0; ip<NUM_PFT; ip++){

        eq782_num[il] += ed[ip].d_soid.r_e_ij[il] * ed[ip].d_v2a.tran * cd.d_veg.fpc[ip];
        eq782_den[il] += ed[ip].d_v2a.tran * cd.d_veg.fpc[ip];

      }

      if(eq782_den[il] == 0){
        edall->d_soid.r_e_i[il] = 0;
      }
      else{
        edall->d_soid.r_e_i[il] = eq782_num[il] / eq782_den[il];
      }

      if(edall->d_soid.r_e_i[il] != edall->d_soid.r_e_i[il]){
        BOOST_LOG_SEV(glg, warn) << "NaN in r_e_i";
      }

    }

    //CLM3 Equation 7.81
    double weighted_veg_tran = 0.;
    for(int ip=0; ip<NUM_PFT; ip++){
      weighted_veg_tran += ed[ip].d_v2a.tran * cd.d_veg.fpc[ip];
    }
    if(weighted_veg_tran != weighted_veg_tran){
      BOOST_LOG_SEV(glg, warn) << "weighted_veg_tran is NaN";
    }

    //CLM3 Equation 7.80
    //
    //updatesoilSM stuff. Do here or there?

    // integrating daily 'veg' portion in 'ed' of all PFTs for 'edall'
    getEd4allveg_daily();

    //accumulating daily soil trans factor into edall
    getSoilTransfactor4all_daily();

    /*
        if (cd.year==1 && doy==37){
          cout<<"checking";
        }
    //*/
    tdrv = edall->d_atms.ta;
    //Snow-soil Env-module: ground/soil temperatur e- moisture
    //  dynamics at daily timestep
    //note: hydrology is done separately for snow and soil,
    //      but thermal process is done as a continuous column
    //      so, thermal process (including phase changing) is carried
    //      out before hydrological process

    //snow-soil temperature, including snow-melting and
    //  soil water phase changing
    soilenv.updateDailyGroundT(tdrv, daylength);
    //snow water/thickness changing - must be done after 'T' because of melting
    snowenv.updateDailyM(tdrv);
    //Capture daily snow water equivalent and thickness for NetCDF output
    edall->daily_swesum[id] = edall->d_snws.swesum;
    edall->daily_snowthick[id] = edall->d_snws.snowthick;

    //get the new bottom drainage layer and its depth
    ground.setDrainL();
    soilenv.updateDailySM(weighted_veg_tran);  //soil moisture
    //Copy daily water uptake values to storage array for output
    for(int il=0; il<MAX_SOI_LAY; il++){
      edall->daily_root_water_uptake[id][il] = soilenv.root_water_up[il];
      edall->daily_percolation[id][il] = soilenv.richards.percolation[il];
    }

    // save the variables to daily 'edall' (Note: not PFT specified)
    soilenv.retrieveDailyTM(ground.toplayer, ground.lstsoill);

    //Propogates some daily values (specifically Front data)
    // into edall from each ed
    getEd4allgrnd_daily();

    //sharing the 'ground' portion in 'edall' with each pft 'ed'
    assignGroundEd2pfts_daily();

    getEd4land_daily();  // integrating 'veg' and 'ground' into 'land'

    //update Snow structure at daily timestep (for soil structure
    //  at yearly timestep in ::updateMonthly_DIMgrd)
    ground.retrieveSnowDimension(&cd.d_snow);
    ground.retrieveSnowDimension(&cd.d_snow);

    cd.endOfDay(dinmcurr); //this must be done first, because it's needed below

    //accumulate daily vars into monthly for 'ed' of each PFT
    for (int ip=0; ip<NUM_PFT; ip++) {
      if (cd.d_veg.vegcov[ip] > 0.0) {
        ed[ip].atm_endOfDay(dinmcurr, id);
        ed[ip].veg_endOfDay(dinmcurr);
        ed[ip].grnd_endOfDay(dinmcurr, doy);

        // accumulate yearly vars at the last day of a month
        if(id==dinmcurr-1) {
          ed[ip].atm_endOfMonth();
          ed[ip].veg_endOfMonth(currmind);
          ed[ip].grnd_endOfMonth(currmind);
        }
      }
    }

    //accumulate daily vars into monthly for 'ed' of all pfts
    edall->atm_endOfDay(dinmcurr, id);
    edall->veg_endOfDay(dinmcurr); //be sure 'getEd4allpfts_daily' called above
    edall->grnd_endOfDay(dinmcurr, doy);

    // accumulate yearly vars at the last day of a month for all pfts
    if(id==dinmcurr-1) {
      edall->atm_endOfMonth();
      edall->veg_endOfMonth(currmind);
      edall->grnd_endOfMonth(currmind);
    }

  }} // end of day loop (and named scope)
}

///////////////////////////////////////////////////////////////////////////////////////////
// Biogeochemical Module Calling at monthly timestep
///////////////////////////////////////////////////////////////////////////////////////////
void Cohort::updateMonthly_Bgc(const int & currmind, const int & dinmcurr) {
  BOOST_LOG_NAMED_SCOPE("bgc");
  //
  if(currmind==0) {
    for (int ip=0; ip<NUM_PFT; ip++) {
      if (cd.m_veg.vegcov[ip]>0.) {
        bd[ip].veg_beginOfYear();
        bd[ip].soil_beginOfYear();
        bd[ip].land_beginOfYear();
      }
    }

    bdall->veg_beginOfYear();
    bdall->soil_beginOfYear();
    bdall->land_beginOfYear();
  }

  bdall->soil_beginOfMonth();

  // vegetation BGC module calling
  for (int ip=0; ip<NUM_PFT; ip++) {
    if (cd.m_veg.vegcov[ip]>0.) {
      vegbgc[ip].prepareIntegration(md->get_nfeed());
      vegintegrator[ip].updateMonthlyVbgc();
      vegbgc[ip].afterIntegration();
      bd[ip].veg_endOfMonth(currmind); // yearly data accumulation

      if(currmind==11) {
        vegbgc[ip].adapt_c2n_ratio_with_co2(ed->y_l2a.eet, ed->y_l2a.pet, 0.0, ed->y_atms.co2);
        //const double & yreet, const double & yrpet, const double & initco2, const double & currentco2
        bd[ip].veg_endOfYear();
      }
    }
  }

  getBd4allveg_monthly(); // integrating the monthly pfts' 'bd' to allveg 'bdall'
  bdall->veg_endOfMonth(currmind); // yearly data accumulation

  if(currmind==11) {
    bdall->veg_endOfYear();
  }

  BOOST_LOG_SEV(glg, debug) << "RIGHT BEFORE soil integration (midx=" << currmind << "): " << ground.layer_report_string("depth CN desc");

  // soil BGC module calling
  soilbgc.prepareIntegration(md->get_nfeed(), md->get_avlnflg(),
                             md->get_baseline());
  soilbgc.clear_del_structs();

  // daily soil bgc processes
  // Running ch4 calculations prior to updateMonthlySbgc
  // So accrued daily ch4 production and oxidation
  // alter SOM pools and CO2 emission
  for (int id = 0; id < dinmcurr; id++){
    int doy = temutil::day_of_year(currmind, id);

    if(md->get_ch4_module()){
      soilbgc.CH4Flux(currmind, id);
    }

    bdall->soil_endOfDay(dinmcurr, doy);
  }

  solintegrator.updateMonthlySbgc(MAX_SOI_LAY);
  soilbgc.afterIntegration();

  bdall->soil_endOfMonth(currmind);   // yearly data accumulation
  bdall->land_endOfMonth();

  //sharing the 'ground' portion in 'bdall' with each pft 'bd'
  assignSoilBd2pfts_monthly();
  BOOST_LOG_SEV(glg, debug) << "RIGHT AFTER soil integration (midx=" << currmind << "): " << ground.layer_report_string("depth CN desc hydro");

};

void Cohort::updateMonthly_Dsb(const int & yrind, const int & currmind, std::string stage) {
  BOOST_LOG_NAMED_SCOPE("dsb");
  // This should also have a module control setting but this will likely 
  // be assigned during wildfire development
  updateMonthly_Fir(yrind, currmind, stage);
  
  if(md->get_thermokarst_module()){
    updateMonthly_Thermokarst(yrind, currmind, stage);
    cd.drainage_type = 1;
    md->set_runon_status(true);
    md->set_groundwater_status(true);
  }
  
  //updateMonthly_Flood(...)

  // if fd.rolb > 0.75 * OLT

  if(md->cmt_change
     && fire.getSeverity(yrind) >= 1 // we may this to be based on remaining OLT
     && cd.mthsdist == 0){
    cmtChange(currmind);
    cd.dsbinterpolation = true;
    // hardcoded switch to poorly-drained (provided input is not already set to 1).
    // could add gradual change of baseflow (1-0) in dsb interpolation?
    cd.drainage_type = 1;
    // turn-on ch4 after disturbance has occurred.
    // md->set_ch4_module(true); Needs to be on otherwise inputs are not loaded!
    md->set_runon_status(true);
    md->set_groundwater_status(true);
  }
}

/** Fire Disturbance module. */
void Cohort::updateMonthly_Fir(const int & year, const int & midx, std::string stage) {
  BOOST_LOG_NAMED_SCOPE("fire")

  // FIX ?? not sure this may no longer be necessary??
  // FIX? should this get moved into the "if fire" block?, or do we always zero out the FirData values?
  if(cd.mthsdist >= fire.getFRI()*12){
    fd->fire_a2soi.orgn = 0.0;
  }
  if (midx == 0) {
    fd->beginOfYear();
  }

  // see if it is an appropriate time to burn
  if ( fire.should_ignite(year, midx, stage) ) {

    BOOST_LOG_SEV(glg, debug) << "Right before fire.burn(..)  " << ground.layer_report_string();

    // Fire!
    //  - Update C/N pools for each pft through 'bd', but not soil structure.
    //  - Soil root fraction also updated through 'cd'.
    fire.burn(year);
    
    BOOST_LOG_SEV(glg, debug) << "Right after fire.burn(..)  " << ground.layer_report_string();

    BOOST_LOG_SEV(glg, debug) << "Collect burned veg C/N from individual pfts into bdall...";
    for (int ip=0; ip<NUM_PFT; ip++) {
      if (cd.m_veg.vegcov[ip]>0.) {
        for (int i=0; i<NUM_PFT_PART; i++) {
          bdall->m_vegs.c[i]    += bd[ip].m_vegs.c[i];
          bdall->m_vegs.strn[i] += bd[ip].m_vegs.strn[i];
        }
        bdall->m_vegs.labn    += bd[ip].m_vegs.labn;
        bdall->m_vegs.call    += bd[ip].m_vegs.call;
        bdall->m_vegs.strnall += bd[ip].m_vegs.strnall;
        bdall->m_vegs.nall    += bd[ip].m_vegs.nall;
        bdall->m_vegs.deadc   += bd[ip].m_vegs.deadc;
        bdall->m_vegs.deadn   += bd[ip].m_vegs.deadn;
      }
    }

    BOOST_LOG_SEV(glg, debug) << "Post-burn, assign the updated C/N pools to double linked layer matrix in ground...";
    soilbgc.assignCarbonBd2LayerMonthly();

    BOOST_LOG_SEV(glg, debug) << "Post-burn, adjust soil structure...";
    ground.adjustSoilAfterburn(); // must call after soilbgc.assignCarbonBd2LayerMonthly()

    BOOST_LOG_SEV(glg, debug) << "Post-burn, save the data back to 'bdall'...";
    soilbgc.assignCarbonLayer2BdMonthly();

    BOOST_LOG_SEV(glg, debug) << "Post-burn, update all other pft's 'bd'...";
    assignSoilBd2pfts_monthly();

    BOOST_LOG_SEV(glg, debug) << "Post-burn, update cd, ground, fine root fraction...";
    cd.yrsdist = 0;
    cd.mthsdist = 0;
    ground.retrieveSnowDimension(&cd.d_snow);
    ground.retrieveSoilDimension(&cd.m_soil);
    cd.d_soil = cd.m_soil;
    cd.y_soil = cd.m_soil;
    getSoilFineRootFrac_Monthly();

  } else {
    BOOST_LOG_SEV(glg, debug) << "Not time for a fire. Nothing to do.";
  }

  //Transfer monthly fire data, regardless of burn
  year_fd[midx] = *fd;
  fd->clear();
}

/** Thermokarst Disturbance module. */
void Cohort::updateMonthly_Thermokarst(const int & year, const int & midx, std::string stage) {
  BOOST_LOG_NAMED_SCOPE("thermokarst")

  // This does not currently doesn't do anything
  if (midx == 0) {
    tkdata->beginOfYear();
  }

  // see if it is an appropriate time to initiate
  if (thermokarst.should_initiate(year, midx, stage)) {

    BOOST_LOG_SEV(glg, debug) << "Right before thermokarst.initiate(..)  " << ground.layer_report_string();

    // removing half the maximum thaw depth or previous years ald to account
    // for some residual organic material
    double thaw = max(ground.getThawDepth(), edall->prev_year_ald) * 0.5;
 
    // Calculate the total water and ice in the layers down to 
    // thaw (thermokarst removal depth) for redistribution after
    // disturbance
    
    // Using ice profile generic profile data (e.g dz) for the rest of 
    // the method as this should be identical between variable profiles
    auto ice_profile = ground.get_variable_bylayer(&Layer::ice, "ice");
    auto liq_profile = ground.get_variable_bylayer(&Layer::liq, "liquid");
    std::array<double, MAX_SOI_LAY> depths = ice_profile.z;

    std::cout << std::fixed << std::setprecision(5);
    std::cout << std::setw(12) << "Depth"
              << std::setw(12) << "Ice"
              << std::setw(12) << "Liq" << '\n';

    // Used for calculating potential ice and water lost to thermokarst
    double thaw_water = 0.0;

    // Calculating ground ice fraction from inputs
    double ground_ice_fraction = cd.ground_ice_percentage * 0.01;


    /*
    
    
    ground_ice_fraction = ground_ice_percentage/100
    excess_ice = ground_ice_fraction - ice (by layer)

    

    add to layer loop

        // This should be from an input file
    // Prescribing the maximum ice content in soils for this gridcell
    double excess_ice_fraction = 0.75;
    // Calculate ice mass to compare with ice content in thawed layers
    double excess_ice_mass = excess_ice_fraction * thaw  * DENICE; //[kg/m2] == mm;
    
    */
    // defining excess ice and ground ice mass to be calculated based on each layer 
    // ice contents and ground ice input
    double excess_ice = 0.0;
    double ground_ice_mass = 0.0;

    for (int il = 0; il < ice_profile.count; ++il) {
      // Checking for the thaw depth being within a layer
      if (depths[il] < thaw && depths[il+1] > thaw){
        // calculate ground ice mass and excess ice 
        ground_ice_mass = ground_ice_fraction * DENICE * ice_profile.dz[il];
        excess_ice = ground_ice_mass - ice_profile.values[il];
        // this should be the percentage of water within the layer up to the removal depth - needs checking
        thaw_water += (excess_ice + liq_profile.values[il]) / (thaw - depths[il]) / (ice_profile.dz[il]);
      }
      else if (depths[il] <= thaw){
        std::cout << std::setw(12) << depths[il]
                  << std::setw(12) << ice_profile.values[il]
                  << std::setw(12) << liq_profile.values[il]
                  << '\n';
        // calculate ground ice mass and excess ice 
        ground_ice_mass = ground_ice_fraction * DENICE * ice_profile.dz[il];
        excess_ice = ground_ice_mass - ice_profile.values[il];
        thaw_water += excess_ice + liq_profile.values[il];
      }
      else{
        break;
      }
    }
    std::cout << "ground ice mass: " << ground_ice_fraction * DENICE * thaw << "\n";
    std::cout << "thaw water mass: " << thaw_water << "\n";

    BOOST_LOG_SEV(glg, debug) << "There is " << thaw_water << "kg/m^2 water equivalent (ice + liq) in the Thermokarst removal depth, with excess ice estimation.\n";

    if(thaw < 0.0){
      BOOST_LOG_SEV(glg, debug) << "Negative thaw depth or active layer depth value. Error in thermokarst prediction.";
    } else if(thaw == 0.0){
      BOOST_LOG_SEV(glg, debug) << "Soil column is completely frozen. No thermokarst can occur.";
    } else{
      thermokarst.setThawDepth(thaw);
      thermokarst.initiate(year);
      BOOST_LOG_SEV(glg, debug) << "Right after thermokarst.initiate(..)  " << ground.layer_report_string();

      // BOOST_LOG_SEV(glg, debug) << "Collect burned veg C/N from individual pfts into bdall...";
    
      for (int ip=0; ip<NUM_PFT; ip++) {
        if (cd.m_veg.vegcov[ip]>0.) {
          for (int i=0; i<NUM_PFT_PART; i++) {
            bdall->m_vegs.c[i] += bd[ip].m_vegs.c[i];
            bdall->m_vegs.strn[i] += bd[ip].m_vegs.strn[i];
          }
          bdall->m_vegs.labn += bd[ip].m_vegs.labn;
          bdall->m_vegs.call += bd[ip].m_vegs.call;
          bdall->m_vegs.strnall += bd[ip].m_vegs.strnall;
          bdall->m_vegs.nall += bd[ip].m_vegs.nall;
          bdall->m_vegs.deadc += bd[ip].m_vegs.deadc;
          bdall->m_vegs.deadn += bd[ip].m_vegs.deadn;
        }
      }

      BOOST_LOG_SEV(glg, debug) << "Post-thermokarst, assign the updated C/N pools to double linked layer matrix in ground...";
      soilbgc.assignCarbonBd2LayerMonthly();

      BOOST_LOG_SEV(glg, debug) << "Post-thermokarst, adjust soil structure...";
      // Update mineral soil properties
      ground.updateMineralProperties(&cd.m_soil);

      // May need to rename the below function as it is generic to soil removal
      ground.adjustSoilAfterburn(); // must call after soilbgc.assignCarbonBd2LayerMonthly()

      Layer* currl = ground.fstsoill;

      // Loop through and redistribute thaw water in them
      while (currl != nullptr && thaw_water>0.0){
        std::cout << "layer " << currl->solind << " has " << currl->getVolAir() << " fractional air space \n";
        // Check whether there is space in the layer
        if (currl->getVolAir()>0.0){
          // convert air space to a water mass for distribution
          double extra_liq = currl->getVolAir() * currl->dz * DENLIQ;
          currl->liq += extra_liq;
          thaw_water -= extra_liq;
          BOOST_LOG_SEV(glg, debug) << "Adding " << extra_liq << "to soil layer (solind) " << currl->solind;
        } 
        currl = currl->nextl;
      }

      // add remainder to magic puddle
      if (thaw_water>0.0){
        edall->d_soi2l.magic_puddle += thaw_water;
        thaw_water = 0.0;
      }

      BOOST_LOG_SEV(glg, debug) << "Post-thermokarst, save the data back to 'bdall'...";
      soilbgc.assignCarbonLayer2BdMonthly();

      BOOST_LOG_SEV(glg, debug) << "Post-thermokarst, update all other pft's 'bd'...";
      assignSoilBd2pfts_monthly();

      BOOST_LOG_SEV(glg, debug) << "Post-thermokarst, update cd, ground, fine root fraction...";
      cd.yrsdist = 0;
      cd.mthsdist = 0;
      ground.retrieveSnowDimension(&cd.d_snow);
      ground.retrieveSoilDimension(&cd.m_soil);
      cd.d_soil = cd.m_soil;
      cd.y_soil = cd.m_soil;
      getSoilFineRootFrac_Monthly();

      // Transfer monthly thermokarst data, regardless
      year_tkdata[midx] = *tkdata;
      tkdata->clear();
    }  
  } else { // checking whether thermokarst is expected due to input forcing
    BOOST_LOG_SEV(glg, debug) << "Not time for thermokarst. Nothing to do.";
  }
}

/** Dynamic Vegetation Module function. */
void Cohort::updateMonthly_DIMveg(const int & currmind, const bool & dynamic_lai_module) {
  BOOST_LOG_NAMED_SCOPE("DIMveg");
  BOOST_LOG_SEV(glg, debug) << "A sample log message in DVM ...";

  // Switch for using dynamic LAI (calculated on the fly as a function of vegc)
  // or static LAI which is read in thru the CohortLookup::static_lai parameter.
  // The CohortLookup::static_lai parameter is generally fed from the 
  // cmt_dimvegetation.txt parameter file, with the 12 static_lai values (monthly).
  if (dynamic_lai_module) {
    // If the module in enabled, then use the value from the ModelData instance
    // the ModelData instance is set from the config file. So it would be
    // possible to have the module enabled, but the user has set the config
    // file to use static LAI. Seems funky.
    veg.update_LAI_from_vegc = md->dynamic_LAI;
  } else {
    veg.update_LAI_from_vegc = false;
  }

  // vegetation standing age
  // tentatively set to a common age from 'ysf' - year since fire -
  //   should have more varability based on PFT types
  for (int ip=0; ip<NUM_PFT; ip++) {
    if (cd.m_veg.vegcov[ip]>0.) {
      cd.m_veg.vegage[ip] = cd.yrsdist;

      if (cd.m_veg.vegage[ip]<=0) {
        cd.m_vegd.foliagemx[ip] = 0.;
      }
    }
  }

  // update monthly phenological variables (factors used for GPP), and LAI
  veg.phenology(currmind);
  veg.updateLai(currmind); // this must be done after phenology
  //LAI updated above for each PFT, but FPC
  //   (foliage percent cover) may need adjustment
  veg.updateFpc();
  veg.updateVegcov();
  veg.updateFrootfrac();
};

/** Dynamic Soil Layer Module Function. */
void Cohort::updateMonthly_DIMgrd(const int & currmind, const bool & dslmodule) {
  BOOST_LOG_NAMED_SCOPE("DIMgrd");

  BOOST_LOG_SEV(glg, debug) << "Beginning of updateMonthly_DIMgrd(midx=" << currmind << "):" << ground.layer_report_string("depth CN desc");

  // re-call the 'bdall' soil C contents and assign them to the double-linked layer matrix
  soilbgc.assignCarbonBd2LayerMonthly();

  //only update the thickness at begin of year, since it is a slow process
  if(dslmodule && currmind==0) {
    // calculate the OSL layer thickness from C contents
    ground.updateOslThickness5Carbon(ground.fstsoill);

    // above callings didn't modify the layer matrix structure in case that
    // some layers may be getting too thick or too thin due to C content
    // dynamics then, re-do layer division or combination is necessary
    // for better thermal/hydrological simulation
    if (cd.hasnonvascular && ground.moss.type<=0) {  //
      double prvpft = 0.0;

      for (int ip=0; ip<NUM_PFT; ip++) {
        if (cd.m_veg.nonvascular[ip] != I_vascular) {
          //FIX The following should be refined by at least taking the moss type
          //  with the largest percent cover.
          if (cd.m_veg.vegcov[ip] > prvpft) {
            ground.moss.type = cd.d_veg.nonvascular[ip];
          }
        }
      }
    }

    ground.redivideSoilLayers();
    // and save the bgc data in double-linked structure back to 'bdall'
    soilbgc.assignCarbonLayer2BdMonthly();
  }

  // update soil dimension
  ground.retrieveSoilDimension(&cd.m_soil);

  getSoilFineRootFrac_Monthly();

  cd.d_soil = cd.m_soil;      //soil dimension remains constant in a month
  // update all soil 'bd' to each pft

  assignSoilBd2pfts_monthly();
  BOOST_LOG_SEV(glg, debug) << "END of updateMonthly_DIMgrd((midx=" << currmind << "):" << ground.layer_report_string("depth CN desc");

}

/** Adjusting fine root fraction in soil */
void Cohort::getSoilFineRootFrac_Monthly() {
  double mossthick = cd.m_soil.mossthick;
  double totfrootc = 0.0;   // fine root C summed for all PFTs

  for (int ip=0; ip<NUM_PFT; ip++) {
    if (cd.m_veg.vegcov[ip]>0.) {
      double layertop, layerbot;
      // covert PFT 10-layer root fraction to acculative ones for interpolating
      double cumrootfrac[MAX_ROT_LAY];
      cumrootfrac[0] = cd.m_veg.frootfrac[0][ip];

      for (int il=1; il<MAX_ROT_LAY; il++) {
        cumrootfrac[il] = cumrootfrac[il-1] + cd.m_veg.frootfrac[il][ip];
      }

      // calculate soil fine root fraction from PFT's 10-rootlayer structure
      // note: At this point, soil fine root fraction ACTUALLY IS
      //       ROOT BIOMASS C distribution along soil profile!
      //       In other words, the variable names are misleading as the value
      //       has been converted from a fraction (which is what is input
      //       in the parameter file) to a pool using the thickness of the layer
      for (int il=0; il<cd.m_soil.numsl; il++) {
        if (cd.m_soil.type[il] > 0) {   // non-moss soil layers only
          layertop = cd.m_soil.z[il] - mossthick;
          layerbot = cd.m_soil.z[il] + cd.m_soil.dz[il] - mossthick;
          cd.m_soil.frootfrac[il][ip] = assignSoilLayerRootFrac(layertop,
                                                                layerbot,
                                                                cumrootfrac,
                                                                ROOTTHICK);
//          cd.m_soil.frootfrac[il][ip] *= bd[ip].m_vegs.c[I_root];  // root C
//          totfrootc += cd.m_soil.frootfrac[il][ip];
        }
      } // end m_soil.numsl loop
    } // end veg.cov[ip] > 0.0
  } // end PFT loop

  // soil fine root fraction - adjusted by both vertical distribution
  //   and root biomass of all PFTs
/*  for (int ip=0; ip<NUM_PFT; ip++) {
    if (cd.m_veg.vegcov[ip]>0.) {
      for (int il=0; il<cd.m_soil.numsl; il++) {
        if (cd.m_soil.type[il]>0 && cd.m_soil.frootfrac[il][ip]>0.) {// non-moss soil layers only
          cd.m_soil.frootfrac[il][ip] /= totfrootc;
        } else {
          cd.m_soil.frootfrac[il][ip] = 0.;
        }
      }
    }
  }*/
}

double Cohort::assignSoilLayerRootFrac(const double & topz, const double & botz,
                                       const double cumrootfrac[MAX_ROT_LAY],
                                       const double dzrotlay[MAX_ROT_LAY]) {
  // determine soil layer's location in the root layer matrix
  int indxtop = -1;
  int indxbot = -1;
  double zrotlay[MAX_ROT_LAY];  // root layer top
  zrotlay[0] = 0.;

  for (int i=1; i<MAX_ROT_LAY; i++) {
    zrotlay[i] = zrotlay[i-1]+dzrotlay[i];

    if (topz >= zrotlay[i-1] && topz<zrotlay[i]) {
      indxtop = i-1;
    }

    if ((botz >= zrotlay[i-1] && botz<zrotlay[i]) ||
        (i==MAX_ROT_LAY-1 && botz>=zrotlay[i])) {
      indxbot = i-1;
      break;
    }
  }

  // Calculating fine root fraction in a layer by linear interpolation
  double frfrac=0.;
  double sumfractop = 0.0;
  double sumfracbot = 0.0;

  if (indxtop >= 0. && indxbot>=0) {
    if (indxtop == 0) {
      sumfractop = (cumrootfrac[indxtop] / dzrotlay[indxtop]) * topz;
    } else {
      sumfractop = (cumrootfrac[indxtop]-cumrootfrac[indxtop-1])
                   / dzrotlay[indxtop]
                   * (topz-zrotlay[indxtop])+cumrootfrac[indxtop-1];
    }

    if (indxbot == 0) {
      sumfracbot = cumrootfrac[indxbot]/dzrotlay[indxbot]*botz;
    } else {
      sumfracbot = (cumrootfrac[indxbot]-cumrootfrac[indxbot-1])
                   / dzrotlay[indxbot]
                   * (botz-zrotlay[indxbot])+cumrootfrac[indxbot-1];
    }

    frfrac = sumfracbot - sumfractop;

    if (frfrac<0.0) {
      frfrac = 0.0;
    }
  } else {
    frfrac = 0.;
  }

  return frfrac;
};


/////////////////////////////////////////////////////////////////////
// The following are for 'ed', 'bd' data integration from individual PFTs to all Vegetation
// Or, assign the 'atm' and 'ground' to each PFT
////////////////////////////////////////////////////////////////////////////////////////////

// assign 'atm' portion in 'edall' to all PFT's 'ed' at daily
//   (monthly/yearly not needed, which can be done in 'ed')
void Cohort::assignAtmEd2pfts_daily() {
  for (int ip=0; ip<NUM_PFT; ip++) {
    if (cd.d_veg.vegcov[ip]>0.) {
      ed[ip].d_atms = edall->d_atms;
      ed[ip].d_atmd = edall->d_atmd;
      ed[ip].d_a2l  = edall->d_a2l;
    }
  }
}

// assign 'ground' portion in 'edall' to all PFT's 'ed'
void Cohort::assignGroundEd2pfts_daily() {
  for (int ip=0; ip<NUM_PFT; ip++) {
    if (cd.d_veg.vegcov[ip]>0.) {
      ed[ip].d_snws = edall->d_snws;
      ed[ip].d_sois = edall->d_sois;
      ed[ip].d_snwd = edall->d_snwd;
      ed[ip].d_soid = edall->d_soid;
      ed[ip].d_soi2l  = edall->d_soi2l;
      ed[ip].d_soi2a  = edall->d_soi2a;
      ed[ip].d_snw2a  = edall->d_snw2a;
      ed[ip].d_snw2soi= edall->d_snw2soi;
      ed[ip].monthsfrozen  = edall->monthsfrozen;
      ed[ip].rtfrozendays  = edall->rtfrozendays;
      ed[ip].rtunfrozendays= edall->rtunfrozendays;
    }
  }
}

// integrating (fpc weighted) 'soid.fbtran' in each 'ed' to 'edall'
void Cohort::getSoilTransfactor4all_daily() {
  for (int il=0; il<MAX_SOI_LAY; il++) {
    edall->d_soid.fbtran[il] = 0.;

    for (int ip=0; ip<NUM_PFT; ip++) {
      if (cd.d_veg.vegcov[ip]>0.) {
        edall->d_soid.fbtran[il] += ed[ip].d_soid.fbtran[il];
      }
    }
  }
}

//TODO Check for other variables to be propogated to edall
void Cohort::getEd4allgrnd_daily(){
  for(int fid=0; fid<MAX_NUM_FNT; fid++){
    edall->d_sois.frontsz[fid] = ground.frntz[fid];
    edall->d_sois.frontstype[fid] = ground.frnttype[fid];
  }
}

// integrating (fpc weighted) 'veg' portion in 'edall' to all PFT's 'ed'
void Cohort::getEd4allveg_daily() {
  edall->d_vegs.rwater  = 0.;
  edall->d_vegs.snow    = 0.;
  edall->d_vegd.rc      = 0.;
  edall->d_vegd.cc      = 0.;
  edall->d_vegd.btran   = 0.;
  edall->d_vegd.m_ppfd  = 0.;
  edall->d_vegd.m_vpd   = 0.;
  edall->d_a2v.rnfl     = 0.;
  edall->d_a2v.rinter   = 0.;
  edall->d_a2v.snfl     = 0.;
  edall->d_a2v.sinter   = 0.;
  edall->d_a2v.swdown   = 0.;
  edall->d_a2v.swinter  = 0.;
  edall->d_a2v.pardown  = 0.;
  edall->d_a2v.parabsorb= 0.;
  edall->d_v2a.swrefl   = 0.;
  edall->d_v2a.evap     = 0.;
  edall->d_v2a.tran     = 0.;
  edall->d_v2a.evap_pet = 0.;
  edall->d_v2a.tran_pet = 0.;
  edall->d_v2a.sublim   = 0.;
  edall->d_v2g.swthfl   = 0.;
  edall->d_v2g.rdrip    = 0.;
  edall->d_v2g.rthfl    = 0.;
  edall->d_v2g.sdrip    = 0.;
  edall->d_v2g.sthfl    = 0.;

  for (int ip=0; ip<NUM_PFT; ip++) {
    if (cd.d_veg.vegcov[ip]>0.) {
      edall->d_vegs.rwater  += ed[ip].d_vegs.rwater;
      edall->d_vegs.snow    += ed[ip].d_vegs.snow;
      edall->d_vegd.rc      += ed[ip].d_vegd.rc;
      edall->d_vegd.cc      += ed[ip].d_vegd.cc;
      edall->d_vegd.btran   += ed[ip].d_vegd.btran;
      edall->d_vegd.m_ppfd  += ed[ip].d_vegd.m_ppfd;
      edall->d_vegd.m_vpd   += ed[ip].d_vegd.m_vpd;
      edall->d_a2v.rnfl     += ed[ip].d_a2v.rnfl;
      edall->d_a2v.rinter   += ed[ip].d_a2v.rinter;
      edall->d_a2v.snfl     += ed[ip].d_a2v.snfl;
      edall->d_a2v.sinter   += ed[ip].d_a2v.sinter;
      edall->d_a2v.swdown   += ed[ip].d_a2v.swdown;
      edall->d_a2v.swinter  += ed[ip].d_a2v.swinter;
      edall->d_a2v.pardown  += ed[ip].d_a2v.pardown;
      edall->d_a2v.parabsorb+= ed[ip].d_a2v.parabsorb;
      edall->d_v2a.swrefl   += ed[ip].d_v2a.swrefl;
      edall->d_v2a.evap     += ed[ip].d_v2a.evap;
      edall->d_v2a.tran     += ed[ip].d_v2a.tran;
      edall->d_v2a.evap_pet += ed[ip].d_v2a.evap_pet;
      edall->d_v2a.tran_pet += ed[ip].d_v2a.tran_pet;
      edall->d_v2a.sublim   += ed[ip].d_v2a.sublim;
      edall->d_v2g.swthfl   += ed[ip].d_v2g.swthfl;
      edall->d_v2g.rdrip    += ed[ip].d_v2g.rdrip;
      edall->d_v2g.rthfl    += ed[ip].d_v2g.rthfl;
      edall->d_v2g.sdrip    += ed[ip].d_v2g.sdrip;
      edall->d_v2g.sthfl    += ed[ip].d_v2g.sthfl;
    }
  }
}

// integrating 'veg' and 'ground' portion in 'edall' as 'land (community)'
// Note: this 'l2a' is monthly/yearly integrated in
//         'ed->atm_endofDay/_endofMonth'
void Cohort::getEd4land_daily() {

  for (int ip=0; ip<NUM_PFT; ip++) {
    if (cd.d_veg.vegcov[ip]>0.) {

      ed[ip].d_l2a.eet = ed[ip].d_v2a.evap + ed[ip].d_v2a.sublim
                         + ed[ip].d_v2a.tran +ed[ip].d_snw2a.sublim
                         + ed[ip].d_soi2a.evap;

      ed[ip].d_l2a.pet = ed[ip].d_v2a.evap_pet + ed[ip].d_v2a.sublim
                         + ed[ip].d_v2a.tran_pet + ed[ip].d_snw2a.sublim
                         + ed[ip].d_soi2a.evap_pet;
    }
  }

  //
  edall->d_l2a.eet = edall->d_v2a.evap + edall->d_v2a.sublim + edall->d_v2a.tran
                     + edall->d_snw2a.sublim + edall->d_soi2a.evap;

  edall->d_l2a.pet = edall->d_v2a.evap_pet + edall->d_v2a.sublim
                     + edall->d_v2a.tran_pet + edall->d_snw2a.sublim
                     + edall->d_soi2a.evap_pet;
}

// assign 'ground' portion in 'bdall' to each PFT's 'bd'
void Cohort::assignSoilBd2pfts_monthly() {
  for (int ip=0; ip<NUM_PFT; ip++) {
    if (cd.m_veg.vegcov[ip]>0.) {
      bd[ip].m_sois   = bdall->m_sois;
      bd[ip].m_soid   = bdall->m_soid;
      bd[ip].m_soi2l  = bdall->m_soi2l;
      bd[ip].m_soi2a  = bdall->m_soi2a;
      bd[ip].m_a2soi  = bdall->m_a2soi;
      bd[ip].m_soi2soi= bdall->m_soi2soi;
      // monthly update annual accumulators
      bd[ip].y_sois   = bdall->y_sois;
      bd[ip].y_soid   = bdall->y_soid;
      bd[ip].y_soi2l  = bdall->y_soi2l;
      bd[ip].y_soi2a  = bdall->y_soi2a;
      bd[ip].y_a2soi  = bdall->y_a2soi;
      bd[ip].y_soi2soi= bdall->y_soi2soi;

      for (int il=0; il<MAX_SOI_LAY; il++) {
        bd[ip].prvltrfcnque[il] = bdall->prvltrfcnque[il];
      }
    }
  }
}

// integrating (vegfrac weighted) 'veg' portion in 'bdall' to all PFT's 'bd'
void Cohort::getBd4allveg_monthly() {
  for (int i=0; i<NUM_PFT_PART; i++) {
    bdall->m_vegs.c[i]    = 0.;
    bdall->m_vegs.strn[i] = 0.;
    bdall->m_a2v.ingpp[i] = 0.;
    bdall->m_a2v.innpp[i] = 0.;
    bdall->m_a2v.gpp[i]   = 0.;
    bdall->m_a2v.npp[i]   = 0.;
    bdall->m_v2a.rg[i]    = 0.;
    bdall->m_v2a.rm[i]    = 0.;
    bdall->m_v2v.nmobil[i]  = 0.;
    bdall->m_v2v.nresorb[i] = 0.;
    bdall->m_v2soi.ltrfalc[i] = 0.; //excluding moss/lichen, for which 'litterfalling' really means moss/lichen death
    bdall->m_v2soi.ltrfaln[i] = 0.;
    bdall->m_soi2v.snuptake[i] = 0.;
  }

  bdall->m_vegs.call    = 0.;
  bdall->m_vegs.labn    = 0.;
  bdall->m_vegs.strnall = 0.;
  bdall->m_vegs.nall    = 0.;
  bdall->m_vegs.deadc   = 0.;
  bdall->m_vegs.deadn   = 0.;
  bdall->m_a2v.ingppall = 0.;
  bdall->m_a2v.innppall = 0.;
  bdall->m_a2v.gppall   = 0.;
  bdall->m_a2v.nppall   = 0.;
  bdall->m_v2a.rgall    = 0.;
  bdall->m_v2a.rmall    = 0.;
  bdall->m_v2soi.d2wdebrisc = 0.;
  bdall->m_v2soi.d2wdebrisn = 0.;
  bdall->m_v2soi.ltrfalcall = 0.;  // excluding moss/lichen
  bdall->m_v2soi.ltrfalnall = 0.;  // excluding moss/lichen
  bdall->m_v2soi.mossdeathc = 0.;
  bdall->m_v2soi.mossdeathn = 0.;
  bdall->m_v2v.nmobilall  = 0.;
  bdall->m_v2v.nresorball = 0.;
  bdall->m_soi2v.innuptake = 0.;

  for (int il=0; il<MAX_SOI_LAY; il++) {
    bdall->m_soi2v.nextract[il] = 0.;
  }

  bdall->m_soi2v.lnuptake   = 0.;
  bdall->m_soi2v.snuptakeall= 0.;

  for (int ip=0; ip<NUM_PFT; ip++) {
    if (cd.m_veg.vegcov[ip]>0.) {
      bdall->m_v2soi.d2wdebrisc += bd[ip].m_v2soi.d2wdebrisc;
      bdall->m_v2soi.d2wdebrisn += bd[ip].m_v2soi.d2wdebrisn;

      for (int i=0; i<NUM_PFT_PART; i++) {
        bdall->m_vegs.c[i]    += bd[ip].m_vegs.c[i];
        bdall->m_vegs.strn[i] += bd[ip].m_vegs.strn[i];
        bdall->m_a2v.ingpp[i] += bd[ip].m_a2v.ingpp[i];
        bdall->m_a2v.innpp[i] += bd[ip].m_a2v.innpp[i];
        bdall->m_a2v.gpp[i]   += bd[ip].m_a2v.gpp[i];
        bdall->m_a2v.npp[i]   += bd[ip].m_a2v.npp[i];
        bdall->m_v2a.rg[i]    += bd[ip].m_v2a.rg[i];
        bdall->m_v2a.rm[i]    += bd[ip].m_v2a.rm[i];
        bdall->m_v2v.nmobil[i] += bd[ip].m_v2v.nmobil[i];
        bdall->m_v2v.nresorb[i]+= bd[ip].m_v2v.nresorb[i];

        if (cd.m_veg.nonvascular[ip]==0) {
          bdall->m_v2soi.ltrfalc[i] += bd[ip].m_v2soi.ltrfalc[i];
          bdall->m_v2soi.ltrfaln[i] += bd[ip].m_v2soi.ltrfaln[i];
        }

        bdall->m_soi2v.snuptake[i] += bd[ip].m_soi2v.snuptake[i];
      }

      bdall->m_vegs.labn    += bd[ip].m_vegs.labn;
      bdall->m_vegs.call    += bd[ip].m_vegs.call;
      bdall->m_vegs.strnall += bd[ip].m_vegs.strnall;
      bdall->m_vegs.nall    += bd[ip].m_vegs.nall;
      bdall->m_vegs.deadc   += bd[ip].m_vegs.deadc;
      bdall->m_vegs.deadn   += bd[ip].m_vegs.deadn;
      bdall->m_a2v.ingppall += bd[ip].m_a2v.ingppall;
      bdall->m_a2v.innppall += bd[ip].m_a2v.innppall;
      bdall->m_a2v.gppall   += bd[ip].m_a2v.gppall;
      bdall->m_a2v.nppall   += bd[ip].m_a2v.nppall;
      bdall->m_v2a.rgall    += bd[ip].m_v2a.rgall;
      bdall->m_v2a.rmall    += bd[ip].m_v2a.rmall;

      if (cd.m_veg.nonvascular[ip]==0) {
        bdall->m_v2soi.ltrfalcall += bd[ip].m_v2soi.ltrfalcall;
        bdall->m_v2soi.ltrfalnall += bd[ip].m_v2soi.ltrfalnall;
      }

      if (cd.m_veg.nonvascular[ip]>0) {
        //NOTE: non-vascular plants' litterfalling
        //  (mortality) is for death moss layer C
        bdall->m_v2soi.mossdeathc += bd[ip].m_v2soi.mossdeathc;
        bdall->m_v2soi.mossdeathn += bd[ip].m_v2soi.mossdeathn;
      }

      bdall->m_v2v.nmobilall += bd[ip].m_v2v.nmobilall;
      bdall->m_v2v.nresorball += bd[ip].m_v2v.nresorball;
      bdall->m_soi2v.innuptake+= bd[ip].m_soi2v.innuptake;

      for (int il=0; il<cd.m_soil.numsl; il++) {
        bdall->m_soi2v.nextract[il] += bd[ip].m_soi2v.nextract[il];
      }

      bdall->m_soi2v.lnuptake += bd[ip].m_soi2v.lnuptake;
      bdall->m_soi2v.snuptakeall += bd[ip].m_soi2v.snuptakeall;
    } // end of 'vegcov[ip]>0'
  }

  // below litter-fall vertical distribution needed to integrate from each PFT's
  double sumrtltrfall = 0.;

  for (int il=0; il<cd.m_soil.numsl; il++) {
    bdall->m_v2soi.rtlfalfrac[il] = 0.0;

    for (int ip=0; ip<NUM_PFT; ip++) {
      if (cd.m_veg.vegcov[ip] > 0.0) {
        bd[ip].m_v2soi.rtlfalfrac[il] = cd.m_soil.frootfrac[il][ip];

        bdall->m_v2soi.rtlfalfrac[il] += bd[ip].m_v2soi.rtlfalfrac[il] *
                                         bd[ip].m_v2soi.ltrfalc[I_root];

      }
    }

    sumrtltrfall +=bdall->m_v2soi.rtlfalfrac[il];
  }

  for (int il=0; il<cd.m_soil.numsl; il++) {
    if (sumrtltrfall>0) {
      bdall->m_v2soi.rtlfalfrac[il] /=sumrtltrfall;
    } else {
      bdall->m_v2soi.rtlfalfrac[il] = 0.;
    }
  }
}

/**
 * Changing CMT vegetation following disturbance, reloading 
 * vegetation parameters, and redistributing carbon and 
 * nitrogen pools based on new init and C:N values
 */
void Cohort::cmtChange(const int & currmind){
  // Determine cmt to succeed to (for testing we are
  // using cmt1 -> cmt3)
  std::string new_cmt = "CMT51";
  // define whether subsidence parameter changes should
  // take place.
  bool subsidence = true;

  // Load relevant parameters from new CMT
  chtlu.cmtcode = new_cmt;
  // reset cohort data cmt type
  cd.cmttype = temutil::cmtcode2num(chtlu.cmtcode);

  // reinitializing vegetation parameters - there are several
  // duplicated function calls and some manual rewrites further
  // down in this function which would be good to rework and
  // tidy, but so far this is functioning for vegetation
  // change.
  chtlu.loadVegetationParams();
  veg.initializeParameter();
  veg.initializeState();

  // reassign pools to new PFTs
  double cpool = 0.0;
  double npool = 0.0;
  double labnpool = 0.0;

  // Looping over previous set of PFTs to accumulate remaining
  // carbon and nitrogen pools
  for(int ip=0; ip<NUM_PFT; ip++){

    if(cd.m_veg.vegcov[ip]>0.){//only check PFTs that exist

      labnpool += bd[ip].m_vegs.labn;

      // clearing LAI to account for removing PFTs
      cd.m_veg.lai[ip] = UIN_D;

      for(int ipp=0; ipp<NUM_PFT_PART; ipp++){
        cpool += bd[ip].m_vegs.c[ipp];
        npool += bd[ip].m_vegs.strn[ipp];
      }
    }
  }

  double initvegc_tot = 0.0;
  
  // total expected nitrogen for new cmt based on
  // cn ratio parameters
  double initvegn_tot = 0.0;

  double initvegc_pft[NUM_PFT] = {0.0};
  double initvegn_part_pft[NUM_PFT_PART][NUM_PFT] = {0.0};

  for(int ip=0; ip<NUM_PFT; ip++){

    for(int ipp=0; ipp<NUM_PFT_PART; ipp++){

      // accumulating pft specific carbon values
      initvegc_pft[ip] += chtlu.initvegc[ipp][ip];

      // only calculate nitrogen if c:n ratio is non-zero
      // otherwise NaNs created from divide by zero due to
      // PFTs without all compartments
      if (chtlu.initc2neven[ipp][ip]>0){
        initvegn_part_pft[ipp][ip] = chtlu.initvegc[ipp][ip] / chtlu.initc2neven[ipp][ip];
        initvegn_tot += initvegn_part_pft[ipp][ip];
      }
    }

    // break out of loop once all new pfts have been summed
    if (initvegc_pft[ip] == 0.0){
      break;
    }

    initvegc_tot += initvegc_pft[ip];
  }

  for(int ip=0; ip<NUM_PFT; ip++){
    // break out of loop once all new pfts have been
    // accounted for
    if (initvegc_pft[ip] == 0.0){
      // bd[ip].m_vegs.c[ipp] = 0.0;
      // and other places where needed to be updated
      // continue
      break;
    }

    double new_pft_pool = (initvegc_pft[ip] / initvegc_tot) * cpool;
    bd[ip].m_vegs.call = new_pft_pool;
    // clearing structural nitrogen summed for each pft and calculating
    // after partitioning between compartments in loop below
    bd[ip].m_vegs.strnall = 0.0;

    for (int ipp = 0; ipp < NUM_PFT_PART; ipp++){
      // redistribute carbon to compartments
      bd[ip].m_vegs.c[ipp] = chtlu.cpart[ipp][ip] * new_pft_pool;
      
      // calculate new nitrogen distribution based on 
      // percentage from new c:n ratios while maintaining
      // total nitrogen 
      bd[ip].m_vegs.strn[ipp] = (initvegn_part_pft[ipp][ip] / initvegn_tot) * npool;
      // sum across compartments to calculate new strnall
      bd[ip].m_vegs.strnall += bd[ip].m_vegs.strn[ipp];
    }

    // if(!update_LAI_from_vegc) {
    //   // logging statement: need DVM on for FIRE;
    // }

    // also update lai from redistributed leaf carbon
    // this calculation assumes leaf carbon has been tested
    // for existence and updated accordingly. Post disturbance
    // we assume there is a non-zero leaf carbon for all PFTs
    // assigned above
    cd.m_veg.lai[ip] = veg.vegdimpar.sla[ip] * bd[ip].m_vegs.c[I_leaf];
    
    // update labile nitrogen     
    bd[ip].m_vegs.labn = (bd[ip].m_vegs.strnall/ npool) * labnpool;
  }
  // update monthly phenological variables (factors used for GPP), and LAI
  // veg.phenology(currmind);
  // veg.updateLai(currmind); // this must be done after phenology

  // LAI updated above for each PFT, but FPC
  //    (foliage percent cover) may need adjustment

  veg.updateVegcov();
  veg.updateFpc();
  // DO WE WANT TO UPDATE FROOTFRAC OR ALLOW THIS TO REMAIN THE SAME?
  // veg.updateFrootfrac();

  for(int ip=0; ip<NUM_PFT; ip++){
    cd.d_veg.ifwoody[ip] = cd.m_veg.ifwoody[ip];
    cd.d_veg.ifdeciwoody[ip] = cd.m_veg.ifdeciwoody[ip];
    cd.d_veg.ifperenial[ip] = cd.m_veg.ifperenial[ip];
    cd.d_veg.nonvascular[ip] = cd.m_veg.nonvascular[ip];
    cd.d_veg.vegcov[ip] = cd.m_veg.vegcov[ip];
    cd.d_veg.lai[ip] = cd.m_veg.lai[ip];
    cd.d_veg.fpc[ip] = cd.m_veg.fpc[ip];

    // re-initialization of some bgc and env states and
    // parameter values required following cmt change
    vegenv[ip].initializeState();
    vegenv[ip].initializeParameter();
    vegbgc[ip].initializeParameter();
    // for(int il=0; il<cd.m_soil.numsl; il++){
    //   cd.d_veg.frootfrac[il][ip] = cd.m_veg.frootfrac[il][ip];
    // }
  }

  if (subsidence){

    chtlu.tcsolid_moss *= 1.5;
    chtlu.tcsolid_f *= 1.5;
    chtlu.tcsolid_h *= 1.5;
    chtlu.bulkden_moss *= 1.5;
    chtlu.bulkden_f *= 1.5;
    chtlu.bulkden_h *= 1.5;
    chtlu.hksat_moss *= 0.75;
    chtlu.hksat_f *= 0.75;
    chtlu.hksat_h *= 0.75;
    chtlu.poro_moss *= 0.75;
    chtlu.poro_f *= 0.75;
    chtlu.poro_h *= 0.75;

    chtlu.nfactor_s *= 1.25;
    chtlu.nfactor_w *= 0.75;

    ground.snowdimpar.denmax *= 0.75;
  }
  
  // store / archive old soil params
  chtlu.archiveSoilParams();

  // load soil parameters
  chtlu.loadSoilParams();
  chtlu.target_tcsolid_moss = chtlu.tcsolid_moss;
  chtlu.target_tcsolid_f = chtlu.tcsolid_f;
  chtlu.target_tcsolid_h = chtlu.tcsolid_h;
  chtlu.target_bulkden_moss = chtlu.bulkden_moss;
  chtlu.target_bulkden_f = chtlu.bulkden_f;
  chtlu.target_bulkden_h = chtlu.bulkden_h;
  chtlu.target_hksat_moss = chtlu.hksat_moss;
  chtlu.target_hksat_f = chtlu.hksat_f;
  chtlu.target_hksat_h = chtlu.hksat_h;
  chtlu.target_poro_moss = chtlu.poro_moss;
  chtlu.target_poro_f = chtlu.poro_f;
  chtlu.target_poro_h = chtlu.poro_h;
  chtlu.target_nfactor_s = chtlu.nfactor_s;
  chtlu.target_nfactor_w = chtlu.nfactor_w;
  interpolateSoilParameters();

  // need to re-initialize parameters so we have ch4 parameters loaded
  soilbgc.initializeParameter();

  // std::cout << temutil::interpolate(1, 2, 5, 10, 7, I_LINEAR);
  // std::cout << temutil::interpolate(1, 2, 5, 10000, 7000, I_LOG10);

  /*

  How to change from initial soil parameters to new soil parameters?

     This problem relates to the soil parameters defining environmental
     and biogeochemical conditions of the CMT. Therefore, as an example
     evergreen to deciduous succession would represent a change in litter
     fall quality, microbial composition, and eventually structure over
     time. 

     We could do this in a simple way (i.e. linear interpolation over a 
     given time) or tracking the ratio of the old and new carbon inputs 
     to the soils.

     Relatively simple first approach:
        Assume that we can estimate (or calibrate) the rate of change
        between one kdc and another.
        E.g. kdcraw1->2 takes 5 years to update
             kdcsoma1->2 takes 25 years to update
             etc.
  */
};

/*
 * Interpolating soil parameters following cmt change
 */
void Cohort::interpolateSoilParameters(){

  int tsd = this->cd.yrsdist;
  int start_year = 0;

  // group number of years for each subgroup of parameters
  // e.g. fibric-related parameters, humic-related
  // and so fibric_n_years, etc
  // bring constants out from below and make consisteng in
  // interpolation function.
  int moss_n_years = 5;
  int fibric_n_years = 50;
  int humic_n_years = 100;
  int mineral_n_years = 500;

  // maximum number of years to finish transitioning
  // to new parameters (likely kdcsomcr will take longest)
  // this is currently set to mineral_n_year for now though
  // it might be different or simply be limited by the 
  // mineral_n_years which will likely be the longest.
  int max_n_years = mineral_n_years;

  if(tsd<=max_n_years){
    // interpolating between initial parameter, new parameter, 
    // with years being 0 immediately following disturbance and
    // for this parameter (e.g. kdc) transition to new parameter
    // will take 5 years. tsd is used as the interpolation position
    // during this time, with a linear method.

    if(tsd<=moss_n_years){ 
      this->soilbgc.calpar.kdcrawc = temutil::interpolate(chtlu.archive_soical_params.kdcrawc, chtlu.kdcrawc, start_year, moss_n_years, tsd, I_LINEAR);
      ground.snowdimpar.denmax = temutil::interpolate(chtlu.archive_snwdim_params.denmax, chtlu.snwdenmax, start_year, moss_n_years, tsd, I_LINEAR);
      // loading layer values from chtlu, and using initial (post-disturbance) and target (new cmt) parameters
      // post-disturbance can be either pre-disturbance cmt values or subsided parameter.
      chtlu.tcsolid_moss = temutil::interpolate(chtlu.initial_tcsolid_moss, chtlu.target_tcsolid_moss, start_year, moss_n_years, tsd, I_LINEAR);
      chtlu.poro_moss = temutil::interpolate(chtlu.initial_poro_moss, chtlu.target_poro_moss, start_year, moss_n_years, tsd, I_LINEAR);
      chtlu.bulkden_moss = temutil::interpolate(chtlu.initial_bulkden_moss, chtlu.target_bulkden_moss, start_year, moss_n_years, tsd, I_LINEAR);
      chtlu.hksat_moss = temutil::interpolate(chtlu.initial_hksat_moss, chtlu.target_hksat_moss, start_year, moss_n_years, tsd, I_LINEAR);
      chtlu.nfactor_s = temutil::interpolate(chtlu.initial_nfactor_s, chtlu.target_nfactor_s, start_year, moss_n_years, tsd, I_LINEAR);
      chtlu.nfactor_w = temutil::interpolate(chtlu.initial_nfactor_w, chtlu.target_nfactor_w, start_year, moss_n_years, tsd, I_LINEAR);
    }
    if(tsd<=fibric_n_years){
      this->soilbgc.calpar.kdcsoma = temutil::interpolate(chtlu.archive_soical_params.kdcsoma, chtlu.kdcsoma, start_year, fibric_n_years, tsd, I_LINEAR);
      this->ground.soildimpar.coefshlwa = temutil::interpolate(chtlu.archive_soidim_params.coefshlwa, chtlu.coefshlwa, start_year, moss_n_years, tsd, I_LINEAR);
      this->ground.soildimpar.coefshlwb = temutil::interpolate(chtlu.archive_soidim_params.coefshlwb, chtlu.coefshlwb, start_year, moss_n_years, tsd, I_LINEAR);
      chtlu.tcsolid_f = temutil::interpolate(chtlu.initial_tcsolid_f, chtlu.target_tcsolid_f, start_year, moss_n_years, tsd, I_LINEAR);
      chtlu.poro_f = temutil::interpolate(chtlu.initial_poro_f, chtlu.target_poro_f, start_year, moss_n_years, tsd, I_LINEAR);
      chtlu.bulkden_f = temutil::interpolate(chtlu.initial_bulkden_f, chtlu.target_bulkden_f, start_year, moss_n_years, tsd, I_LINEAR);
      chtlu.hksat_f = temutil::interpolate(chtlu.initial_hksat_f, chtlu.target_hksat_f, start_year, moss_n_years, tsd, I_LINEAR);
    } 
    if(tsd<=humic_n_years){
      this->soilbgc.calpar.kdcsompr = temutil::interpolate(chtlu.archive_soical_params.kdcsompr, chtlu.kdcsompr, start_year, humic_n_years, tsd, I_LINEAR);
      this->ground.soildimpar.coefdeepa = temutil::interpolate(chtlu.archive_soidim_params.coefdeepa, chtlu.coefdeepa, start_year, moss_n_years, tsd, I_LINEAR);
      this->ground.soildimpar.coefdeepb = temutil::interpolate(chtlu.archive_soidim_params.coefdeepb, chtlu.coefdeepb, start_year, moss_n_years, tsd, I_LINEAR);
      chtlu.tcsolid_h = temutil::interpolate(chtlu.initial_tcsolid_h, chtlu.target_tcsolid_h, start_year, moss_n_years, tsd, I_LINEAR);
      chtlu.poro_h = temutil::interpolate(chtlu.initial_poro_h, chtlu.target_poro_h, start_year, moss_n_years, tsd, I_LINEAR);
      chtlu.bulkden_h = temutil::interpolate(chtlu.initial_bulkden_h, chtlu.target_bulkden_h, start_year, moss_n_years, tsd, I_LINEAR);
      chtlu.hksat_h = temutil::interpolate(chtlu.initial_hksat_h, chtlu.target_hksat_h, start_year, moss_n_years, tsd, I_LINEAR);
    } 
    if(tsd<=mineral_n_years){
      this->soilbgc.calpar.kdcsomcr = temutil::interpolate(chtlu.archive_soical_params.kdcsomcr, chtlu.kdcsomcr, start_year, mineral_n_years, tsd, I_LINEAR);
    }
  } else{
    cd.dsbinterpolation = false;
  }
}

/** Synchronizes Cohort and CohortData's internal fields from the
 * RestartData object.
*/
void Cohort::set_state_from_restartdata() {
  BOOST_LOG_SEV(glg, info) << "Updating this Cohort and CohortData object with "
                           << "values from the RestartData object...";

  veg.set_state_from_restartdata(this->restartdata);
  ground.set_state_from_restartdata(&cd.d_snow, &cd.m_soil, this->restartdata);
  snowenv.set_state_from_restartdata(this->restartdata);
  soilenv.set_state_from_restartdata(this->restartdata);
  solprntenv.set_state_from_restartdata(this->restartdata);
  soilbgc.set_state_from_restartdata(this->restartdata);
  fire.set_state_from_restartdata(this->restartdata);

  for(int ii=0; ii<NUM_PFT; ii++){
    vegbgc[ii].set_state_from_restartdata(this->restartdata);
    vegenv[ii].set_state_from_restartdata(this->restartdata);
  }

  //  FIX: how to handle ground?? and snwstate_dim?? Looks like it is
  //  used for both m_snow and d_snow and y_snow??? which to update???
  // add more here....
  // Right now, ground is instantiated when the model is, and various
  // parts of it are updated in different functions above. It is
  // difficult to tell if all ground values are being updated correctly
  // since so many values are out of bounds when written to the
  // restart file. 

}


/** Synchronizes Cohort's RestartData object from fields of Cohort and
* CohortData. The RestartData object should have methods for serializing
* or otherwise packaging the data for archiving or communication with
* another process.
*/
void Cohort::set_restartdata_from_state() {
  BOOST_LOG_SEV(glg, info) << "Updating this Cohort's restartdata member with "
                           << "values from the model's state (various fields of "
                           << " Cohort and CohortData).";

  // clear the restartdata object
  restartdata.reinitValue();
  
  // atm
  restartdata.dsr                = edall->d_atms.dsr;
  restartdata.firea2sorgn        = fd->fire_a2soi.orgn; // to re-deposit fire-emitted N in one FRI

  // vegetation
  restartdata.yrsdist     = cd.yrsdist;

  for (int ip = 0; ip < NUM_PFT; ip++) {
    if (cd.m_veg.vegcov[ip] > 0.0) {
      restartdata.ifwoody[ip]    = cd.m_veg.ifwoody[ip];
      restartdata.ifdeciwoody[ip]= cd.m_veg.ifdeciwoody[ip];
      restartdata.ifperenial[ip] = cd.m_veg.ifperenial[ip];
      restartdata.nonvascular[ip]= cd.m_veg.nonvascular[ip];
      restartdata.vegage[ip]     = cd.m_veg.vegage[ip];
      restartdata.vegcov[ip]     = cd.m_veg.vegcov[ip];
      restartdata.lai[ip]        = cd.m_veg.lai[ip];

      for (int i = 0; i < MAX_ROT_LAY; i++) {
        restartdata.rootfrac[i][ip] = cd.m_veg.frootfrac[i][ip];
      }

      restartdata.vegwater[ip] = ed[ip].m_vegs.rwater; //canopy water - 'vegs_env'
      restartdata.vegsnow[ip]  = ed[ip].m_vegs.snow;   //canopy snow  - 'vegs_env'

      for (int i = 0; i < NUM_PFT_PART; i++) {
        restartdata.vegc[i][ip] = bd[ip].m_vegs.c[i];  // - 'vegs_bgc'
        restartdata.strn[i][ip] = bd[ip].m_vegs.strn[i];
        restartdata.vegC2N[i][ip] = vegbgc[ip].bgcpar.c2neven[i];
      }

      restartdata.labn[ip]         = bd[ip].m_vegs.labn;
      restartdata.deadc[ip]        = bd[ip].m_vegs.deadc;
      restartdata.deadn[ip]        = bd[ip].m_vegs.deadn;
      restartdata.eetmx[ip]        = cd.m_vegd.eetmx[ip];
      restartdata.topt[ip]         = cd.m_vegd.topt[ip];
      restartdata.unnormleaf[ip]   = cd.m_vegd.unnormleaf[ip];
      restartdata.unnormleafmx[ip] = cd.m_vegd.unnormleafmx[ip];
      restartdata.growingttime[ip] = cd.m_vegd.growingttime[ip];

      // this is for f(foliage) in GPP to be sure f(foliage) not going down
      restartdata.foliagemx[ip] = cd.m_vegd.foliagemx[ip];

      deque<double> tmpdeque1 = cd.toptque[ip];
      int recnum = tmpdeque1.size();

      for (int i=0; i<recnum; i++) {
        restartdata.toptA[i][ip] = tmpdeque1[i];
      }

      deque<double> tmpdeque2 = cd.prvunnormleafmxque[ip];
      recnum = tmpdeque2.size();

      for (int i=0; i<recnum; i++) {
        restartdata.unnormleafmxA[i][ip] = tmpdeque2[i];
      }

      deque<double> tmpdeque3 = cd.prvgrowingttimeque[ip];
      recnum = tmpdeque3.size();

      for (int i=0; i<recnum; i++) {
        restartdata.growingttimeA[i][ip]= tmpdeque3[i];
      }

      deque<double> tmpdeque4 = cd.prveetmxque[ip];
      recnum = tmpdeque4.size();

      for (int i=0; i<recnum; i++) {
        restartdata.eetmxA[i][ip]= tmpdeque4[i];
      }
    } // end of 'if vegcov>0'
  } // end of 'for ip loop'

  // snow - 'restart' from the last point, so be the daily for
  //  'cd' and 'ed', but monthly for 'bd'
  restartdata.numsnwl = cd.d_snow.numsnwl;
  restartdata.snwextramass = cd.d_snow.extramass;

  for(int il =0; il<cd.d_snow.numsnwl; il++) {
    restartdata.DZsnow[il]  = cd.d_snow.dz[il];
    restartdata.AGEsnow[il] = cd.d_snow.age[il];
    restartdata.RHOsnow[il] = cd.d_snow.rho[il];

    // NOTE: for all PFT, ground 'ed' is same, BE sure that is done
    restartdata.TSsnow[il]  = edall->d_snws.tsnw[il];

    restartdata.LIQsnow[il] = edall->d_snws.snwliq[il];
    restartdata.ICEsnow[il] = edall->d_snws.snwice[il];
  }

  // ground-soil
  restartdata.numsl  = cd.d_soil.numsl;     // actual number of soil layers
  restartdata.monthsfrozen   = edall->monthsfrozen;
  restartdata.rtfrozendays   = edall->rtfrozendays;
  restartdata.rtunfrozendays = edall->rtunfrozendays;
  restartdata.watertab   = edall->d_sois.watertab;

  for(int il =0; il<cd.d_soil.numsl; il++) {
    restartdata.DZsoil[il]   = cd.d_soil.dz[il];
    restartdata.AGEsoil[il]  = cd.d_soil.age[il];
    restartdata.TYPEsoil[il] = cd.d_soil.type[il];
    restartdata.TSsoil[il]    = edall->d_sois.ts[il];
    restartdata.LIQsoil[il]   = edall->d_sois.liq[il];
    restartdata.ICEsoil[il]   = edall->d_sois.ice[il];
    restartdata.FROZENsoil[il]= edall->d_sois.frozen[il];
    restartdata.FROZENFRACsoil[il]= edall->d_sois.frozenfrac[il];
  }

  for(int il =0; il<MAX_ROC_LAY; il++) {
    restartdata.TSrock[il] = edall->d_sois.trock[il];
    restartdata.DZrock[il] = ROCKTHICK[il];
  }

  for(int il =0; il<MAX_NUM_FNT; il++) {
    restartdata.frontZ[il]  = edall->d_sois.frontsz[il];
    restartdata.frontFT[il] = edall->d_sois.frontstype[il];
  }

  //
  restartdata.wdebrisc = bdall->m_sois.wdebrisc;
  restartdata.wdebrisn = bdall->m_sois.wdebrisn;

  auto temp_ch4_bylayer = ground.get_variable_bylayer(&Layer::ch4, "ch4");

  for(int il=0; il<cd.m_soil.numsl; il++) {
    restartdata.rawc[il]  = bdall->m_sois.rawc[il];
    restartdata.soma[il]  = bdall->m_sois.soma[il];
    restartdata.sompr[il] = bdall->m_sois.sompr[il];
    restartdata.somcr[il] = bdall->m_sois.somcr[il];
    restartdata.ch4[il] = temp_ch4_bylayer.values[il];
    restartdata.orgn[il] = bdall->m_sois.orgn[il];
    restartdata.avln[il] = bdall->m_sois.avln[il];
    
    deque<double> tmpdeque = bdall->prvltrfcnque[il];
    int recnum = tmpdeque.size();

    for (int i=0; i<recnum; i++) {
      restartdata.prvltrfcnA[i][il]= tmpdeque[i];
    }
  }
}
