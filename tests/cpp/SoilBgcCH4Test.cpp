/**
 * @file
 * Characterize the existing CH4 calculation before changing its equations.
 * Baseline tests deliberately measure discrepancies. Replace their expectations
 * with physical invariants as each process is corrected.
 */
#include <gtest/gtest.h>
#include "Soil_Bgc.h"
#include "timeconst.h"
#include "SoilLayer.h"
#include "ParentLayer.h"

namespace {

/** One moss layer, two soil layers and bedrock. Only the two soil layers
 * participate in CH4 reactions. No vegetation class or input files are used.
 */
class SoilCH4 : public testing::Test {
 protected:
  Soil_Bgc soil;
  CohortData cohort;
  CohortLookup lookup;
  EnvData env;
  BgcData bgc;
  Ground ground;
  SoilLayer moss, top, bottom;
  ParentLayer rock{1.0};

  /** Start with dry, warm soil and all biological rates switched off. */
  void SetUp() override {
    soil.setGround(&ground);
    soil.setCohortData(&cohort);
    soil.setCohortLookup(&lookup);
    soil.setEnvData(&env);
    soil.setBgcData(&bgc);
    ground.fstsoill = ground.fstmossl = &moss;
    ground.fstshlwl = &top;
    ground.lstsoill = &bottom;
    moss.isMoss = true;
    moss.tem = 10;
    moss.nextl = &top;
    top.prevl = &moss;
    top.nextl = &bottom;
    bottom.prevl = &top;
    bottom.nextl = &rock;
    rock.prevl = &bottom;
    rock.ch4 = 0;
    top.z = 0.05;
    top.dz = 0.1;
    bottom.z = top.z + top.dz;
    bottom.dz = 0.2;
    env.atmospheric_ch4 = 0;
    env.d_sois.watertab = 1;
    env.m_soid.rtdpthawpct = 1;
    cohort.m_soil.numsl = 3;
    cohort.m_soil.type[0] = 0;
    for (int p = 0; p < NUM_PFT; ++p) {
      cohort.m_vegd.ffoliage[p] = lookup.transport_capacity[p] = 1;
    }
    for (int i : {1, 2}) {
      SoilLayer& layer = i == 1 ? top : bottom;
      layer.tem = 10;
      layer.poro = 0.5;
      layer.ch4 = layer.liq = layer.ice = 0;
      cohort.m_soil.type[i] = 1;
      for (int p = 0; p < NUM_PFT; ++p) {
        cohort.m_soil.frootfrac[i][p] = 0;
      }
      soil.tmp_sois.rawc[i] = soil.tmp_sois.soma[i] = 0;
      soil.tmp_sois.sompr[i] = soil.tmp_sois.somcr[i] = 0;
      bgc.d_soi2soi.ch4_rawc[i] = bgc.d_soi2soi.ch4_soma[i] = 0;
      bgc.d_soi2soi.ch4_sompr[i] = bgc.d_soi2soi.ch4_somcr[i] = 0;
    }
    auto& rates = soil.calpar;
    rates.kdcrawc = rates.kdcsoma = rates.kdcsompr = rates.kdcsomcr = 0;
    rates.kdcrawc_ch4 = rates.kdcsoma_ch4 = 0;
    rates.kdcsompr_ch4 = rates.kdcsomcr_ch4 = 0;
    rates.ch4_transport_rate = rates.ch4_ebul_rate = 0;
    rates.oxidkm_ch4 = 3;
    rates.oxidVmax_ch4 = 0;
    rates.prodq10_ch4 = rates.oxidq10_ch4 = 2;
    rates.prodTref_ch4 = rates.oxidTref_ch4 = 10;
  }

  /** Carbon in g C per square metre, excluding numerical boundaries. */
  double stock() const {
    return 0.012 * (top.dz * top.ch4 + bottom.dz * bottom.ch4);
  }
};

/** A pass in this group confirms that a known defect still occurs. */
using SoilCH4Characterization = SoilCH4;

TEST_F(SoilCH4, ZeroCH4WithPositiveKmRemainsFinite) {
  soil.calpar.oxidVmax_ch4 = 50;
  soil.CH4Flux(0, 0);
  EXPECT_DOUBLE_EQ(0, stock());
  EXPECT_DOUBLE_EQ(0, bgc.d_soi2a.ch4efflux);
  EXPECT_DOUBLE_EQ(0, bgc.d_soi2a.ch4_oxid[1]);
}

TEST_F(SoilCH4Characterization, BaselineGradientDoesNotRedistributeCarbon) {
  bottom.ch4 = 10;
  soil.CH4Flux(0, 0);
  EXPECT_DOUBLE_EQ(10, bottom.ch4);
  EXPECT_DOUBLE_EQ(0, top.ch4);
  EXPECT_DOUBLE_EQ(0, bgc.d_soi2a.ch4effdiff);
  EXPECT_DOUBLE_EQ(stock(), bgc.daily_ch4_pool[0][1] + bgc.daily_ch4_pool[0][2]);
}

TEST_F(SoilCH4Characterization, BaselineReportsEscapeWithoutStockLoss) {
  top.ch4 = 10;
  const double initial = stock();
  soil.CH4Flux(0, 0);
  EXPECT_GT(bgc.d_soi2a.ch4effdiff, 0);
  EXPECT_DOUBLE_EQ(initial, stock());
}

TEST_F(SoilCH4Characterization, BaselineReportsUptakeWithoutStockGain) {
  env.atmospheric_ch4 = 1900;
  soil.CH4Flux(0, 0);
  EXPECT_LT(bgc.d_soi2a.ch4effdiff, 0);
  EXPECT_DOUBLE_EQ(0, stock());
}

TEST_F(SoilCH4Characterization, BaselineProductionAndExtractionDifferByHoursPerDay) {
  env.d_sois.watertab = 0;
  soil.tmp_sois.rawc[2] = 1;
  soil.calpar.kdcrawc_ch4 = 0.001;
  soil.CH4Flux(0, 0);
  EXPECT_NEAR(0.001, stock(), 1e-14);
  EXPECT_NEAR(HR_IN_DAY * stock(), bgc.d_soi2soi.ch4_rawc[2], 1e-14);
}

TEST_F(SoilCH4Characterization, BaselineCanReuseAllSubstrateEveryHour) {
  env.d_sois.watertab = 0;
  soil.tmp_sois.rawc[2] = 1;
  soil.calpar.kdcrawc_ch4 = 2;
  soil.CH4Flux(0, 0);
  EXPECT_NEAR(2, stock(), 1e-12);
  EXPECT_DOUBLE_EQ(HR_IN_DAY, bgc.d_soi2soi.ch4_rawc[2]);
}

TEST_F(SoilCH4Characterization, BaselineSubzeroResponseUsesPositiveReferenceTemperature) {
  env.d_sois.watertab = 0;
  bottom.tem = -1;
  soil.tmp_sois.rawc[2] = 1;
  soil.calpar.kdcrawc_ch4 = 0.001;
  soil.CH4Flux(0, 0);
  EXPECT_NEAR(0.001 * 0.25 * 2, stock(), 1e-14);
}

TEST_F(SoilCH4Characterization, BaselinePlantOutputRetainsOnlyLastStep) {
  top.ch4 = 10;
  cohort.m_soil.frootfrac[1][0] = 1;
  soil.calpar.ch4_transport_rate = 0.1;
  const double initial = stock();
  soil.CH4Flux(0, 0);
  const double emitted = bgc.daily_total_plant_ch4[0];
  EXPECT_GT(bgc.d_soi2a.ch4_transport[1][0], 0);
  EXPECT_LT(bgc.d_soi2a.ch4_transport[1][0], emitted / HR_IN_DAY);
  /** Half of the transported CH4 is oxidized around the roots. */
  EXPECT_NEAR(emitted, bgc.d_soi2a.ch4_oxid[1], 1e-12);
  EXPECT_NEAR(initial - stock(), 2 * emitted / HR_IN_DAY, 1e-12);
}

TEST_F(SoilCH4Characterization, BaselineWarmOxidationOverdrawsSmallPool) {
  bottom.ch4 = 0.1;
  bottom.tem = 15;
  soil.calpar.oxidTref_ch4 = 2;
  soil.calpar.oxidq10_ch4 = 1.90863;
  soil.calpar.oxidVmax_ch4 = 50;
  const double initial = stock();
  soil.CH4Flux(0, 0);
  ASSERT_TRUE(std::isfinite(bottom.ch4));
  EXPECT_LT(bottom.ch4, 0);
  EXPECT_GT(bgc.d_soi2a.ch4_oxid[2] / HR_IN_DAY, initial);
}

TEST_F(SoilCH4Characterization, BaselineThinDryLayerShortensOxidationDay) {
  top.dz = 0.01;
  bottom.z = top.z + top.dz;
  bottom.ch4 = 10;
  soil.calpar.oxidVmax_ch4 = 1;
  const double initial = stock();
  soil.CH4Flux(0, 0);
  EXPECT_GT(initial - stock(), 0);
  EXPECT_LT(initial - stock(), bgc.d_soi2a.ch4_oxid[2] / HR_IN_DAY);
}

TEST_F(SoilCH4Characterization, BaselineBubbleTransferLosesCarbonAcrossUnequalLayers) {
  env.d_sois.watertab = 0.1;
  bottom.ch4 = 1000;
  top.tem = -1;
  soil.calpar.ch4_ebul_rate = 0.01;
  const double initial = stock();
  soil.CH4Flux(0, 0);
  const double bubbles = bgc.d_soi2soi.ch4_ebul[2];
  const double escaped = bgc.d_soi2a.ch4efflux_ebul;
  ASSERT_GT(bubbles, escaped);
  ASSERT_GT(escaped, 0);
  EXPECT_DOUBLE_EQ(0, bgc.d_soi2soi.ch4_ebul[1]);
  /** The receiving layer is half as thick and receives half the carbon.
   * The reaction update also subtracts the escaped portion a second time.
   */
  EXPECT_NEAR((bubbles - escaped) / 2, 0.012 * top.dz * top.ch4, 1e-12);
  EXPECT_NEAR((bubbles - escaped) / 2 + escaped / HR_IN_DAY,
              initial - stock() - escaped, 1e-12);
}

TEST_F(SoilCH4Characterization, BaselineNearSingularityAmplifiesOverdraw) {
  /** Synthetic stress test. The first step takes 1 to -1.02083, just
   * beyond -Km. The second step then requests over 190 times the
   * original CH4 stock. No negative input concentration is needed.
   */
  bottom.ch4 = 1;
  soil.calpar.oxidkm_ch4 = 1;
  soil.calpar.oxidVmax_ch4 = 97;
  soil.CH4Flux(0, 0);
  ASSERT_TRUE(std::isfinite(bottom.ch4));
  EXPECT_LT(bottom.ch4, -190);
}

TEST_F(SoilCH4, ReducedOxidationLeavesPositiveCH4) {
  bottom.ch4 = 0.1;
  bottom.tem = 15;
  soil.calpar.oxidTref_ch4 = 2;
  soil.calpar.oxidq10_ch4 = 1.90863;
  soil.calpar.oxidVmax_ch4 = 5;
  soil.CH4Flux(0, 0);
  EXPECT_GT(bottom.ch4, 0);
  EXPECT_LT(bottom.ch4, 0.1);
}

TEST_F(SoilCH4Characterization, BaselineFrozenSurfaceRecordsBubblesWithoutMovingThem) {
  env.d_sois.watertab = 0.1;
  moss.tem = -1;
  bottom.ch4 = 1000;
  soil.calpar.ch4_ebul_rate = 0.01;
  soil.CH4Flux(0, 0);
  EXPECT_GT(bgc.d_soi2soi.ch4_ebul[2], 0);
  EXPECT_DOUBLE_EQ(0, bgc.d_soi2a.ch4efflux_ebul);
  EXPECT_DOUBLE_EQ(1000, bottom.ch4);
  EXPECT_DOUBLE_EQ(0, top.ch4);
}

TEST_F(SoilCH4, ProductionStopsBelowColdCutoff) {
  env.d_sois.watertab = 0;
  bottom.tem = -2.1;
  soil.tmp_sois.rawc[2] = 1;
  soil.calpar.kdcrawc_ch4 = 0.001;
  soil.CH4Flux(0, 0);
  EXPECT_DOUBLE_EQ(0, stock());
  EXPECT_DOUBLE_EQ(0, bgc.d_soi2soi.ch4_rawc[2]);
}

}  // namespace
