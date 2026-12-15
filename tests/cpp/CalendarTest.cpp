/**
 * @file
 * @brief Check the model's zero-based, 365-day calendar against known dates.
 *
 * January is month 0, the first day of each month is day 0, and January 1 is
 * day-of-year 0. February always has 28 days. These tests cover valid dates
 * only: the existing inverse functions use C assertions for invalid ordinal
 * days, and those assertions may be disabled by NDEBUG. No new invalid-input
 * contract or leap-year behavior is implied.
 */
#include <gtest/gtest.h>
#include <string>

#include "TEMUtilityFunctions.h"

namespace {

/**
 * @brief Independent month lengths used to enumerate all valid dates.
 *
 * Deliberately do not use DINM or DOYINDFST from the model: a mistaken model
 * constant must not change both the calculation and its expected answer.
 */
const int kMonthLengths[] = {31, 28, 31, 30, 31, 30,
                            31, 31, 30, 31, 30, 31};

/** @brief Require independent expected answers for all three date conversions. */
TEST(CalendarTest, All365DatesMatchIndependentMonthLengths) {
  int expected_ordinal = 0;
  for (int month = 0; month < 12; ++month) {
    for (int day = 0; day < kMonthLengths[month]; ++day) {
      SCOPED_TRACE(::testing::Message()
                   << "month=" << month << ", day=" << day
                   << ", expected ordinal=" << expected_ordinal);
      EXPECT_EQ(expected_ordinal, temutil::day_of_year(month, day));
      EXPECT_EQ(month, temutil::doy2month(expected_ordinal));
      EXPECT_EQ(day, temutil::doy2dom(expected_ordinal));
      ++expected_ordinal;
    }
  }
  EXPECT_EQ(365, expected_ordinal);
}

/**
 * @brief Supplement known answers with conversion back to each original day.
 *
 * A round trip alone could pass if two methods shared the same mistake. The
 * independently expected dates above establish the answers this check supports.
 */
TEST(CalendarTest, EveryOrdinalRoundTripsThroughMonthAndDay) {
  for (int ordinal = 0; ordinal < 365; ++ordinal) {
    SCOPED_TRACE(::testing::Message() << "ordinal=" << ordinal);
    EXPECT_EQ(ordinal, temutil::day_of_year(temutil::doy2month(ordinal),
                                          temutil::doy2dom(ordinal)));
  }
}

/** @brief A named boundary date with explicit zero-based expected indices. */
struct BoundaryDate {
  const char* name;
  int month;
  int day;
  int ordinal;
};

/** @brief Give every month boundary its own readable test result. */
class CalendarBoundaryTest : public ::testing::TestWithParam<BoundaryDate> {};

/** @brief Check first/last days, including February and the end of the year. */
TEST_P(CalendarBoundaryTest, MatchesKnownDate) {
  const BoundaryDate& date = GetParam();
  EXPECT_EQ(date.ordinal, temutil::day_of_year(date.month, date.day));
  EXPECT_EQ(date.month, temutil::doy2month(date.ordinal));
  EXPECT_EQ(date.day, temutil::doy2dom(date.ordinal));
}

/**
 * @brief Explicit anchors independent of the cumulative enumeration above.
 *
 * In particular, January 1 is 0, February 1 is 31, March 1 is 59, and
 * December 31 is 364 (month 11, day 30). There is no February 29.
 */
const BoundaryDate kBoundaryDates[] = {
  {"JanuaryFirst", 0, 0, 0}, {"JanuaryLast", 0, 30, 30},
  {"FebruaryFirst", 1, 0, 31}, {"FebruaryLast", 1, 27, 58},
  {"MarchFirst", 2, 0, 59}, {"MarchLast", 2, 30, 89},
  {"AprilFirst", 3, 0, 90}, {"AprilLast", 3, 29, 119},
  {"MayFirst", 4, 0, 120}, {"MayLast", 4, 30, 150},
  {"JuneFirst", 5, 0, 151}, {"JuneLast", 5, 29, 180},
  {"JulyFirst", 6, 0, 181}, {"JulyLast", 6, 30, 211},
  {"AugustFirst", 7, 0, 212}, {"AugustLast", 7, 30, 242},
  {"SeptemberFirst", 8, 0, 243}, {"SeptemberLast", 8, 29, 272},
  {"OctoberFirst", 9, 0, 273}, {"OctoberLast", 9, 30, 303},
  {"NovemberFirst", 10, 0, 304}, {"NovemberLast", 10, 29, 333},
  {"DecemberFirst", 11, 0, 334}, {"DecemberLast", 11, 30, 364},
};

INSTANTIATE_TEST_SUITE_P(
    MonthBoundaries, CalendarBoundaryTest, ::testing::ValuesIn(kBoundaryDates),
    [](const ::testing::TestParamInfo<BoundaryDate>& info) {
      return std::string(info.param.name);
    });

}  // namespace
