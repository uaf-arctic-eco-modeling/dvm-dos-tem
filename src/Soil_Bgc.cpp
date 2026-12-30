/*
 * Soil_Bgc.cpp
 *
 * Purpose: Calculating Soil C and N changes
 *
 * History:
 *   June 28, 2011, by F.-M. Yuan:
 *     (1) Recoding based on DOS-TEM's code;
 *     (2) Multiple soil layer C&N pools added
 *
 * Important:
 *   (1) Parameters are read from 'CohortLookup.cpp', and set
 *       to 'bgcpar' (struct::soipar_bgc)
 *   (2) Calibrated Parameters are also read from 'CohortLookup.cpp'
 *       initially, and set to 'calpar' (struct::soipar_cal)
 *
 *   (3) The calculation is for ONE community with multple PFT.
 *
 *   (4) FOUR (4) data pointers must be initialized by calling
 *       corresponding 'set...' methods
 *          chtlu, ed, bd, fd
 *
 */

#include "../include/TEMLogger.h"

#include "../include/Soil_Bgc.h"

#include <iostream>
#include <cmath>
#include <algorithm>
#include <limits>
#include <fstream>
#include <iomanip>
#include <stdexcept>
#include <vector>

// CH4-15-02: compile-time switch for development diagnostics. 0 = diagnostics off
#ifndef CH4_DIAGNOSTICS
#define CH4_DIAGNOSTICS 0
#endif

extern src::severity_logger< severity_level > glg;

/** New constructor. Build it complete! Build it right! */
Soil_Bgc::Soil_Bgc(): nfeed(false), avlnflg(false), baseline(false),
                      d2wdebrisc(UIN_D), d2wdebrisn(UIN_D),
                      mossdeathc(UIN_D), mossdeathn(UIN_D), kdshlw(UIN_D),
                      kddeep(UIN_D), decay(UIN_D), nup(UIN_D), totdzliq(UIN_D),
                      totdzavln(UIN_D), totnetnmin(UIN_D), totnextract(UIN_D) {
  
  for (int i = 0; i < MAX_SOI_LAY; ++i) {
    ltrflc[i] = UIN_D;
    ltrfln[i] = UIN_D;
    ch4_prod_rawc_monthly[i] = UIN_D;
    ch4_prod_soma_monthly[i] = UIN_D;
    ch4_prod_sompr_monthly[i] = UIN_D;
    ch4_prod_somcr_monthly[i] = UIN_D;
    ch4_oxid_monthly[i] = UIN_D;
    rtnextract[i] = UIN_D;
  }
};


Soil_Bgc::~Soil_Bgc() {
};

/** Writes Carbon values from the bd structure (BGC Data) into each soil
 *  layer held in the Ground object.
*/
void Soil_Bgc::assignCarbonBd2LayerMonthly() {
  Layer* currl = ground->fstsoill;

  while(currl!=NULL) {
    if(currl->isSoil) {
      currl->rawc  =  bd->m_sois.rawc[currl->solind-1];
      currl->soma  =  bd->m_sois.soma[currl->solind-1];
      currl->sompr =  bd->m_sois.sompr[currl->solind-1];
      currl->somcr =  bd->m_sois.somcr[currl->solind-1];
    } else {
      break;
    }

    currl = currl->nextl;
  }

  ground->organic.shlwc = bd->m_soid.shlwc;
  ground->organic.deepc = bd->m_soid.deepc;
  // What about mineral C ??
}

/*
  Tridiagonal matrix algorithm used for solving the reaction-
  diffusion equation in CH4Flux function. Matrix is composed
  of the Crank-Nicolson discretization for the equation with
  A the lower diagonal, B the main diagonal, and C the upper
  diagonal, D is the right-hand side of the discretization to
  be solved for and X is the solution output following the 
  algorithm. There exist other Crank-Nicolson and tridiagonal
  solvers in DVM-DOS-TEM. This one was developed from work in
  Peat-dos-tem, published in Fan et al., 2013. This solver 
  has since been modified to work with DVM-DOS-TEM and thus
  remains independent to the other solvers present elsewhere
  in the code.
*/
void Soil_Bgc::TriSolver(int matrix_size, double *A, double *B, double *C, double *D, double *X) {
    // Forward elimination
    for (int i = 1; i < matrix_size; i++) { 
        double xmult = A[i] / B[i - 1];    // A[i] not A[i-1] used as  A[-1] is
        B[i] -= xmult * C[i - 1];          // unused given open upper boundary 
        D[i] -= xmult * D[i - 1];
    }

    // Backward substitution
    X[matrix_size - 1] = D[matrix_size - 1] / B[matrix_size - 1]; 
    for (int i = matrix_size - 2; i >= 0; i--) { 
        X[i] = (D[i] - C[i] * X[i + 1]) / B[i];
    }
}

/*
  This function is called to calculate methane fluxes and
  update the soil methane pool. Production (methanogenesis),
  oxidation (methanotrophy), and transport pathways, 
  diffusion, ebullition, and plant-mediation are calculated
  here. This function is fairly self-contained, with fluxes 
  and updates to the pool somewhat independent of the rest
  of the code. However, methane calculation rely heavily on 
  determination of the water table to delineate anoxic and
  oxic processes. Also, soil organic matter (SOM) stocks are 
  used to determine methane production with the subsequent 
  carbon removed from the SOM pools in Integrator.cpp. This 
  is a continuation from code developed by Y. Mi.  
*/
void Soil_Bgc::CH4Flux(const int mind, const int id) {
#if CH4_DIAGNOSTICS
  // Creating a diagnostic struct for monitoring carbon 
  // conservation withing this function. All values are
  // given in g C m^-2. Source/sink fields follow their named
  // directions; positive residual means unexplained carbon gain.
  struct CH4Budget {

    double initial = 0.0;
    double final = 0.0;

    double production = 0.0;
    double oxidation = 0.0;
    double plant = 0.0;
    double ebullition = 0.0; // atmospheric loss applied directly, not in RHS
    double diffusion = 0.0;

    double ebul_direct_removal = 0.0;
    double ebul_direct_addition = 0.0;
    
  };
  // Temporary CH4 diagnostic output for
  // single-pixel CMT6 testing.

  static std::ofstream ch4_csv(
    "ch4_diagnostics.csv",
    std::ios::out | std::ios::trunc
  );

  static bool ch4_csv_header_written = false;
  static long long ch4_simulation_day = 0;

  if (!ch4_csv.is_open()) {
      throw std::runtime_error(
          "Unable to open CH4 diagnostic CSV"
      );
  }

  if (!ch4_csv_header_written) {

      ch4_csv
          << "simulation_day,"
          << "day_of_year,"
          << "initial_stock,"
          << "final_stock,"
          << "applied_production,"
          << "applied_oxidation,"
          << "applied_plant,"
          << "applied_ebullition,"
          << "direct_ebul_removal,"
          << "direct_ebul_addition,"
          << "direct_ebul_net_loss,"
          << "reported_production,"
          << "reported_oxidation,"
          << "reported_plant,"
          << "reported_ebullition,"
          << "reported_diffusion,"
          << "reported_efflux,"
          << "solver_residual,"
          << "abs_solver_residual,"
          << "max_abs_solver_residual,"
          << "reported_residual,"
          << "applied_residual,"
          << "bookkeeping_residual,"
          << "max_oxid_fraction,"
          << "min_ch4_concentration,"
          << "excessive_oxidation_count,"
          << "negative_ch4_count,"
          << "nonfinite_ch4_count,"
          << "nonfinite_oxid_count,"
          << "nonfinite_residual_count,"
          << "max_oxid_stiffness,"
          << "stiff_oxidation_count,"
          << "negative_oxidation_input_count,"
          << "ebul_mass_residual,"
          << "max_abs_ebul_step_residual,"
          << "ebul_limited_count,"
          << "max_combined_sink_fraction,"
          << "max_abs_combined_sink_residual,"
          << "combined_sink_violation_count,"
          << "max_combined_excess_conc,"
          << "max_combined_excess_mass,"
          << "absolute_sink_violation_count,"
          << "subnormal_relative_violation_count,"
          << "worst_violation_c_old,"
          << "worst_violation_c_new,"
          << "worst_violation_microbial_rate,"
          << "worst_violation_plant_rate,"
          << "worst_violation_hour,"
          << "worst_violation_layer,"
          << "daily_microbial_oxidation,"
          << "daily_rhizospheric_oxidation,"
          << "physical_layer_count,first_bgc_index,last_bgc_index,"
          << "diffusion_residual,max_abs_diffusion_step_residual,"
          << "abs_diffusion_step_residual,applied_diffusion,"
          << "full_applied_residual,"
          << "previous_final_stock,interday_stock_change,interday_stock_change_valid,physical_layer_count_change,methane_column_thickness,interday_thickness_change,interday_geometry_changed,continuous_budget_residual,continuous_budget_closure,som_potential_production,som_accepted_production,som_limited_carbon,som_limited_count,som_extraction_increment,som_production_extraction_residual,som_max_pool_excess\n";

      ch4_csv_header_written = true;
  }
#endif
  // Initial atmospheric CH4 concentration upper boundary condition
  // Fan et al. 2010 supplement Eq. 13. Units: umol L^-1
  // Convert ppb to umolL^-1
  // 1 ppb = 1 nmol CH4 / 1 mol air
  // 1 nmol = 0.001 umol
  // C [umol/mol] = C [ppb] / 1000
  // Using the ideal gas law for air at 25degC and 1 atm
  // pV = nRT -> nRT/p = V [m3/mol] = 0.001 V [L/mol]
  // (8.31 * 298) / 101325 = 0.02444 [m3/mol] = 24.45 [L/mol]
  // C [umol/L] = C[umol/mol] / [L/mol] = [ppb] / 1000 / 24.45
  // C [umol/L] = C[ppb] / 24450
  const double upper_bound = ed->atmospheric_ch4 / 24450;
  // CH4-01: Adopt hourly reaction rates; each iteration is one hour.
  const double dt_hr = 1.0;
  // CH4-02/04/05: diffusion uses the same one-hour timestep.
  if (!std::isfinite(upper_bound) || upper_bound < 0.0) {
    throw std::runtime_error("CH4 diffusion: invalid atmospheric concentration");
  }
  // Unit conversion factors
  // Rates are in umol L^-1 hr^-1 unless stated in variable name
  // To convert from umol L^-1 hr^-1 to g C m^-3 hr^-1:
  // 1 umol C = 12e-6 g C
  // 1 L^-1   = 1000  m^-3
  // multiplying by the layer thickness dz gives m^-2
  double convert_umolL_to_gm3 = 0.012;

  // CH4-03: physical methane layers, ordered from top to bottom.
  // Solver indices are dense (0..N-1); BGC indices retain soil numbering.
  struct MethaneLayer { Layer* layer; int bgc_index; };
  std::vector<MethaneLayer> methane_layers;
  const int soil_count = cd->m_soil.numsl;
  if (soil_count <= 0 || soil_count > MAX_SOI_LAY) {
    throw std::runtime_error("CH4-03: invalid soil layer count");
  }
  int previous_bgc = -1;
  for (Layer* layer = ground->fstshlwl; layer && layer->isSoil;
       layer = layer->nextl) {
    const int bgc = layer->solind - 1;
    if (layer->isMoss || bgc < 0 || bgc >= soil_count ||
        bgc <= previous_bgc || !std::isfinite(layer->dz) || layer->dz <= 0.0) {
      throw std::runtime_error("CH4-03: invalid methane layer mapping or thickness");
    }
    methane_layers.push_back({layer, bgc});
    previous_bgc = bgc;
  }
  if (methane_layers.empty() || methane_layers.back().layer != ground->lstsoill) {
    throw std::runtime_error("CH4-03: incomplete methane column");
  }
  const int numlay = static_cast<int>(methane_layers.size());
#if CH4_DIAGNOSTICS
  auto totalCH4Carbon = [&]() {
    double total = 0.0;
    for (const auto& entry : methane_layers) {
      total += entry.layer->ch4 * entry.layer->dz * convert_umolL_to_gm3;
    }
    return total;
  };
#endif

  // From Fan Eq. 8, components of CH4 mass balance prior to solver
  // equal to prod - oxid - ebul - plant, units : umol L^-1 hr^-1
  // representing the reaction term in the reaction-diffusion equation
  double reaction_term = 0.0;
  // Signed integrated atmospheric diffusion, g C m^-2 per day.
  double diff_efflux_gm2day = 0.0;
  // Individual layer fluxes production, ebullition, oxidation
  // plant-mediation declared in loop to sum pfts, units : umol L^-1 hr^-1
  double prod = 0.0;
  double oxid = 0.0;
  // Individual layer fluxes units : g m^-2 hr^-1
  double prod_gm2hr = 0.0;
  double ebul_gm2hr = 0.0;
  double ebul_efflux_gm2hr = 0.0;
  double oxid_gm2hr = 0.0;
  double plant_gm2hr = 0.0;
  // Flux components cumulated over a day in units of umol L^-1 day^-1
  double plant_daily = 0.0;
  double ebul_daily = 0.0;
  // Flux components cumulated over a day in units of g m^-2 day^-1
  double plant_gm2day = 0.0;
  double ebul_gm2day = 0.0;
  double ebul_efflux_gm2day = 0.0;
  double oxid_gm2day = 0.0;
  double efflux_gm2day = 0.0;
  // Bunsen solubility coefficient (bun_sol - SB) in vol CH4/ vol H2O. Fan et al. 2010
  // bun_sol is used as volume in the ideal gas law. What is referred to as the mass-based
  // Bunsen solubility coefficient (SM) in Fan et al. 2010 supplement Eq. 16 we are
  // referring to as the max concentration for which methane can remain dissolved
  // (i.e. not a bubble) this is first calculated in mol m^3 then converted to umol L^1
  double bun_sol = 0.0;
  double ch4_molm3_thresh = 0.0;
  double ch4_umolL_thresh = 0.0;
  // Pressure on ch4 used in Fan Eq. 16 for ebullition calculation
  // consisting of atmospheric (Pstd) and hydrostatic pressure (p_hydro)
  double p_hydro = 0.0;
  double pressure_ch4 = 0.0;

  // CH4-15-04d: coefficients already updated in prepareIntegration().

  // CH4-03: solver storage is indexed only by physical methane layers.
  std::vector<double> prev_pool_R(numlay, 0.0);
  double ch4_ebul_layer[MAX_SOI_LAY] = {0};
  double ch4_oxid_layer[MAX_SOI_LAY] = {0};
  std::vector<double> main_diagonal(numlay, 1.0);
  std::vector<double> lower_diagonal(numlay, 0.0);
  std::vector<double> upper_diagonal(numlay, 0.0);
  std::vector<double> solver_rhs(numlay, 0.0);
  std::vector<double> solution(numlay, 0.0);
  std::vector<double> diff(numlay, 0.0);
  // Face conductances (m/hr): face 0 atmosphere, face N closed bottom.
  std::vector<double> face_g(numlay + 1, 0.0);

  // ch4 production responses: kdc_ch4 * Tresp(q10) * SOM pool, Fan Eq. 9
  double prod_rawc_ch4[MAX_SOI_LAY] = {0};
  double prod_soma_ch4[MAX_SOI_LAY] = {0};
  double prod_sompr_ch4[MAX_SOI_LAY] = {0};
  double prod_somcr_ch4[MAX_SOI_LAY] = {0};

  // Temperature response (q10) for unsaturated and saturated layers
  // CH4-15-04a: cache temperature responses for this daily call only.
  // Populate on the first hourly pass; soil temperature is unchanged
  // by the methane reaction and diffusion updates.
  double cached_TResp_unsat[MAX_SOI_LAY] = {};
  double cached_TResp_sat[MAX_SOI_LAY] = {};
  // CH4-15-04b: daily saturation and complete diffusion coefficients.
  double cached_saturated_fraction[MAX_SOI_LAY] = {};
  // CH4-15-04c: daily reaction coefficients, indexed by solver layer.
  double cached_pft_k[MAX_SOI_LAY][NUM_PFT] = {};
  double cached_plant_k[MAX_SOI_LAY] = {};
  double cached_ebul_threshold[MAX_SOI_LAY] = {};
  double cached_ebul_fraction[MAX_SOI_LAY] = {};
  bool cached_ebul_fraction_valid[MAX_SOI_LAY] = {};
  double cached_effective_vmax[MAX_SOI_LAY] = {};

  // Function of LAI to describe relative plant size for ch4 transport
  double fLAI[NUM_PFT];

  //Looping through pfts and assigning fgrow (0-1) from Fan Eq. 20
  for(int ip=0; ip<NUM_PFT; ip++){
    if(cd->m_vegd.ffoliage[ip]<=0){
      fLAI[ip] = 0;
    } else{
      fLAI[ip] = cd->m_vegd.ffoliage[ip];
    }
  }

  // Setting layer pointer to track current layer
  Layer *currl;

  // Setting layer pointer to track layer containing the water table
  // CH4-07: resolve the water table once, before any bottom-up transfers.
  // Only layers included in the methane stock may receive methane.
  Layer *wtlayer = nullptr;
  Layer *first_ch4_layer = ground->fstshlwl;
  const double water_table = ed->d_sois.watertab;
  if (!first_ch4_layer || !std::isfinite(water_table)) {
    throw std::runtime_error("CH4-07: invalid methane column or water table");
  }
  const bool surface_water_table = water_table <= first_ch4_layer->z;
  if (!surface_water_table) {
    for (const auto& entry : methane_layers) {
      Layer* layer = entry.layer;
      // At an exact interface choose the deeper layer.
      if (water_table >= layer->z && water_table < layer->z + layer->dz) {
        wtlayer = layer;
        break;
      }
    }
  }
  // Preserve the existing moss-temperature gate; fall back to the
  // first methane layer when moss is absent.
  const bool surface_unfrozen = ground->fstmossl
      ? ground->fstmossl->tem > 0.0 : first_ch4_layer->tem > 0.0;

  // BGC indices are obtained from the explicit mapping in each loop.

#if CH4_DIAGNOSTICS
  CH4Budget daily_budget;

  daily_budget.initial = totalCH4Carbon();

  // CH4-12a: serial single-column diagnostics, across calls (including stage boundaries).
  static const Soil_Bgc* previous_owner = nullptr;
  static double previous_final_stock = 0.0;
  static double previous_thickness = 0.0;
  static std::vector<double> previous_geometry;
  static int previous_layer_count = 0;
  const bool interday_valid = previous_owner == this;
  const double missing = std::numeric_limits<double>::quiet_NaN();
  double column_thickness = 0.0;
  std::vector<double> geometry;
  for (const auto& entry : methane_layers) {
    column_thickness += entry.layer->dz;
    geometry.push_back(entry.bgc_index);
    geometry.push_back(entry.layer->z);
    geometry.push_back(entry.layer->dz);
  }
  const double interday_change = interday_valid
      ? daily_budget.initial - previous_final_stock : missing;
  const bool geometry_changed = interday_valid && geometry != previous_geometry;
#endif

  // CH4-08: reserve substrate within this daily call only. Keep the
  // original rate evaluated on the snapshot; cap the integrated amount.
  double remaining_som[4][MAX_SOI_LAY] = {};
#if CH4_DIAGNOSTICS
  double initial_som[4][MAX_SOI_LAY] = {};
  double initial_extraction[4][MAX_SOI_LAY] = {};
  double som_potential = 0.0, som_accepted = 0.0, som_limited = 0.0;
  int som_limited_count = 0;
#endif
  auto reserve_som = [&](double rate, double& remaining) {
    const double requested = rate * dt_hr;
    if (!std::isfinite(requested) || requested < 0.0) {
      throw std::runtime_error("CH4-08: invalid methane production rate");
    }
    const double accepted = std::min(requested, remaining);
    remaining -= accepted;
#if CH4_DIAGNOSTICS
    som_potential += requested;
    som_accepted += accepted;
    som_limited += requested - accepted;
    if (accepted < requested) ++som_limited_count;
#endif
    return accepted;
  };
  for (const auto& entry : methane_layers) {
    const int il = entry.bgc_index;
    if (!std::isfinite(tmp_sois.rawc[il])) throw std::runtime_error("CH4-08: invalid SOM snapshot");
#if CH4_DIAGNOSTICS
    initial_som[0][il] = remaining_som[0][il] = std::max(0.0, double(tmp_sois.rawc[il]));
#else
    remaining_som[0][il] = std::max(0.0, double(tmp_sois.rawc[il]));
#endif
#if CH4_DIAGNOSTICS
    initial_extraction[0][il] = bd->d_soi2soi.ch4_rawc[il];
#endif
    if (!std::isfinite(tmp_sois.soma[il])) throw std::runtime_error("CH4-08: invalid SOM snapshot");
#if CH4_DIAGNOSTICS
    initial_som[1][il] = remaining_som[1][il] = std::max(0.0, double(tmp_sois.soma[il]));
#else
    remaining_som[1][il] = std::max(0.0, double(tmp_sois.soma[il]));
#endif
#if CH4_DIAGNOSTICS
    initial_extraction[1][il] = bd->d_soi2soi.ch4_soma[il];
#endif
    if (!std::isfinite(tmp_sois.sompr[il])) throw std::runtime_error("CH4-08: invalid SOM snapshot");
#if CH4_DIAGNOSTICS
    initial_som[2][il] = remaining_som[2][il] = std::max(0.0, double(tmp_sois.sompr[il]));
#else
    remaining_som[2][il] = std::max(0.0, double(tmp_sois.sompr[il]));
#endif
#if CH4_DIAGNOSTICS
    initial_extraction[2][il] = bd->d_soi2soi.ch4_sompr[il];
#endif
    if (!std::isfinite(tmp_sois.somcr[il])) throw std::runtime_error("CH4-08: invalid SOM snapshot");
#if CH4_DIAGNOSTICS
    initial_som[3][il] = remaining_som[3][il] = std::max(0.0, double(tmp_sois.somcr[il]));
#else
    remaining_som[3][il] = std::max(0.0, double(tmp_sois.somcr[il]));
#endif
#if CH4_DIAGNOSTICS
    initial_extraction[3][il] = bd->d_soi2soi.ch4_somcr[il];
#endif
  }


#if CH4_DIAGNOSTICS
  // Accepted production after daily substrate reservation.
  double reported_production = 0.0;

  // Solver diagnostics
  double daily_solver_residual = 0.0;
  double daily_abs_solver_residual = 0.0;
  double max_abs_solver_residual = 0.0;

  // Oxidation diagnostics
  double max_oxid_fraction = 0.0;
  double max_oxid_stiffness = 0.0;
  int stiff_oxidation_count = 0;
  int negative_oxidation_input_count = 0;

  double min_ch4_concentration =
      std::numeric_limits<double>::infinity();

  int excessive_oxidation_count = 0;
  int negative_ch4_count = 0;
  int nonfinite_ch4_count = 0;
  int nonfinite_oxid_count = 0;
  int nonfinite_residual_count = 0;
  double max_abs_ebul_step_residual = 0.0;
  int ebul_limited_count = 0;
  double max_combined_sink_fraction = 0.0;
  double max_abs_combined_sink_residual = 0.0;
  int combined_sink_violation_count = 0;
  // CH4-09b diagnostic refinement: retain raw ratio checks and measure
  // absolute excess independently. Threshold is diagnostic only (umol/L).
  const double sink_abs_tol = 1e-12;
  double max_combined_excess_conc = 0.0;
  double max_combined_excess_mass = 0.0;
  int absolute_sink_violation_count = 0;
  int subnormal_relative_violation_count = 0;
  double worst_violation_fraction = 1.0;
  double worst_violation_c_old = std::numeric_limits<double>::quiet_NaN();
  double worst_violation_c_new = worst_violation_c_old;
  double worst_violation_microbial_rate = worst_violation_c_old;
  double worst_violation_plant_rate = worst_violation_c_old;
  int worst_violation_hour = -1;
  int worst_violation_layer = -1;
  double daily_microbial_oxidation = 0.0;
  double daily_rhizospheric_oxidation = 0.0;
  double daily_diffusion_residual = 0.0;
  double max_abs_diffusion_step_residual = 0.0;
  double abs_diffusion_step_residual = 0.0;
#endif

  // CH4-11: reset the daily layer/PFT atmospheric transport accumulator.
  // Clear inactive slots too, including moss and layers removed by restructuring.
  for (int il = 0; il < MAX_SOI_LAY; ++il) {
    for (int ip = 0; ip < NUM_PFT; ++ip) {
      bd->d_soi2a.ch4_transport[il][ip] = 0.0;
    }
  }

  for (int j = 1; j <= HR_IN_DAY; j++) { // Time-stepping loop

#if CH4_DIAGNOSTICS
    CH4Budget budget;
#endif

    // zeroing rate-limiters before loading from parameter files
    double krawc_ch4, ksoma_ch4, ksompr_ch4, ksomcr_ch4 = 0.0;

    for (int si = numlay - 1; si >= 0; --si) {
      currl = methane_layers[si].layer;
      const int il = methane_layers[si].bgc_index;

      // Unit conversion factors
      // Rates are in umol L^-1 hr^-1 unless stated in variable name
      // To convert from umol L^-1 hr^-1 to g C m^-3 hr^-1:
      // 1 umol C = 12e-6 g C
      // 1 L^-1   = 1000  m^-3
      // multiplying by the layer thickness dz gives m^-2
      // converting umol L^-1 to g m^-2
      double convert_umolL_to_gm2 = convert_umolL_to_gm3 * currl->dz;
      // converting g m^-2 to umol L^-1
      double convert_gm2_to_umolL = 1 / convert_umolL_to_gm2;

      // CH4-15-04b: hydrological state is fixed during this daily call.
      if (j == 1) {
        // Diffusion coefficient calculation:
        // Scaling factor for when layer contains the water table
        double saturated_fraction = ((currl->z + currl->dz) - ed->d_sois.watertab) / currl->dz;
        // If layer above water table 0.0, if below 1.0
        saturated_fraction = fmax(0.0, fmin(1.0, saturated_fraction));
        cached_saturated_fraction[si] = saturated_fraction;
        // Logarithmic interpolations between saturated and unsaturated tortuosity
        double tortuosity_sat = 0.66 * currl->getVolWater() * pow(currl->getVolWater() / (currl->poro), 3.0);
        double tortuosity_unsat = 0.66 * currl->getVolAir() * pow(currl->getVolAir() / currl->poro, 3.0);
        double tortuosity = pow(tortuosity_sat, saturated_fraction) * pow(tortuosity_unsat, 1 - saturated_fraction);

        // Logarithmic interpolations between diffusion coefficient in water and in air
        double ch4_diffusion_coefficient = pow(CH4DIFFW, saturated_fraction) * pow(CH4DIFFA, 1 - saturated_fraction);

        // ch4_diffusion_coefficient in the atmosphere (physical constant) scaled by temperature
        // Fan et al. 2013 supplement eq. 11
        diff[si] = ch4_diffusion_coefficient * tortuosity * pow((currl->tem + 273.15) / 293.15, 1.75);

        if (!std::isfinite(diff[si]) || diff[si] < 0.0) {
          throw std::runtime_error("CH4 diffusion: invalid layer diffusivity");
        }
      }
      const double saturated_fraction = cached_saturated_fraction[si];

      // CH4-07: conservative ebullition, applied before other reactions.
      // Reset every layer, including frozen and inactive layers.
      ebul_gm2hr = 0.0;
      ebul_efflux_gm2hr = 0.0;

      // Preserve the original solubility and threshold formulation.
      if (j == 1) {
        bun_sol = 0.05708 - 0.001545 * currl->tem + 0.00002069 * currl->tem * currl->tem;
        p_hydro = DENLIQ * G * (currl->z + currl->dz / 2.0 - water_table);
        pressure_ch4 = fmax(Pstd, Pstd + p_hydro);
        ch4_molm3_thresh = pressure_ch4 * bun_sol / (GASR * (currl->tem + 273.15));
        ch4_umolL_thresh = ch4_molm3_thresh * 1e6 * 1e-3 * currl->poro;
        cached_ebul_threshold[si] = ch4_umolL_thresh;
      }
      ch4_umolL_thresh = cached_ebul_threshold[si];

      // For a subsurface water table, only transfer upward to a distinct
      // receiving layer. No valid receiver or frozen surface: retain CH4.
      if (currl->tem > 0.0 && surface_unfrozen && currl->ch4 > 0.0 &&
          (surface_water_table || (wtlayer && wtlayer != currl &&
                                   wtlayer->z < currl->z))) {
        const double potential_rate = fmax(0.0, saturated_fraction *
            (currl->ch4 - ch4_umolL_thresh * 0.125) * calpar.ch4_ebul_rate);
        const double requested = potential_rate * dt_hr;
        const double removed_conc = std::min(currl->ch4, requested);
#if CH4_DIAGNOSTICS
        if (requested > currl->ch4) ++ebul_limited_count;
#endif

        // Evaluate lazily: a layer may first become eligible after hour one.
        if (!cached_ebul_fraction_valid[si]) {
          cached_ebul_fraction[si] = surface_water_table ? 1.0 :
              std::max(0.0, std::min(1.0, exp(-currl->z / currl->poro)));
          cached_ebul_fraction_valid[si] = true;
        }
        const double fraction = cached_ebul_fraction[si];
        const double source_before = currl->ch4;
        currl->ch4 -= removed_conc;
        const double removed_mass = (source_before - currl->ch4) * convert_umolL_to_gm2;
        const double emitted_mass = removed_mass * fraction;
        const double transferred_mass = removed_mass - emitted_mass;
#if CH4_DIAGNOSTICS
        double actual_added_mass = 0.0;
#endif
        if (transferred_mass > 0.0) {
          const double destination_conversion = convert_umolL_to_gm3 * wtlayer->dz;
#if CH4_DIAGNOSTICS
          const double destination_before = wtlayer->ch4;
#endif
          wtlayer->ch4 += transferred_mass / destination_conversion;
#if CH4_DIAGNOSTICS
          actual_added_mass = (wtlayer->ch4 - destination_before) * destination_conversion;
#endif
        }
#if CH4_DIAGNOSTICS
        budget.ebul_direct_removal += removed_mass;
        budget.ebul_direct_addition += actual_added_mass;
        budget.ebullition += emitted_mass;
        max_abs_ebul_step_residual = std::max(max_abs_ebul_step_residual,
            std::abs(removed_mass - actual_added_mass - emitted_mass));
#endif

        // Internal transfer and atmospheric emission are distinct outputs.
        ebul_gm2hr = transferred_mass / dt_hr;
        ebul_efflux_gm2hr = emitted_mass / dt_hr;
      }

      // assiging calibrated rate limiting parameters
      krawc_ch4 = bgcpar.kdrawc_ch4[il];
      ksoma_ch4 = bgcpar.kdsoma_ch4[il];
      ksompr_ch4 = bgcpar.kdsompr_ch4[il];
      ksomcr_ch4 = bgcpar.kdsomcr_ch4[il];

      // CH4-09b: plant removal coefficients (h^-1), including both
      // atmospheric transport and rhizospheric oxidation.
      double plant = 0.0;
      if (j == 1) {
        for (int ip = 0; ip < NUM_PFT; ++ip) {
          if (currl->tem > 0.0) {
            const double k = calpar.ch4_transport_rate * cd->m_soil.frootfrac[il][ip]
                * chtlu->transport_capacity[ip] * fLAI[ip] * ed->m_soid.rtdpthawpct;
            if (!std::isfinite(k)) {
              throw std::runtime_error("CH4-09b: non-finite plant coefficient");
            }
            cached_pft_k[si][ip] = std::max(0.0, k);
            cached_plant_k[si] += cached_pft_k[si][ip];
          }
        }
      }
      const double* pft_k = cached_pft_k[si];
      const double plant_k = cached_plant_k[si];

      //Oxidation:
      // Accounting for subzero microbial activity but reduced q10
      // Added prior to current development and shows improved seasonality
      if (j == 1) {
        if (currl->tem >= -2.0 && currl->tem < 0.00001){
          cached_TResp_unsat[si] = 0.25 * getQ10(calpar.oxidq10_ch4, -calpar.oxidTref_ch4);
          cached_TResp_sat[si] = 0.25 * getQ10(calpar.prodq10_ch4, -calpar.prodTref_ch4);
        } else if(currl->tem < -2.0){
          cached_TResp_unsat[si] = 0.0;
          cached_TResp_sat[si] = 0.0;
        } else{
          cached_TResp_unsat[si] = getQ10(calpar.oxidq10_ch4, currl->tem - calpar.oxidTref_ch4);
          cached_TResp_sat[si] = getQ10(calpar.prodq10_ch4, currl->tem - calpar.prodTref_ch4);
        }
      }
      const double TResp_unsat = cached_TResp_unsat[si];
      const double TResp_sat = cached_TResp_sat[si];

        // Fan 2013 Eq 18, Vmax and km are Michaelis-Menten kinetics parameters.
        // Plant is added here to account for 50% rhizospheric oxidation in the same layer
        // CH4-01: low-concentration microbial oxidation stiffness.
        if (j == 1) {
          cached_effective_vmax[si] = (1.0 - saturated_fraction)
              * calpar.oxidVmax_ch4 * TResp_unsat;
        }
        const double effective_vmax = cached_effective_vmax[si];
#if CH4_DIAGNOSTICS
        if (calpar.oxidkm_ch4 > 0.0 && std::isfinite(effective_vmax)) {
          const double oxid_stiffness = dt_hr * effective_vmax / calpar.oxidkm_ch4;
          max_oxid_stiffness = std::max(max_oxid_stiffness, oxid_stiffness);
          if (oxid_stiffness > 1.0) {
            ++stiff_oxidation_count;
          }
        }
#endif

        // CH4-09b: coupled backward Euler for microbial and total plant sinks.
        // Production remains explicit and is added after this sink update.
        const double c_old = currl->ch4;
        const double km = calpar.oxidkm_ch4;
        double c_new = c_old;
        double microbial_oxid = 0.0;
        if (!std::isfinite(c_old) || !std::isfinite(effective_vmax) ||
            !std::isfinite(km) || km <= 0.0 || effective_vmax < 0.0 ||
            !std::isfinite(plant_k)) {
#if CH4_DIAGNOSTICS
          ch4_csv.flush();
#endif
          throw std::runtime_error("CH4-09b: invalid combined sink input");
        }
        if (c_old < 0.0) {
          // Do not clip an invalid incoming state or create carbon.
#if CH4_DIAGNOSTICS
          ++negative_oxidation_input_count;
#endif
        } else if (c_old > 0.0) {
          const double a = 1.0 + dt_hr * plant_k;
          // Divide quadratic by a: C^2 + b*C - km*c_old/a = 0.
          const double scaled_old = c_old / a;
          const double b = km + dt_hr * effective_vmax / a - scaled_old;
          const double disc = std::hypot(b, 2.0 * std::sqrt(km) * std::sqrt(scaled_old));
          if (effective_vmax == 0.0) {
            c_new = scaled_old;
          } else {
            c_new = b >= 0.0
                ? km * (scaled_old / (0.5 * b + 0.5 * disc))
                : 0.5 * disc - 0.5 * b;
          }
          microbial_oxid = effective_vmax * (c_new / (km + c_new));
        }
        // Evaluate all pathways at the same implicit concentration.
        // CH4-11: integrate each PFT atmospheric flux over the daily timestep.
        for (int ip = 0; ip < NUM_PFT; ++ip) {
          const double atmospheric_rate = c_old > 0.0 ? 0.5 * pft_k[ip] * c_new : 0.0;
          plant += atmospheric_rate;
          bd->d_soi2a.ch4_transport[il][ip] += atmospheric_rate * convert_umolL_to_gm2 * dt_hr;
        }
        plant_gm2hr = plant * convert_umolL_to_gm2;
        // No small-rate cutoff: retain the coupled solution and 50:50 split.
        oxid = microbial_oxid + plant;
#if CH4_DIAGNOSTICS
        daily_microbial_oxidation += microbial_oxid * dt_hr * convert_umolL_to_gm2;
        daily_rhizospheric_oxidation += plant * dt_hr * convert_umolL_to_gm2;
        if (c_old > 0.0) {
          const double fraction = dt_hr * (oxid + plant) / c_old;
          max_combined_sink_fraction = std::max(max_combined_sink_fraction, fraction);
          const double excess = std::max(0.0, dt_hr * (oxid + plant) - c_old);
          max_combined_excess_conc = std::max(max_combined_excess_conc, excess);
          max_combined_excess_mass = std::max(max_combined_excess_mass,
              excess * convert_umolL_to_gm2);
          if (excess > sink_abs_tol) ++absolute_sink_violation_count;
          if (fraction > 1.0 + 1e-10) {
            ++combined_sink_violation_count;
            if (std::fpclassify(c_old) == FP_SUBNORMAL ||
                std::fpclassify(c_new) == FP_SUBNORMAL ||
                std::fpclassify(microbial_oxid) == FP_SUBNORMAL ||
                std::fpclassify(plant) == FP_SUBNORMAL) {
              ++subnormal_relative_violation_count;
            }
            if (fraction > worst_violation_fraction) {
              worst_violation_fraction = fraction;
              worst_violation_c_old = c_old;
              worst_violation_c_new = c_new;
              worst_violation_microbial_rate = microbial_oxid;
              worst_violation_plant_rate = plant;
              worst_violation_hour = j;
              worst_violation_layer = il;
            }
          }
          max_abs_combined_sink_residual = std::max(max_abs_combined_sink_residual,
              std::abs((c_new - c_old + dt_hr * (oxid + plant)) * convert_umolL_to_gm2));
        }

        // DIAGNOSTIC: oxidation stability
        if (!std::isfinite(oxid)) {

            ++nonfinite_oxid_count;

        } else if (currl->ch4 > 0.0) {

            const double oxid_fraction =
                oxid * dt_hr / currl->ch4;

            max_oxid_fraction = std::max(
                max_oxid_fraction,
                oxid_fraction
            );

            if (oxid_fraction > 1.0) {
                ++excessive_oxidation_count;
            }
        }
#endif

        // unit conversion
        oxid_gm2hr = oxid * convert_umolL_to_gm2;

        // accumulating to monthly to add to RH output
        ch4_oxid_monthly[il] += oxid_gm2hr * dt_hr;

        // Production:
        // Fan Eq. 9: rate constant * carbon pool * Q10
        // Saturated fraction required carbon pool extraction d_soi2soi.ch4
        if (tmp_sois.rawc[il] > 0.0){
          prod_rawc_ch4[il] = saturated_fraction * (krawc_ch4 * tmp_sois.rawc[il] * TResp_sat);
          const double accepted = reserve_som(prod_rawc_ch4[il], remaining_som[0][il]);
          bd->d_soi2soi.ch4_rawc[il] += accepted;
          prod_rawc_ch4[il] = accepted / dt_hr;
        } else {
          prod_rawc_ch4[il] = 0.0;
        }

        if (tmp_sois.soma[il] > 0.0){
          prod_soma_ch4[il] = saturated_fraction * (ksoma_ch4 * tmp_sois.soma[il] * TResp_sat);
          const double accepted = reserve_som(prod_soma_ch4[il], remaining_som[1][il]);
          bd->d_soi2soi.ch4_soma[il] += accepted;
          prod_soma_ch4[il] = accepted / dt_hr;
        } else {
          prod_soma_ch4[il] = 0.0;
        }

        if (tmp_sois.sompr[il] > 0.0){
          prod_sompr_ch4[il] = saturated_fraction * (ksompr_ch4 * tmp_sois.sompr[il] * TResp_sat);
          const double accepted = reserve_som(prod_sompr_ch4[il], remaining_som[2][il]);
          bd->d_soi2soi.ch4_sompr[il] += accepted;
          prod_sompr_ch4[il] = accepted / dt_hr;
        } else {
          prod_sompr_ch4[il] = 0.0;
        }

        if (tmp_sois.somcr[il] > 0.0){
          prod_somcr_ch4[il] = saturated_fraction * (ksomcr_ch4 * tmp_sois.somcr[il] * TResp_sat);
          const double accepted = reserve_som(prod_somcr_ch4[il], remaining_som[3][il]);
          bd->d_soi2soi.ch4_somcr[il] += accepted;
          prod_somcr_ch4[il] = accepted / dt_hr;
        } else {
          prod_somcr_ch4[il] = 0.0;
        }

        prod_gm2hr = (prod_rawc_ch4[il] + prod_soma_ch4[il] + prod_sompr_ch4[il] + prod_somcr_ch4[il]);

#if CH4_DIAGNOSTICS
        // DIAGNOSTIC: production using existing
        // hourly flux accumulation convention
        reported_production += prod_gm2hr * dt_hr;
#endif

        // Fan 2013 Eq. 9, converted back to umolL^-1hr^-1 for solver
        prod = (convert_gm2_to_umolL)*prod_gm2hr;

        // Accumulating to daily fluxes
        plant_gm2day += plant_gm2hr * dt_hr; // cumulated over 1 day, 24 time steps, Y.MI - in units of g m^-2 day^-1

        oxid_gm2day += oxid_gm2hr * dt_hr; // cumulated over 1 day, 24 time steps, Y.MI

        ebul_gm2day += ebul_gm2hr * dt_hr;               // cumulated over 1 time step, 1 hour - in units of g m^-2 day^-1
        ebul_efflux_gm2day += ebul_efflux_gm2hr * dt_hr; // cumulated over 1 time step, 1 hour - in units of g m^-2 day^-1

        // Accumulating ebullitions per layer across timesteps for output
        ch4_ebul_layer[il] += ebul_gm2hr * dt_hr;
        ch4_oxid_layer[il] += oxid_gm2hr * dt_hr;

        // modifying the reaction term to include inward and outward fluxes
        // Ebullition has already been applied to the physical pools.
        reaction_term = prod - oxid - plant; // ebullition already applied directly

#if CH4_DIAGNOSTICS
        // DIAGNOSTIC: reaction amounts supplied to solver
        budget.production +=
            prod * dt_hr * convert_umolL_to_gm2;

        budget.oxidation +=
            oxid * dt_hr * convert_umolL_to_gm2;

        budget.plant +=
            plant * dt_hr * convert_umolL_to_gm2;
#endif


        // Use the implicit root directly to avoid cancellation near zero.
        prev_pool_R[si] = c_new + prod * dt_hr;
        solver_rhs[si] = prev_pool_R[si];
    }

    // CH4-02/04/05: conservative finite-volume backward Euler diffusion.
    // Preserve the existing effective diffusivity formulation. Atmospheric
    // concentration is imposed at the top face of the first non-moss layer.
    // No separate moss/snow/water-film resistance is represented here.
    // Face conductances depend only on daily diffusivity and geometry.
    if (j == 1) {
      face_g[0] = 2.0 * diff[0] / methane_layers[0].layer->dz;
      for (int si = 1; si < numlay; ++si) {
        const double dl = diff[si - 1];
        const double dr = diff[si];
        face_g[si] = (dl > 0.0 && dr > 0.0)
            ? 1.0 / (0.5 * methane_layers[si - 1].layer->dz / dl
                   + 0.5 * methane_layers[si].layer->dz / dr)
            : 0.0;
      }
      face_g[numlay] = 0.0; // impermeable lower boundary
    }

#if CH4_DIAGNOSTICS
    double stock_before_diffusion = 0.0;
#endif
    for (int si = 0; si < numlay; ++si) {
      const double dz = methane_layers[si].layer->dz;
      const double a = dt_hr * face_g[si] / dz;
      const double c = dt_hr * face_g[si + 1] / dz;
      if (!std::isfinite(a + c) || !std::isfinite(prev_pool_R[si])) {
        throw std::runtime_error("CH4 diffusion: invalid matrix or reaction RHS");
      }
      // Rebuild every row: TriSolver modifies diagonal and RHS in place.
      lower_diagonal[si] = si == 0 ? 0.0 : -a;
      upper_diagonal[si] = si == numlay - 1 ? 0.0 : -c;
      main_diagonal[si] = 1.0 + a + c;
      solver_rhs[si] = prev_pool_R[si];
      if (si == 0) solver_rhs[si] += a * upper_bound;
#if CH4_DIAGNOSTICS
      stock_before_diffusion += prev_pool_R[si] * dz * convert_umolL_to_gm3;
#endif
    }

#if CH4_DIAGNOSTICS
    // DIAGNOSTIC: methane stock after direct
    // ebullition modifications but before solver
    const double stock_before_solver =
      totalCH4Carbon();
#endif

    TriSolver(numlay, lower_diagonal.data(), main_diagonal.data(),
              upper_diagonal.data(), solver_rhs.data(), solution.data());

    for (int si = 0; si < numlay; ++si) {
        currl = methane_layers[si].layer;
        const int il = methane_layers[si].bgc_index;

        // Existing pool update -- unchanged
        currl->ch4 = solution[si];

        // DIAGNOSTIC: concentration stability
        if (!std::isfinite(currl->ch4)) {

#if CH4_DIAGNOSTICS
            ++nonfinite_ch4_count;
#endif
            // Fail fast for this controlled CH4-01 experiment.
            std::cerr << "CH4-01: Non-finite methane concentration"
#if CH4_DIAGNOSTICS
                      << ", simulation day: " << ch4_simulation_day
#endif
                      << ", hourly step: " << j
                      << ", layer: " << il
                      << ", depth: " << currl->z << '\n';
#if CH4_DIAGNOSTICS
            ch4_csv.flush();
#endif
            throw std::runtime_error("Non-finite methane concentration");

#if CH4_DIAGNOSTICS
        } else {

            min_ch4_concentration = std::min(
                min_ch4_concentration,
                currl->ch4
            );

            if (currl->ch4 < 0.0) {
                ++negative_ch4_count;
            }
#endif
        }

    }

#if CH4_DIAGNOSTICS
    const double stock_after_solver =
      totalCH4Carbon();
#endif

    // Boundary flux evaluated at the same implicit concentration as the
    // matrix. Positive = emission, negative = atmospheric uptake.
    // G [m/hr] * C [umol/L] * dt [hr] * 0.012 -> g C/m2.
    const double boundary_diffusion = face_g[0] * (solution[0] - upper_bound)
                     * dt_hr * convert_umolL_to_gm3;
    if (!std::isfinite(boundary_diffusion)) {
      throw std::runtime_error("CH4 diffusion: non-finite boundary flux");
    }
#if CH4_DIAGNOSTICS
    const double diffusion_residual = stock_after_solver
        - stock_before_diffusion + boundary_diffusion;
    if (!std::isfinite(diffusion_residual) || !std::isfinite(boundary_diffusion)) {
      throw std::runtime_error("CH4 diffusion: non-finite mass balance");
    }
    daily_diffusion_residual += diffusion_residual;
    abs_diffusion_step_residual += std::abs(diffusion_residual);
    max_abs_diffusion_step_residual = std::max(
        max_abs_diffusion_step_residual, std::abs(diffusion_residual));
    daily_budget.diffusion += boundary_diffusion;
#endif
    diff_efflux_gm2day += boundary_diffusion;


#if CH4_DIAGNOSTICS
    // Includes net diffusion and any numerical/assembly discrepancy.
    const double solver_residual =
        stock_after_solver
      - stock_before_solver
      - budget.production
      + budget.oxidation
      + budget.plant; // direct ebullition precedes stock_before_solver

    if (std::isfinite(solver_residual)) {

        daily_solver_residual += solver_residual;

        daily_abs_solver_residual +=
            std::abs(solver_residual);

        max_abs_solver_residual = std::max(
            max_abs_solver_residual,
            std::abs(solver_residual)
        );

    } else {

        ++nonfinite_residual_count;
    }

    daily_budget.production += budget.production;
    daily_budget.oxidation += budget.oxidation;
    daily_budget.plant += budget.plant;
    daily_budget.ebullition += budget.ebullition;

    daily_budget.ebul_direct_removal +=
        budget.ebul_direct_removal;

    daily_budget.ebul_direct_addition +=
        budget.ebul_direct_addition;
#endif


  }

  //Storing daily CH4 movement for output
  for(int layer=0; layer<MAX_SOI_LAY; layer++){
    bd->d_soi2soi.ch4_ebul[layer] = ch4_ebul_layer[layer];
    bd->d_soi2a.ch4_oxid[layer] = ch4_oxid_layer[layer];
  }

  // Store ebullition and veg flux values (mostly for output)
  bd->d_soid.ch4ebulsum = ebul_gm2day;
    
  // Store physical pools at their BGC indices; excluded moss slots are zero.
  for (int il = 0; il < soil_count; ++il) {
    bd->daily_ch4_pool[id][il] = 0.0;
  }
  for (const auto& entry : methane_layers) {
    bd->daily_ch4_pool[id][entry.bgc_index] =
        entry.layer->ch4 * convert_umolL_to_gm3 * entry.layer->dz;
  }
  // Atmospheric diffusion is already integrated in g C m^-2 per day.

  //Fan Eq. 21
  efflux_gm2day = plant_gm2day + diff_efflux_gm2day + ebul_efflux_gm2day;

#if CH4_DIAGNOSTICS
  daily_budget.final = totalCH4Carbon();



  // Accepted production; actual monthly SOM debit remains to be verified.
  const double reported_residual =
        daily_budget.final
      - daily_budget.initial
      - reported_production
      + oxid_gm2day
      + plant_gm2day
      + ebul_efflux_gm2day
      + diff_efflux_gm2day;

    const double ebul_direct_net_loss =
        daily_budget.ebul_direct_removal
      - daily_budget.ebul_direct_addition;


  // Daily applied-process bookkeeping, excluding diffusion.
  const double applied_residual =
        daily_budget.final
      - daily_budget.initial
      - daily_budget.production
      + daily_budget.oxidation
      + daily_budget.plant
      + ebul_direct_net_loss; // includes atmospheric ebullition once

  // Preserve legacy residual definitions for comparisons; add full budget.
  const double full_applied_residual = applied_residual + daily_budget.diffusion;

  // A partial sum of finite hourly residuals cannot validate a full day.
  const double bookkeeping_residual = nonfinite_residual_count == 0
      ? applied_residual - daily_solver_residual
      : std::numeric_limits<double>::quiet_NaN();

  // CH4-08: independently measure the actual increment of extraction accumulators.
  double som_extraction_increment = 0.0;
  double som_max_pool_excess = 0.0;
  for (const auto& entry : methane_layers) {
    const int il = entry.bgc_index;
    const double extracted_rawc = bd->d_soi2soi.ch4_rawc[il] - initial_extraction[0][il];
    som_extraction_increment += extracted_rawc;
    som_max_pool_excess = std::max(som_max_pool_excess, extracted_rawc - initial_som[0][il]);
    const double extracted_soma = bd->d_soi2soi.ch4_soma[il] - initial_extraction[1][il];
    som_extraction_increment += extracted_soma;
    som_max_pool_excess = std::max(som_max_pool_excess, extracted_soma - initial_som[1][il]);
    const double extracted_sompr = bd->d_soi2soi.ch4_sompr[il] - initial_extraction[2][il];
    som_extraction_increment += extracted_sompr;
    som_max_pool_excess = std::max(som_max_pool_excess, extracted_sompr - initial_som[2][il]);
    const double extracted_somcr = bd->d_soi2soi.ch4_somcr[il] - initial_extraction[3][il];
    som_extraction_increment += extracted_somcr;
    som_max_pool_excess = std::max(som_max_pool_excess, extracted_somcr - initial_som[3][il]);
  }
  const double continuous_residual = interday_valid
      ? daily_budget.final - previous_final_stock - reported_production
        + oxid_gm2day + efflux_gm2day : missing;

    ch4_csv << std::setprecision(17)

      << ch4_simulation_day++ << ","
      << id << ","

      << daily_budget.initial << ","
      << daily_budget.final << ","

      << daily_budget.production << ","
      << daily_budget.oxidation << ","
      << daily_budget.plant << ","
      << daily_budget.ebullition << ","

      << daily_budget.ebul_direct_removal << ","
      << daily_budget.ebul_direct_addition << ","
      << ebul_direct_net_loss << ","

      << reported_production << ","
      << oxid_gm2day << ","
      << plant_gm2day << ","
      << ebul_efflux_gm2day << ","
      << diff_efflux_gm2day << ","
      << efflux_gm2day << ","

      << daily_solver_residual << ","
      << daily_abs_solver_residual << ","
      << max_abs_solver_residual << ","

      << reported_residual << ","
      << applied_residual << ","
      << bookkeeping_residual << ","

      << max_oxid_fraction << ","
      << (std::isfinite(min_ch4_concentration)
          ? min_ch4_concentration
          : std::numeric_limits<double>::quiet_NaN()) << ","

      << excessive_oxidation_count << ","
      << negative_ch4_count << ","
      << nonfinite_ch4_count << ","
      << nonfinite_oxid_count << ","
      << nonfinite_residual_count << ","
      << max_oxid_stiffness << ","
      << stiff_oxidation_count << ","
      << negative_oxidation_input_count << ","
      << (ebul_direct_net_loss - ebul_efflux_gm2day) << ","
      << max_abs_ebul_step_residual << ","
      << ebul_limited_count << ","
      << max_combined_sink_fraction << ","
      << max_abs_combined_sink_residual << ","
      << combined_sink_violation_count << ","
      << max_combined_excess_conc << ","
      << max_combined_excess_mass << ","
      << absolute_sink_violation_count << ","
      << subnormal_relative_violation_count << ","
      << worst_violation_c_old << ","
      << worst_violation_c_new << ","
      << worst_violation_microbial_rate << ","
      << worst_violation_plant_rate << ","
      << worst_violation_hour << ","
      << worst_violation_layer << ","
      << daily_microbial_oxidation << ","
      << daily_rhizospheric_oxidation << ","
      << numlay << "," << methane_layers.front().bgc_index << ","
      << methane_layers.back().bgc_index << ","
      << daily_diffusion_residual << ","
      << max_abs_diffusion_step_residual << ","
      << abs_diffusion_step_residual << ","
      << daily_budget.diffusion << ","
      << full_applied_residual << ","
      << (interday_valid ? previous_final_stock : missing) << ","
      << interday_change << ","
      << interday_valid << ","
      << (interday_valid ? numlay - previous_layer_count : 0) << ","
      << column_thickness << ","
      << (interday_valid ? column_thickness - previous_thickness : missing) << ","
      << geometry_changed << ","
      << continuous_residual << ","
      << (continuous_residual - interday_change - reported_residual) << ","
      << som_potential << ","
      << som_accepted << ","
      << som_limited << ","
      << som_limited_count << ","
      << som_extraction_increment << ","
      << (daily_budget.production - som_extraction_increment) << ","
      << som_max_pool_excess

      << '\n';

  if (ch4_simulation_day % 365 == 0) {
    ch4_csv.flush();
  }
  if (!ch4_csv) {
    throw std::runtime_error("Unable to write CH4 diagnostic CSV");
  }

  previous_owner = this;
  previous_final_stock = daily_budget.final;
  previous_layer_count = numlay;
  previous_thickness = column_thickness;
  previous_geometry = geometry;
#endif

  //Store ebullition and veg flux values (mostly for output)
  bd->daily_total_plant_ch4[id] = plant_gm2day;
 

  bd->d_soi2a.ch4efflux = efflux_gm2day;
  bd->d_soi2a.ch4efflux_ebul = ebul_efflux_gm2day;
  bd->d_soi2a.ch4effdiff = diff_efflux_gm2day;

  //Store daily values for output
  bd->daily_ch4_efflux[id] = bd->d_soi2a.ch4efflux;
  bd->daily_ch4_efflux_ebul[id] = bd->d_soi2a.ch4efflux_ebul;

  plant_gm2day = 0.0;
  ebul_gm2day = 0.0;
  ebul_efflux_gm2day = 0.0;
}

/** Writes Carbon values from each of the Ground object's Layers into the bd 
    structure (BGC Data).
*/
void Soil_Bgc::assignCarbonLayer2BdMonthly() {
  Layer* currl = ground->fstsoill;
  int lstprocessedlayer = 0;

  while(currl!=NULL) {
    if(currl->isSoil) {
      lstprocessedlayer = currl->solind-1;
      bd->m_sois.rawc[currl->solind-1] = currl->rawc;
      bd->m_sois.soma[currl->solind-1] = currl->soma;
      bd->m_sois.sompr[currl->solind-1]= currl->sompr;
      bd->m_sois.somcr[currl->solind-1]= currl->somcr;
    } else {
      break;
    }

    currl = currl->nextl;
  }

  for(int il = lstprocessedlayer+1; il<MAX_SOI_LAY; il++) {
    bd->m_sois.rawc[il] = 0.0;
    bd->m_sois.soma[il] = 0.0;
    bd->m_sois.sompr[il] = 0.0;
    bd->m_sois.somcr[il] = 0.0;
  }
}

void Soil_Bgc::prepareIntegration(const bool &mdnfeedback,
                                  const bool &mdavlnflg,
                                  const bool &mdbaseline) {
  this->set_nfeed(mdnfeedback);
  this->set_avlnflg(mdavlnflg);
  this->set_baseline(mdbaseline);

  // moss death rate if any (from Vegetation_bgc.cpp)
  mossdeathc    = bd->m_v2soi.mossdeathc;
  mossdeathn    = bd->m_v2soi.mossdeathn;

  // litter-fall C/N from Vegetation_bgc.cpp
  double blwlfc = bd->m_v2soi.ltrfalc[I_root];
  double abvlfc = fmax(0., bd->m_v2soi.ltrfalcall - blwlfc);
  double blwlfn = bd->m_v2soi.ltrfaln[I_root];
  double abvlfn = fmax(0., bd->m_v2soi.ltrfalnall - blwlfn);

  // Maybe the "below" calc should be done like this?:
  // double abvlfc = bd->m_v2soi.ltrfalc[I_stem] + bd->m_v2soi.ltrfalc[I_leaf];
  // double abvlfn = bd->m_v2soi.ltrfaln[I_stem] + bd->m_v2soi.ltrfaln[I_leaf];

  for(int i=0; i<cd->m_soil.numsl; i++) {
    //FIX litterfall should be added to the shallow layer
    //There *must* be a shallow layer
    //if(fstshlwl!=NULL). if(currl->isShlw() && prevl != shlw)
    //  add abvlfc and this shallow layer's blwlfc fraction
    //else
    //  just root death?
    //else if fstshlwl==NULL and there is litterfall, ERROR
    //if (cd->m_soil.type[i]>0) { WRONG
    //soillayer sl = ground ;lksadjf; [i];

    if( (i==0 && cd->m_soil.type[i]==1) ||
        ((i>0 && cd->m_soil.type[i]==1) && (cd->m_soil.type[i-1]!=1)) ) {
      // always put the litterfall from vascular and moss in the
      // first non-moss soil layer
      ltrflc[i] = abvlfc + bd->m_v2soi.mossdeathc + bd->m_v2soi.rtlfalfrac[i] * blwlfc;
      ltrfln[i] = abvlfn + bd->m_v2soi.mossdeathn + bd->m_v2soi.rtlfalfrac[i] * blwlfn;

      abvlfc = 0.;
      abvlfn = 0.;
    } else if(cd->m_soil.type[i]>0) {
      // root death is directly put into each soil layer
      ltrflc[i] = bd->m_v2soi.rtlfalfrac[i] * blwlfc;
      ltrfln[i] = bd->m_v2soi.rtlfalfrac[i] * blwlfn;
    }

    if (ltrflc[i]>0. && ltrfln[i]> 0.) {
      bd->m_soid.ltrfcn[i] = ltrflc[i]/ltrfln[i];
    } else {
      bd->m_soid.ltrfcn[i] = 0.0;
    }
  }

  //SOM decompositin Kd will updated based on previous 12
  //  month accumulative littering C/N
  updateKdyrly4all();

  if (this->nfeed == 1) {
    // vegetation root N extraction
    for (int i=0; i<cd->m_soil.numsl; i++) {
      rtnextract[i] = bd->m_soi2v.nextract[i];
    }

    //soil liq. water controlling factor for soil N
    //  minralization/immobilization and root N extraction
    for (int i=0; i<cd->m_soil.numsl; i++) {
      bd->m_soid.knmoist[i] = getKnsoilmoist(ed->m_soid.sws[i]);
    }

    //prepare total liq water and available N in soil zones above drainage depth
    //In this version of model, N leaching loss is assumed to with
    // drainage flow from all above-drainage profile as the
    // drainage zone - needs improvement here!
    totdzliq     = 0.;
    totdzavln    = 0.;

    for(int i=0; i<cd->m_soil.numsl; i++) {
      if((cd->m_soil.z[i]+cd->m_soil.dz[i]) <= ed->m_sois.draindepth) { //note: z is at the top of a layer
        totdzliq += fmax(0., ed->m_sois.liq[i]);
        totdzavln += fmax(0., bd->m_sois.avln[i]);
      } else {
        if (cd->m_soil.z[i]<ed->m_sois.draindepth) { //note: z is at the top of a layer
          double fdz = (ed->m_sois.draindepth - cd->m_soil.z[i])
                       /cd->m_soil.dz[i];
          totdzliq += fmax(0., ed->m_sois.liq[i])*fdz;
          totdzavln += fmax(0., bd->m_sois.avln[i])*fdz;
        } else {
          break;
        }
      }
    }

    if(cd->yrsdist < cd->fri) {
      bd->m_a2soi.orgninput = fd->fire_a2soi.orgn/12.;
    }
  }

  // dead standing C due to fire will put into ground debris
  d2wdebrisc = bd->m_v2soi.d2wdebrisc;

  if (this->nfeed == 1) {
    d2wdebrisn = bd->m_v2soi.d2wdebrisn;
  }
};

void Soil_Bgc::afterIntegration() {

  // Update layer values here instead of Integrator::y2cstate_soi()
  //  due to variable access.
  Layer* currl = ground->fstmossl;
  while(currl->nextl != NULL){
    currl->rawc = bd->m_sois.rawc[currl->solind-1];
    currl->soma = bd->m_sois.soma[currl->solind-1];
    currl->sompr = bd->m_sois.sompr[currl->solind-1];
    currl->somcr = bd->m_sois.somcr[currl->solind-1];

    currl->orgn = bd->m_sois.orgn[currl->solind-1];
    currl->avln = bd->m_sois.avln[currl->solind-1];

    currl = currl->nextl;
  }

  // Update total carbon pool array
  for(int i=0; i<cd->m_soil.numsl; i++) {
    bd->m_soid.tsomc[i] = bd->m_sois.rawc[i] + bd->m_sois.soma[i]
                          + bd->m_sois.sompr[i] + bd->m_sois.somcr[i];
  }
};

void Soil_Bgc::clear_del_structs(){
  //soistate_bgc del_sois
  del_sois.wdebrisc = 0.0;
  del_sois.wdebrisn = 0.0;

  //soi2soi_bgc del_soi2soi
  del_soi2soi.netnminsum = 0.0;
  del_soi2soi.nimmobsum = 0.0;

  //soi2atm_bgc del_soi2a
  del_soi2a.rhwdeb = 0.0;
  del_soi2a.rhrawcsum = 0.0;
  del_soi2a.rhsomasum = 0.0;
  del_soi2a.rhsomprsum = 0.0;
  del_soi2a.rhsomcrsum = 0.0;
  del_soi2a.rhsom = 0.0;

  //soi2lnd_bgc del_soi2l
  del_soi2l.doclost = 0.0;
  del_soi2l.avlnlost = 0.0;
  del_soi2l.orgnlost = 0.0;

  //atm2soi_bgc del_a2soi
  del_a2soi.orgcinput = 0.0;
  del_a2soi.orgninput = 0.0;
  del_a2soi.avlninput = 0.0;

  for(int il=0; il<MAX_SOI_LAY; il++){
    del_sois.rawc[il] = 0.0;
    del_sois.soma[il] = 0.0;
    del_sois.sompr[il] = 0.0;
    del_sois.somcr[il] = 0.0;
    del_sois.orgn[il] = 0.0;
    del_sois.avln[il] = 0.0;

    del_soi2soi.netnmin[il] = 0.0;
    del_soi2soi.nimmob[il] = 0.0;
    del_soi2soi.ch4_rawc[il] = 0.0;
    del_soi2soi.ch4_soma[il] = 0.0;
    del_soi2soi.ch4_sompr[il] = 0.0;
    del_soi2soi.ch4_somcr[il] = 0.0;

    del_soi2a.rhrawc[il] = 0.0;
    del_soi2a.rhsoma[il] = 0.0;
    del_soi2a.rhsompr[il] = 0.0;
    del_soi2a.rhsomcr[il] = 0.0;

    ch4_prod_rawc_monthly[il] = 0.0;
    ch4_prod_soma_monthly[il] = 0.0;
    ch4_prod_sompr_monthly[il] = 0.0;
    ch4_prod_somcr_monthly[il] = 0.0;
    ch4_oxid_monthly[il] = 0.0;
  }
};

void Soil_Bgc::initializeState() {

  // Set initiate state variable
  double shlwc = chtlu->initshlwc;
  double deepc = chtlu->initdeepc;
  double minec = chtlu->initminec;

  initSoilCarbon(shlwc, deepc, minec);
  assignCarbonLayer2BdMonthly();

  bd->m_sois.wdebrisc = 0;

  // Initial N based on input total and SOM C profile
  double sum_total_C = shlwc + deepc + minec;

  for (int il=0; il<MAX_SOI_LAY; il++ ) {
    double total_monthly_C = bd->m_sois.rawc[il] +
                             bd->m_sois.soma[il] +
                             bd->m_sois.sompr[il] +
                             bd->m_sois.somcr[il];

    // Available N should only be calculated where roots are actively
    // turning over (ie, root zone)
    bool root_presence = false;
    double sum_root_frac = 0.0;

    for (int ipft=0; ipft<NUM_PFT; ++ipft) {
      sum_root_frac += cd->m_soil.frootfrac[il][ipft];
    }

    if (sum_root_frac > 0.0) {
      root_presence = true;
    }

    if (total_monthly_C > 0.0 && sum_total_C > 0.0) {

      if (root_presence) {
        bd->m_sois.avln[il] = chtlu->initavln * total_monthly_C/sum_total_C;
      } else {
        bd->m_sois.avln[il] = 0.0;
      }

      bd->m_sois.orgn [il] = chtlu->initsoln * total_monthly_C/sum_total_C;

    } else {
      bd->m_sois.avln [il] = 0.0;
      bd->m_sois.orgn [il] = 0.0;
    }
  } // end soil layer loop
}

void Soil_Bgc::set_state_from_restartdata(const RestartData & rdata) {

  for (int il =0; il<MAX_SOI_LAY; il++) {

    if(rdata.rawc[il]>=0) {
      bd->m_sois.rawc[il] = rdata.rawc[il];
    } else {
      bd->m_sois.rawc[il] = 0;
    }

    if(rdata.soma[il]>=0) {
      bd->m_sois.soma[il] = rdata.soma[il];
    } else {
      bd->m_sois.soma[il] = 0;
    }

    if(rdata.sompr[il]>=0) {
      bd->m_sois.sompr[il]= rdata.sompr[il];
    } else {
      bd->m_sois.sompr[il] = 0;
    }

    if(rdata.somcr[il]>=0) {
      bd->m_sois.somcr[il]= rdata.somcr[il];
    } else {
      bd->m_sois.somcr[il] = 0;
    }

    if(rdata.orgn[il]>=0) {
      bd->m_sois.orgn[il] = rdata.orgn[il];
    } else {
      bd->m_sois.orgn[il] = 0;
    }

    if(rdata.avln[il]>=0) {
      bd->m_sois.avln[il] = rdata.avln[il];
    } else {
      bd->m_sois.avln[il] = 0;
    }

    for(int i=0; i<10; i++) {
      bd->prvltrfcnque[il].clear();
      double tmpcn = rdata.prvltrfcnA[i][il];

      if(tmpcn!=MISSING_D) {
        bd->prvltrfcnque[il].push_back(tmpcn);
      }
    }
  }

  ground->set_ch4_bylayer(&rdata.ch4[0]);

  bd->m_sois.wdebrisc = rdata.wdebrisc;
  bd->m_sois.wdebrisn = rdata.wdebrisn;
  assignCarbonBd2LayerMonthly();
};

void Soil_Bgc::initializeParameter() {
  BOOST_LOG_SEV(glg, info) << "Initializing parameters in Soil_Bgc from chtlu (CohortLookup) values.";
  calpar.micbnup    = chtlu->micbnup;
  calpar.kdcrawc    = chtlu->kdcrawc;
  calpar.kdcsoma    = chtlu->kdcsoma;
  calpar.kdcsompr   = chtlu->kdcsompr;
  calpar.kdcsomcr   = chtlu->kdcsomcr;
  calpar.s2df_rawc = chtlu->s2df_rawc;
  calpar.s2df_soma = chtlu->s2df_soma;
  calpar.s2df_sompr = chtlu->s2df_sompr;
  calpar.s2df_somcr = chtlu->s2df_somcr;
  calpar.d2mf_rawc = chtlu->d2mf_rawc;
  calpar.d2mf_soma = chtlu->d2mf_soma;
  calpar.d2mf_sompr = chtlu->d2mf_sompr;
  calpar.d2mf_somcr = chtlu->d2mf_somcr;
  calpar.kdcrawc_ch4 = chtlu->kdcrawc_ch4;
  calpar.kdcsoma_ch4 = chtlu->kdcsoma_ch4;
  calpar.kdcsompr_ch4 = chtlu->kdcsompr_ch4;
  calpar.kdcsomcr_ch4 = chtlu->kdcsomcr_ch4;
  calpar.ch4_ebul_rate = chtlu->ch4_ebul_rate;
  calpar.ch4_transport_rate = chtlu->ch4_transport_rate;
  calpar.prodq10_ch4 = chtlu->prodq10_ch4;
  calpar.oxidq10_ch4 = chtlu->oxidq10_ch4;
  calpar.prodTref_ch4 = chtlu->prodTref_ch4;
  calpar.oxidTref_ch4 = chtlu->oxidTref_ch4;
  calpar.oxidkm_ch4 = chtlu->oxidkm_ch4;
  calpar.oxidVmax_ch4 = chtlu->oxidVmax_ch4;

  bgcpar.rhq10 = chtlu->rhq10;
  bgcpar.rhmoistfrozen = chtlu->rhmoistfrozen;  
  bgcpar.moistmin = chtlu->moistmin;
  bgcpar.moistmax = chtlu->moistmax;
  bgcpar.moistopt = chtlu->moistopt;
  bgcpar.fsoma = chtlu->fsoma;
  bgcpar.fsompr = chtlu->fsompr;
  bgcpar.fsomcr = chtlu->fsomcr;
  bgcpar.som2co2 = chtlu->som2co2;
  bgcpar.lcclnc = chtlu->lcclnc;
  bgcpar.kn2 = chtlu->kn2;
  bgcpar.propftos = chtlu->propftos;
  bgcpar.fnloss = chtlu->fnloss;
  bgcpar.nmincnsoil = chtlu->nmincnsoil;

  BOOST_LOG_SEV(glg, info) << "Calculating parameter in Soil_Bgc from Jenkinson and Rayner (1977).";
  // Alternatively these can be estimated from Ks calibrated.
  // Jenkinson and Rayner (1977):
  //   1t plant C / ha / yr for 10,000yrs, will produce:
  //   0.48t RAWC + 0.28t SOMA + 11.3t SOMPR + 12.2t SOMCR = 24.26 tC
  bgcpar.eqrawc = 0.48 / (0.48 + 0.28 + 11.3 + 12.2);
  bgcpar.eqsoma = 0.28 / (0.48 + 0.28 + 11.3 + 12.2);
  bgcpar.eqsompr = 11.3 / (0.48 + 0.28 + 11.3 + 12.2);
  bgcpar.eqsomcr = 12.2 / (0.48 + 0.28 + 11.3 + 12.2);

  BOOST_LOG_SEV(glg, info) << "Calculating decay in Soil_Bgc.";
  decay = 0.26299 +
          (1.14757 * bgcpar.propftos) -
          (0.42956 * pow((double)bgcpar.propftos, 2.0));
}

void Soil_Bgc::initSoilCarbon(double & initshlwc, double & initdeepc,
                              double & initminec) {
  for(int il =0; il <MAX_SOI_LAY ; il++) {
    bd->m_sois.rawc[il] = 0.0;
    bd->m_sois.soma[il] = 0.0;
    bd->m_sois.sompr[il] = 0.0;
    bd->m_sois.somcr[il] = 0.0;
  }

  initOslayerCarbon(initshlwc, initdeepc);

  if (initminec<0.10) {
    initminec = 0.10;
  }

  initMslayerCarbon(initminec);
};

// initialize Organic Soil layers' carbon based on input layer thickness
void Soil_Bgc::initOslayerCarbon(double & shlwc, double & deepc) {
  Layer* currl = ground->fstsoill;
  double dbmtop = 0.0;
  double dbmbot = 0.0;
  double cumcarbontop = 0.0;
  double cumcarbonbot = 0.0;
  double cumcarbonshlw = 0.0;
  double cumcarbondeep = 0.0;

  while(currl!=NULL) {
    if(currl->isSoil) {
      if (currl->isMineral || currl->isRock) {
        break;
      }

      if (currl==ground->fstmossl
          || currl==ground->fstshlwl
          || currl==ground->fstdeepl) {
        dbmtop = 0.0;
        cumcarbontop = 0.0;
      }

      dbmbot = dbmtop+currl->dz;

      if(currl->isFibric) {
        cumcarbonbot = ground->soildimpar.coefshlwa
                       * pow(dbmbot*100., ground->soildimpar.coefshlwb*1.)
                       * 10000; //from gC/cm2 to gC/m2
        cumcarbonshlw += cumcarbonbot - cumcarbontop;
      } else if(currl->isHumic) {
        cumcarbonbot = ground->soildimpar.coefdeepa
                       * pow(dbmbot*100., ground->soildimpar.coefdeepb*1.)
                       * 10000; //from gC/cm2 to gC/m2
        cumcarbondeep += cumcarbonbot - cumcarbontop;
      }

      if( cumcarbonbot - cumcarbontop > 0.0 ) {
        if (currl->isOrganic) {
          currl->rawc  = bgcpar.eqrawc * (cumcarbonbot - cumcarbontop); //note: those eq-fractions of SOM pools must be estimated before
          currl->soma  = bgcpar.eqsoma * (cumcarbonbot - cumcarbontop);
          currl->sompr = bgcpar.eqsompr * (cumcarbonbot - cumcarbontop);
          currl->somcr = bgcpar.eqsomcr * (cumcarbonbot - cumcarbontop);
        } else if (currl->isMoss) {

          // moss layers are not 'normal' soil organic layers, so contain
          // no C in the normal soil C pools
          currl->rawc  = 0.0;
          currl->soma  = 0.0;
          currl->sompr = 0.0;
          currl->somcr = 0.0;

        } else {
          currl->rawc  = 0.0;
          currl->soma  = 0.0;
          currl->sompr = 0.0;
          currl->somcr = 0.0;
        }
      } else {
        currl->rawc  = 0.0;
        currl->soma  = 0.0;
        currl->sompr = 0.0;
        currl->somcr = 0.0;
      }

      cumcarbontop = cumcarbonbot;
      dbmtop = dbmbot;
    } else {
      break;
    }

    currl = currl->nextl;
  }

  //Above calculation will give all soil organic layer C content UPON two
  //  parameters and thickness, the following will adjust that by
  //  actual initial SOMC amount as an input
  double adjfactor = 1.0;
  currl = ground->fstshlwl;

  while(currl!=NULL) {
    if(currl->isSoil) {
      if(currl->isOrganic) {
        if (currl->isFibric) {
          adjfactor = shlwc/cumcarbonshlw;
        } else if (currl->isHumic) {
          adjfactor = deepc/cumcarbondeep;
        }

        currl->rawc  *= adjfactor;
        currl->soma  *= adjfactor;
        currl->sompr *= adjfactor;
        currl->somcr *= adjfactor;
      } else {
        break;
      }
    }

    currl = currl->nextl;
  }
};

void Soil_Bgc::initMslayerCarbon(double & minec) {
  double dbm = 0.;
  double prevcumcarbon = 0.;
  double cumcarbon = 0.;
  double ca =  ground->soildimpar.coefminea;
  double cb = ground->soildimpar.coefmineb;
  Layer* currl = ground->fstminel;
  double totsomc = 0.0;

  while(currl!=NULL) {
    if(currl->isSoil) {
      dbm += currl->dz;
      cumcarbon = ca*(pow(dbm*100,cb))*10000;

      if(cumcarbon-prevcumcarbon>0.01 && dbm<=5.0) {  // somc will not exist more than 2 m intially
        currl->rawc  = bgcpar.eqrawc * (cumcarbon -prevcumcarbon);
        currl->soma  = bgcpar.eqsoma * (cumcarbon -prevcumcarbon);
        currl->sompr = bgcpar.eqsompr * (cumcarbon -prevcumcarbon);
        currl->somcr = bgcpar.eqsomcr * (cumcarbon -prevcumcarbon);
      } else {
        currl->rawc  = 0.0;    //
        currl->soma  = 0.0;
        currl->sompr = 0.0;
        currl->somcr = 0.0;
      }

      prevcumcarbon = cumcarbon;
      totsomc += currl->rawc+currl->soma+currl->sompr+currl->somcr;
    } else {
      break;
    }

    currl =currl->nextl;
  }

  //Above calculation will give all soil mineral layer C content UPON
  //  two parameters, the following will adjust that by actual
  //  initial MINEC amount as an input
  double adjfactor = 1.0;

  if (totsomc>0.) {
    adjfactor=minec/totsomc;
  }

  currl = ground->fstminel;

  while(currl!=NULL) {
    if(currl->isSoil) {
      currl->rawc *= adjfactor;
      currl->soma *= adjfactor;
      currl->sompr *= adjfactor;
      currl->somcr *= adjfactor;
    }

    currl =currl->nextl;
  }
};

// before delta and afterdelta are considered in Integrator
void Soil_Bgc::deltac() {
  double krawc = 0.0;     // for littering materials (in model, rawc)
  double ksoma = 0.0;     // for active SOM (in model, soma)
  double ksompr = 0.0;    // for PR SOM (in model, sompr)
  double ksomcr = 0.0;    // for CR SOM (in model, somcr)

  for (int il =0; il<cd->m_soil.numsl; il++) {
    //HG: 01122023 - this condition allows for winter respiration
    //(Natali et al. 2019, Nature Climate Change)
    if (ed->m_sois.ts[il] < 0.0) {
      bd->m_soid.rhmoist[il] = bgcpar.rhmoistfrozen;
    } else {
      // Yuan: vwc normalized by total pore - this will allow
      // respiration (methane/oxidation) implicitly
      // BM: Not sure what this comment means? HG?
      bd->m_soid.rhmoist[il] = getRhmoist( ed->m_soid.sws[il],
                                           bgcpar.moistmin,
                                           bgcpar.moistmax,
                                           bgcpar.moistopt );
    }

    bd->m_soid.rhq10[il] = getRhq10(ed->m_sois.ts[il]);
    krawc = bgcpar.kdrawc[il];
    ksoma = bgcpar.kdsoma[il];
    ksompr = bgcpar.kdsompr[il];
    ksomcr = bgcpar.kdsomcr[il];

    if(tmp_sois.rawc[il]>0.) {
      del_soi2a.rhrawc[il] = (krawc * tmp_sois.rawc[il]
                              * bd->m_soid.rhmoist[il] * bd->m_soid.rhq10[il]);
    } else {
      del_soi2a.rhrawc[il] = 0.;
    }

    if(tmp_sois.soma[il]>0) {
      del_soi2a.rhsoma[il] = ksoma*tmp_sois.soma[il]
                             * bd->m_soid.rhmoist[il] * bd->m_soid.rhq10[il];
    } else {
      del_soi2a.rhsoma[il] = 0.;
    }

    if(tmp_sois.sompr[il]>0) {
      del_soi2a.rhsompr[il] = ksompr*tmp_sois.sompr[il]
                              * bd->m_soid.rhmoist[il] * bd->m_soid.rhq10[il];
    } else {
      del_soi2a.rhsompr[il] = 0.;
    }

    if(tmp_sois.somcr[il]>0) {
      del_soi2a.rhsomcr[il] = ksomcr*tmp_sois.somcr[il]
                              * bd->m_soid.rhmoist[il] * bd->m_soid.rhq10[il];
    } else {
      del_soi2a.rhsomcr[il] = 0.;
    }

    del_soi2soi.ch4_rawc[il] = bd->m_soi2soi.ch4_rawc[il];
    del_soi2soi.ch4_soma[il] = bd->m_soi2soi.ch4_soma[il];
    del_soi2soi.ch4_sompr[il] = bd->m_soi2soi.ch4_sompr[il];
    del_soi2soi.ch4_somcr[il] = bd->m_soi2soi.ch4_somcr[il];

  } // loop for each soil layer

  // for wood debris at ground surface
  del_soi2a.rhwdeb = 0.;

  if(tmp_sois.wdebrisc > 0) {
    double rhmoist_wd = 0.0;
    double rhq10_wd = 0.0;
    double wdkd = 0.0;

    for (int il =0; il<cd->m_soil.numsl; il++) {
      if(cd->m_soil.type[il] > 0) { // 0 moss 1 shlw, and 2 deep
        rhmoist_wd = bd->m_soid.rhmoist[il];
        rhq10_wd = bd->m_soid.rhq10[il];
        wdkd = bgcpar.kdrawc[il];
        break; // Taking the first non-moss layer's only for wood debris
      }
    }

    del_soi2a.rhwdeb = wdkd * tmp_sois.wdebrisc * rhmoist_wd * rhq10_wd;
  }
};

/** soil N budget */
void Soil_Bgc::deltan() {
  if (this->nfeed == 1) { // soil-plant N cycle switched on
    // Total N immobilization and net mineralization
    totnetnmin = 0.0;

    for(int i=0; i<cd->m_soil.numsl; i++) {
      double totc = tmp_sois.rawc[i] +
                    tmp_sois.soma[i] +
                    tmp_sois.sompr[i] +
                    tmp_sois.somcr[i];

      double rhsum = del_soi2a.rhrawc[i] +
                     del_soi2a.rhsoma[i] +
                     del_soi2a.rhsompr[i]+
                     del_soi2a.rhsomcr[i];

      double nimmob = getNimmob(ed->m_sois.liq[i], totc,
                                tmp_sois.orgn[i], tmp_sois.avln[i],
                                bd->m_soid.knmoist[i], bgcpar.kn2);

      del_soi2soi.nimmob[i] = nimmob;
      del_soi2soi.netnmin[i] = getNetmin(nimmob, totc, tmp_sois.orgn[i],
                                         rhsum ,bgcpar.nmincnsoil,
                                         decay, calpar.micbnup, ed->m_sois.ts[i]);

      totnetnmin += del_soi2soi.netnmin[i];
    }

    //m_soi2v.nuptake IS calculated in Vegetation_Bgc.cpp and
    //  integrated in 'Cohort.cpp'
    totnextract = 0.;

    for (int il=0; il<MAX_SOI_LAY; il++) {
      totnextract += bd->m_soi2v.nextract[il];
    }

    if (this->avlnflg == 1) { // open-N (inorganic) swithed on - note here ONLY 'lost' considered, while 'input' shall be from outside if any
      del_soi2l.avlnlost = 0.;  // N leaching out with drainage water

      if(totdzliq>0) {
        del_soi2l.avlnlost = totdzavln / totdzliq * bgcpar.fnloss
                             * ed->m_soi2l.qdrain;
      }

      if(ed->m_sois.liq[0]>0) { // N loss with surface runoff water
        del_soi2l.avlnlost += tmp_sois.avln[0] / ed->m_sois.liq[0]
                              * bgcpar.fnloss * ed->m_soi2l.qover;
      }

      if( del_soi2l.avlnlost > totdzavln - totnextract
          + totnetnmin + bd->m_a2soi.avlninput) {
        del_soi2l.avlnlost = totdzavln - totnextract
                             + totnetnmin + bd->m_a2soi.avlninput;
      }

      if (del_soi2l.avlnlost < 0) {
        del_soi2l.avlnlost = 0.0;
        double nminadj = del_soi2l.avlnlost +
                         totnextract - bd->m_a2soi.avlninput - totdzavln;

        for(int i=0; i<cd->m_soil.numsl; i++) {
          del_soi2soi.netnmin[i] *=nminadj/totnetnmin;
        }
      }
    } else { // End (this->avlnflg == 1)
      // N budget estimation of inorganic N loss
      del_soi2l.avlnlost = bd->m_a2soi.avlninput -
                           totnextract + totnetnmin;
    }

    if ( !this->baseline ) {
      del_soi2l.orgnlost = 0.0; // Dynamic Organic N lost - not yet done.
                                // this is the portal for future development.
    } else {
      // note: this will re-estimate the fire-emission re-deposition
      del_a2soi.orgninput = 0.;
      del_soi2l.orgnlost = 0.;
      double tsomcsum=bd->m_soid.rawcsum+bd->m_soid.somasum
                      +bd->m_soid.somprsum+bd->m_soid.somcrsum;
      double orgneven = tsomcsum/bgcpar.nmincnsoil;

      if ( orgneven >= bd->m_soid.orgnsum) {
        //This forces the C:N ratio in all the soil layers to be
        //equal to the C:N ratio in the parameter file.
        del_a2soi.orgninput += orgneven - bd->m_soid.orgnsum;
      } else {
        del_soi2l.orgnlost  += bd->m_soid.orgnsum - orgneven;
      }
    } // End baseline
  } // end if (nfeed)
};

void Soil_Bgc::deltastate() {
  /////////////// Carbon pools in soil ///////////////////////////////////
  // (I) soil respiration and C pool internal transformation
  //Yuan: the following is modified, assuming that -
  // 1) Jenkinson et al, 1977, soil science 123: 298 - 305
  //    when C is respired, 1 C will produce:
  //      0.076 microbial biomass C,
  //      0.125 physically-resistant C,
  //      0.0035 chemically-resistant C
  //    and the rest are released as CO2
  //In this code, those fractions can be as inputs
  // the ratio of SOM products per unit of CO2 respired
  double somtoco2 = (double)bgcpar.som2co2;
  // the fraction of SOMA in total SOM product
  double fsoma    = (double)bgcpar.fsoma;
  // the fraction of SOMPR in total SOM product
  double fsompr   = (double)bgcpar.fsompr;
  // the fraction of SOMCR in total SOM product
  double fsomcr   = (double)bgcpar.fsomcr;

  // 2) If soil respiration known, then internal C pool transformation
  //      can be estimated as following
  for(int il=0; il<cd->m_soil.numsl; il++) {
    double rhsum = del_soi2a.rhrawc[il] +
                   del_soi2a.rhsoma[il] +
                   del_soi2a.rhsompr[il] +
                   del_soi2a.rhsomcr[il];

                   // Only calculate these pools for non-moss layers...
                   if (cd->m_soil.type[il] > 0)
    {
      // So note that: root death is the reason for deep SOM increment
      // ch4 processes are only calculated if ch4 is enabled in config file
      del_sois.rawc[il] = ltrflc[il] - del_soi2a.rhrawc[il] * (1.0+somtoco2) - del_soi2soi.ch4_rawc[il];

      del_sois.soma[il] = (rhsum * somtoco2 * fsoma) -
                          del_soi2a.rhsoma[il] * (1.0+somtoco2) - del_soi2soi.ch4_soma[il];

      del_sois.sompr[il] = (rhsum * somtoco2 * fsompr) -
                           del_soi2a.rhsompr[il] * (1.0+somtoco2) - del_soi2soi.ch4_sompr[il];

      del_sois.somcr[il] = rhsum * somtoco2 * fsomcr -
                           del_soi2a.rhsomcr[il] * (1.0+somtoco2) - del_soi2soi.ch4_somcr[il];
    }
  }

  //ground surface wood debris decrement, if any
  del_sois.wdebrisc = d2wdebrisc- del_soi2a.rhwdeb;
  //(II) moving/mixing portion of C among layers
  //fibric-C (rawc) will NOT to move between layers
  double s2df_rawc = calpar.s2df_rawc; //sensitivity analysis required
  double s2df_soma = calpar.s2df_soma;     // sensitivity analysis required
  double s2df_sompr = calpar.s2df_sompr;        // sensitivity analysis required
  double s2df_somcr = calpar.s2df_somcr;             // sensitivity analysis required
  double d2mf_rawc = calpar.d2mf_rawc;                // sensitivity analysis required
  double d2mf_soma = calpar.d2mf_soma;                    // sensitivity analysis required
  double d2mf_sompr = calpar.d2mf_sompr;                       // sensitivity analysis required
  double d2mf_somcr = calpar.d2mf_somcr;                            // sensitivity analysis required
  //  double mobiletoco2 = (double)bgcpar.fsoma*(double)bgcpar.som2co2;
  double mobiletoco2 = (double)bgcpar.som2co2; //sensitivity analysis required
//  double xtopdlthick  = fmin(0.10, cd->m_soil.deepthick);  //Yuan: the max. thickness of deep-C layers, which shallow-C can move into
//  double xtopmlthick  = 0.20;                              //Yuan: the max. thickness of mineral-C layers, which deep-C can move into
  double xtopdlthick  = cd->m_soil.deepthick;  //sensitivity analysis required
  double xtopmlthick  = 5.2;                   //sensitivity analysis required           
  double s2d_rawc = 0.0;  // read "soil to deep"?
  double s2d_soma = 0.0;
  double s2d_sompr = 0.0;
  double s2d_somcr = 0.0;
  double s2d_orgn    = 0.0;
  double d2m_rawc = 0.0;  // read "soil to deep"?
  double d2m_soma = 0.0;
  double d2m_sompr = 0.0;
  double d2m_somcr = 0.0;
  double d2mcarbon = 0.0;   // read "deep to mineral"?
  double d2m_orgn   = 0.0;
  double dlleft    = xtopdlthick;
  double mlleft    = xtopmlthick;
  double dcaddfrac = 0.0;
  double thickadded= 0.0;
  double del_orgn[MAX_SOI_LAY]= {0.0}; // soil org. N change with SOMC transformation and/or allocation

  for(int il=0; il<cd->m_soil.numsl; il++) {
    // 1) most of resistant-C increment into the fibric-horizon (generated
    //      above) will move down so that fibric horizon will be
    //      coarse-material dominated (active SOM will remain)
    if (cd->m_soil.type[il]<=1) {
      if (del_sois.sompr[il] > 0.) {
        s2d_sompr += del_sois.sompr[il]*s2df_sompr;   //
        del_sois.sompr[il] *= (1.0-s2df_sompr); // <<-- NOTE: may set delta sompr to zero?
      }

      if (del_sois.somcr[il] > 0.) {
        s2d_somcr += del_sois.somcr[il]*s2df_somcr;   //
        del_sois.somcr[il] *= (1.0-s2df_somcr);
      }

      if (del_sois.soma[il] > 0.) {
        s2d_soma += del_sois.soma[il]*s2df_soma;   //
        del_sois.soma[il] *= (1.0-s2df_soma);
      }

      if (del_sois.rawc[il] > 0.) {
        s2d_rawc += del_sois.rawc[il]*s2df_rawc;   //
        del_sois.rawc[il] *= (1.0-s2df_rawc);
      }

      if (this->nfeed == 1) {  // move orgn with SOMC as well
        double totsomc = tmp_sois.rawc[il] + tmp_sois.soma[il]
                         + tmp_sois.sompr[il] + tmp_sois.somcr[il];

//        if (totsomc > (s2dcarbon1 + s2dcarbon2)) {
//          del_orgn[il] = - (s2dcarbon1+s2dcarbon2) / totsomc
//                          * tmp_sois.orgn[il]; //assuming C/N same for all
                                               //  SOM components
        if (totsomc > (s2d_rawc + s2d_soma + s2d_somcr + s2d_sompr)) {
          del_orgn[il] = - (s2d_rawc + s2d_soma + s2d_somcr + s2d_sompr) / totsomc
                          * tmp_sois.orgn[il]; //assuming C/N same for all
                                               //  SOM components
        } else {
          del_orgn[il] = 0.0;
        }

        s2d_orgn += (-del_orgn[il]); //note: del_orgn[il] above is not positive
      }

      // In case there is no existing deep humific layer
      if (il<(cd->m_soil.numsl-1) && cd->m_soil.type[il+1]>2) {
        // NOTE:
        // Should this been 'cd->m_soil.type[il+1] > 1'??
        // Also, not sure how this is supposed to work, since we are w/in the
        // fibric layer check - not sure how this code will ever execute...

        del_sois.sompr[il] += s2d_sompr; // Let the humified SOM C staying
                                          // in the last fibrous layer,
        del_sois.somcr[il] += s2d_somcr; // Which later on, if greater than a
                                          // min. value, will form a new
                                          // humic layer
        del_sois.soma[il] += s2d_soma; // Which later on, if greater than a
                                          // min. value, will form a new
                                          // humic layer
        del_sois.rawc[il] += s2d_rawc; // Which later on, if greater than a
                                          // min. value, will form a new
                                          // humic layer

        if (this->nfeed == 1) {
          del_orgn[il] += s2d_orgn;
        }
      }

    // end soil type 0 or 1
    } else if (cd->m_soil.type[il]==2 && dlleft>0) {
      // Humic layers...
      // 2) s2dcarbon from above will move into the 'xtopdlthick';
      thickadded = fmin(cd->m_soil.dz[il], dlleft);
      dcaddfrac = thickadded / xtopdlthick;
      dlleft -= thickadded;
      del_sois.sompr[il] += dcaddfrac * s2d_sompr;
      del_sois.somcr[il] += dcaddfrac * s2d_somcr;
      del_sois.soma[il] += dcaddfrac * s2d_soma;
      del_sois.rawc[il] += dcaddfrac * s2d_rawc;

      if (this->nfeed == 1) {
        del_orgn[il]+=s2d_orgn * dcaddfrac;
      }

      // 3) meanwhile, the most mobilable portion of increment in
      //    deep-C layers will move down
      //    Here,
      //    (1) the mobilable portion is assumed to equal the SOMA
      //        production ONLY in value
      //    if any suggestion on this fraction (i.e., mobiletoco2) from
      //    field work, it should be modified;
      //
      //    (2) the mobilable portion is assumed to be related to
      //        decomposition activity, rather than directly to the
      //        substrate itself, because theorectically this mobile SOM C
      //        should be related to microbial activity

//      double rhsum = del_soi2a.rhrawc[il] + del_soi2a.rhsoma[il]
//                     + del_soi2a.rhsompr[il] + del_soi2a.rhsomcr[il];
//
//      if (rhsum > 0.0) {
//        double totmobile = rhsum*mobiletoco2;
//        d2mcarbon += totmobile;
//        del_sois.rawc[il]  -= del_soi2a.rhrawc[il]*mobiletoco2;
//        del_sois.soma[il]  -= del_soi2a.rhsoma[il]*mobiletoco2;
//        del_sois.sompr[il] -= del_soi2a.rhsompr[il]*mobiletoco2;
//        del_sois.somcr[il] -= del_soi2a.rhsomcr[il]*mobiletoco2;
//
//        if (this->nfeed == 1) {
//          double totsomc = tmp_sois.rawc[il] + tmp_sois.soma[il]
//                           + tmp_sois.sompr[il] + tmp_sois.somcr[il];
//
//          if (totsomc > totmobile) {
//            del_orgn [il] = - totmobile/totsomc*tmp_sois.orgn[il]; //assuming C/N same for all SOM components
//          } else {
//            del_orgn[il] = 0.0;
//          }
//
//          d2morgn += (-del_orgn[il]); //note: del_orgn[il] above is not positive
//        }
//      }



      if (del_sois.sompr[il] > 0.) {
        d2m_sompr += del_sois.sompr[il]*d2mf_sompr;   //
        del_sois.sompr[il] *= (1.0-d2mf_sompr); // <<-- NOTE: may set delta sompr to zero?
      }

      if (del_sois.somcr[il] > 0.) {
        d2m_somcr += del_sois.somcr[il]*d2mf_somcr;   //
        del_sois.somcr[il] *= (1.0-d2mf_somcr);
      }

      if (del_sois.soma[il] > 0.) {
        d2m_soma += del_sois.soma[il]*d2mf_soma;   //
        del_sois.soma[il] *= (1.0-d2mf_soma);
      }

      if (del_sois.rawc[il] > 0.) {
        d2m_rawc += del_sois.rawc[il]*d2mf_rawc;   //
        del_sois.rawc[il] *= (1.0-d2mf_rawc);
      }

      if (this->nfeed == 1) {  // move orgn with SOMC as well
        double totsomc = tmp_sois.rawc[il] + tmp_sois.soma[il]
                         + tmp_sois.sompr[il] + tmp_sois.somcr[il];

//        if (totsomc > (s2dcarbon1 + s2dcarbon2)) {
//          del_orgn[il] = - (s2dcarbon1+s2dcarbon2) / totsomc
//                          * tmp_sois.orgn[il]; //assuming C/N same for all
                                               //  SOM components
        if (totsomc > (d2m_rawc + d2m_soma + d2m_somcr + d2m_sompr)) {
          del_orgn[il] = - (d2m_rawc + d2m_soma + d2m_somcr + d2m_sompr) / totsomc
                          * tmp_sois.orgn[il]; //assuming C/N same for all
                                               //  SOM components
        } else {
          del_orgn[il] = 0.0;
        }

        d2m_orgn += (-del_orgn[il]); //note: del_orgn[il] above is not positive
      }



    // end soil type 2 and 'dlleft>0'
    } else if (cd->m_soil.type[il]==3) { // mineral layers...
      // 4) d2mcarbon from above will move into the 'xtopmlthick';
      thickadded = fmin(cd->m_soil.dz[il], mlleft);
      dcaddfrac = thickadded/xtopmlthick;
      mlleft -= thickadded;
      double tsom = tmp_sois.rawc[il] + tmp_sois.soma[il] + tmp_sois.sompr[il] + tmp_sois.somcr[il];

//      if (tsom > 0.0) {
//        del_sois.soma[il]+= dcaddfrac*d2mcarbon*(tmp_sois.soma[il]/tsom);
//        del_sois.sompr[il]+= dcaddfrac*d2mcarbon*(tmp_sois.sompr[il]/tsom);
//        del_sois.somcr[il]+= dcaddfrac*d2mcarbon*(tmp_sois.somcr[il]/tsom);
//      } else {
//        del_sois.soma[il]+= dcaddfrac*d2mcarbon*fsoma;
//        del_sois.sompr[il]+= dcaddfrac*d2mcarbon*fsompr;
//        del_sois.somcr[il]+= dcaddfrac*d2mcarbon*fsomcr;
//      }

//      del_sois.soma[il]+= dcaddfrac*d2mcarbon*fsoma;
//      del_sois.sompr[il]+= dcaddfrac*d2mcarbon*fsompr;
//      del_sois.somcr[il]+= dcaddfrac*d2mcarbon*fsomcr;
//
//      if (this->nfeed == 1) {
//        del_orgn[il] = d2morgn * dcaddfrac;
//      }


      if (mlleft<=0.0) {
        break;
      }

      del_sois.sompr[il] += dcaddfrac * d2m_sompr;
      del_sois.somcr[il] += dcaddfrac * d2m_somcr;
      del_sois.soma[il] += dcaddfrac * d2m_soma;
      del_sois.rawc[il] += dcaddfrac * d2m_rawc;

      if (this->nfeed == 1) {
        del_orgn[il]+=d2m_orgn * dcaddfrac;
      }
    } // end soil type 3
  }

  /////////////// Nitrogen pools in soil ///////////////////////////////////
  if (this->nfeed == 1) {
    for(int il = 0; il<cd->m_soil.numsl; il++) {
      // organic N pools
      //del_orgn[il] is from above SOM C mixing and moving
      del_sois.orgn[il] = ltrfln[il] - del_soi2soi.netnmin[il] + del_orgn[il];

      if (il==0) { //put the deposited orgn (here, mainly fire emitted
                   //  or budget estimation) into the first soil layer
        del_sois.orgn[il] += bd->m_a2soi.orgninput;
      }

//      double dondrain = 0.0; // dissolved organic N drainage??
//
//      if (totdzliq > 0.01) {
//        if((cd->m_soil.z[il]+cd->m_soil.dz[il]) <= ed->m_sois.draindepth) { //note: z is at the top of a layer
//          dondrain = del_soi2l.orgnlost
//                     * (ed->m_sois.liq[il]/totdzliq);
//        } else {
//          if (cd->m_soil.z[il]<ed->m_sois.draindepth) { // note: z is at the top of a layer
//            double fdz = (ed->m_sois.draindepth - cd->m_soil.z[il]) / cd->m_soil.dz[il];
//            dondrain = del_soi2l.orgnlost * (ed->m_sois.liq[il]/totdzliq) * fdz;
//          }
//        }
//      }
//
//      del_sois.orgn[il] -= dondrain; // <==== When orgn ends up negative, the
//                                     // Integrator has a hard time converging!
//
//      // If del_sosi.orgn is a "pool" variable and not a "change in pool"
//      // variable, then it might be appropriate to force the values to zero:
//      // with something like this:
//      //if (del_sois.orgn[il] < 0) { del_sois.orgn[il] = 0.0; }

      // Inorganic N pools
      double ninput = 0.;

      if (il == 0) {
        ninput = bd->m_a2soi.avlninput;
      }

      //Note: the internal N transport not estimated, but assuming that all
      //        N leaching loss are from all above-drainage zone upon liq
      //         water fraction
      //  This is not good for daily N process, but shall be reasonble
      //    for longer intervals, e.g. monthly
      double ndrain = 0.;

      if (totdzliq>0.01) {
        if((cd->m_soil.z[il]+cd->m_soil.dz[il]) <= ed->m_sois.draindepth) { //note: z is at the top of a layer
          ndrain = del_soi2l.avlnlost
                   *(ed->m_sois.liq[il]/totdzliq*ed->m_soi2l.qdrain);
        } else {
          if (cd->m_soil.z[il]<ed->m_sois.draindepth) { // note: z is at the top of a layer
            double fdz = (ed->m_sois.draindepth - cd->m_soil.z[il])
                         /cd->m_soil.dz[il];
            ndrain = del_soi2l.avlnlost
                     *(ed->m_sois.liq[il]/totdzliq*ed->m_soi2l.qdrain)*fdz;
          }
        }
      }

      if(bd->m_v2soi.rtlfalfrac[il] > 0.) {
        del_sois.avln[il] = ninput + del_soi2soi.netnmin[il]
                            - ndrain - rtnextract[il];
      } else {
        del_sois.avln[il] = 0;
        del_soi2soi.netnmin[il] = 0.0;
      }
    } // end of soil layer loop

    // wood debris
    if (tmp_sois.wdebrisc > 0.) {
      del_sois.wdebrisn = d2wdebrisn;
      del_sois.wdebrisn -=del_soi2a.rhwdeb*tmp_sois.wdebrisn/tmp_sois.wdebrisc;
    }
  } // end of 'if (this->nfeed == 1)'
};

double Soil_Bgc::getRhmoist(const double &vsm, const double &moistmin,
                            const double &moistmax, const double &moistopt) {
  double rhmoist;
  //set moistlim always 1
  rhmoist = (vsm - moistmin) * (vsm - moistmax);
  rhmoist /= rhmoist - (vsm-moistopt)*(vsm-moistopt);

  if ( rhmoist < 0.0 ) {
    rhmoist = 0.0;
  }

  return rhmoist;
};

double Soil_Bgc::getRhq10(const double & tsoil) {
  double rhq10;
  rhq10 =  pow( (double)bgcpar.rhq10, tsoil/10.0);
  return rhq10;
};

double Soil_Bgc::getQ10(const double & q10_param, const double & tsoil) {
  double Q10;
  Q10 = pow(q10_param, tsoil/10.0);
  return Q10;
};

double Soil_Bgc::getNimmob(const double & soilh2o, const double & soilorgc,
                           const double & soilorgn, const double & availn,
                           const double & ksoil, const double kn2) {
  double nimmob     = 0.0;
  double tempnimmob = 0.0;
  double tempkn2    = kn2;

  //what if put && availn>0 here
  if(soilorgc>0.0 && soilorgn>0.0 && soilh2o>0 && availn>0) {
    nimmob = (availn * ksoil) / soilh2o;
    tempnimmob = nimmob;
    nimmob /= (tempkn2 + nimmob);
  }

  return nimmob;
};

double Soil_Bgc::getNetmin(const double & nimmob, const double & soilorgc,
                           const double & soilorgn, const double & rh,
                           const double & tcnsoil,
                           const double & decay, const double & nup, 
			   const double & soilts) {
  double nmin = 0.0;
  if ( soilts > 0.0 ) {

    if ( soilorgc > 0.0 && soilorgn > 0.0 ) {
      nmin   = ((soilorgn / soilorgc) - (nup * nimmob * decay)) * rh;

      if ( nmin >= 0.0 ) {
        nmin *= (soilorgn/soilorgc) * tcnsoil;
      } else {
        nmin *= (soilorgc/soilorgn) / tcnsoil;
      }
    }
  }
  return nmin;
};

void Soil_Bgc::updateKdyrly4all() {
  double kdrawc  = calpar.kdcrawc;
  double kdsoma  = calpar.kdcsoma;
  double kdsompr = calpar.kdcsompr;
  double kdsomcr = calpar.kdcsomcr;

  for(int il=0; il<cd->m_soil.numsl; il++) {
    //adjust SOM component respiration rate (kdc) due to 
    //  litterfall C/N ratio changing
    if (this->nfeed == 1) {
      double ltrfalcn = 0.;
      deque <double> ltrfcnque = bd->prvltrfcnque[il];
      int numrec = ltrfcnque.size();

      for (int i=0; i<numrec; i++) {
        ltrfalcn += ltrfcnque[i]/numrec;
      }

      if (ltrfalcn > 0.0) {
        kdrawc  = getKdyrly(ltrfalcn, bgcpar.lcclnc, calpar.kdcrawc);
        kdsoma  = getKdyrly(ltrfalcn, bgcpar.lcclnc, calpar.kdcsoma);
        kdsompr = getKdyrly(ltrfalcn, bgcpar.lcclnc, calpar.kdcsompr);
        kdsomcr = getKdyrly(ltrfalcn, bgcpar.lcclnc, calpar.kdcsomcr);
      } else {
        kdrawc  = calpar.kdcrawc;
        kdsoma  = calpar.kdcsoma;
        kdsompr = calpar.kdcsompr;
        kdsomcr = calpar.kdcsomcr;
      }
    }

    bgcpar.kdrawc[il]  = kdrawc;
    bgcpar.kdsoma[il]  = kdsoma;
    bgcpar.kdsompr[il] = kdsompr;
    bgcpar.kdsomcr[il] = kdsomcr;

    if (cd->m_soil.type[il] == 0) { //moss
      bgcpar.kdrawc_ch4[il] = 0.0;
      bgcpar.kdsoma_ch4[il] = 0.0;
      bgcpar.kdsompr_ch4[il] = 0.0;
      bgcpar.kdsomcr_ch4[il] = 0.0;
    }
    else{
      bgcpar.kdrawc_ch4[il] = calpar.kdcrawc_ch4;
      bgcpar.kdsoma_ch4[il] = calpar.kdcsoma_ch4;
      bgcpar.kdsompr_ch4[il] = calpar.kdcsompr_ch4;
      bgcpar.kdsomcr_ch4[il] = calpar.kdcsomcr_ch4;
    }

  }
};

double Soil_Bgc::getKdyrly(double & yrltrcn, const double lcclnc,
                           const double & kdc) {
  double kd = kdc;
  kd = kdc * pow( (yrltrcn),-0.784 ) / pow( lcclnc,-0.784 );
  return kd;
};

double Soil_Bgc::getKnsoilmoist(const double & vsm) {
  double ksoil = 0.;

  if (vsm > 0.) {
    ksoil = pow(vsm, 3.0);
  }

  return ksoil;
};

void Soil_Bgc::setGround(Ground* groundp) {
  ground = groundp;
};

void Soil_Bgc::setCohortLookup(CohortLookup* chtlup) {
  chtlu = chtlup;
};

void Soil_Bgc::setCohortData(CohortData* cdp) {
  cd = cdp;
};

void Soil_Bgc::setEnvData(EnvData* edp) {
  ed = edp;
};

void Soil_Bgc::setBgcData(BgcData* bdp) {
  bd = bdp;
};

void Soil_Bgc::setFirData(FirData* fdp) {
  fd = fdp;
};

void Soil_Bgc::set_nfeed(int value) {
  BOOST_LOG_SEV(glg, info) << "Setting Soil_Bgc.nfeed to " << value;
  this->nfeed = value;
}

int Soil_Bgc::get_nfeed() {
  return this->nfeed;
}

void Soil_Bgc::set_avlnflg(int value) {
  BOOST_LOG_SEV(glg, info) << "Setting Soil_Bgc.avlnflg to " << value;
  this->avlnflg = value;
}

int Soil_Bgc::get_avlnflg() {
  return this->avlnflg;
}

void Soil_Bgc::set_baseline(int value) {
  BOOST_LOG_SEV(glg, info) << "Setting Soil_Bgc.baseline to " << value;
  this->baseline = value;
}

int Soil_Bgc::get_baseline() {
  return this->baseline;
}