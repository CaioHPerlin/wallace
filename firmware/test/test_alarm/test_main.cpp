#include <unity.h>

#include "AlarmState.h"

void setUp() {}
void tearDown() {}

void normalAlertLastsOneSecond() {
  AlarmState alarm;
  TEST_ASSERT_TRUE(alarm.update(100, false, 0, false, true));
  TEST_ASSERT_TRUE(alarm.normalAlert(1099));
  TEST_ASSERT_FALSE(alarm.normalAlert(1100));
  TEST_ASSERT_FALSE(alarm.active());
}

void continuousAlarmPulsesAndLatchesUntilRearmed() {
  AlarmState alarm;
  TEST_ASSERT_FALSE(alarm.update(0, true, 1, true, false));
  TEST_ASSERT_FALSE(alarm.update(50, true, 1, true, false));
  TEST_ASSERT_TRUE(alarm.update(200, true, 1, false, true));
  TEST_ASSERT_TRUE(alarm.buzzerPulse(399));
  TEST_ASSERT_FALSE(alarm.buzzerPulse(400));
  TEST_ASSERT_TRUE(alarm.buzzerPulse(600));
  TEST_ASSERT_FALSE(alarm.update(700, true, 1, true, false));
  TEST_ASSERT_TRUE(alarm.active());
  TEST_ASSERT_FALSE(alarm.update(800, true, 2, false, true));
  TEST_ASSERT_FALSE(alarm.active());
  TEST_ASSERT_FALSE(alarm.buzzerPulse(800));
  TEST_ASSERT_FALSE(alarm.update(900, true, 2, false, false));
  TEST_ASSERT_FALSE(alarm.update(1000, true, 2, true, false));
  TEST_ASSERT_FALSE(alarm.update(1050, true, 2, true, false));
  TEST_ASSERT_TRUE(alarm.update(1200, true, 2, false, true));
  TEST_ASSERT_TRUE(alarm.active());
  TEST_ASSERT_FALSE(alarm.update(1300, false, 3, false, false));
  TEST_ASSERT_FALSE(alarm.active());
  TEST_ASSERT_FALSE(alarm.normalAlert(1300));
}

void bootInContinuousModeRequiresClearBeam() {
  AlarmState alarm;
  TEST_ASSERT_FALSE(alarm.update(0, true, 7, false, false));
  TEST_ASSERT_FALSE(alarm.update(50, true, 7, false, true));
  TEST_ASSERT_FALSE(alarm.active());
  TEST_ASSERT_FALSE(alarm.update(100, true, 7, true, false));
  TEST_ASSERT_FALSE(alarm.update(150, true, 7, true, false));
  TEST_ASSERT_TRUE(alarm.update(300, true, 7, false, true));
}

void reportsResumeWithoutReplayingOfflineIntervals() {
  AlarmReports reports;
  TEST_ASSERT_FALSE(reports.due(0, true, 1));
  TEST_ASSERT_FALSE(reports.due(4999, true, 1));
  TEST_ASSERT_TRUE(reports.due(5000, true, 1));
  TEST_ASSERT_FALSE(reports.due(5001, true, 1));
  reports.reset();
  TEST_ASSERT_FALSE(reports.due(30000, true, 1));
  TEST_ASSERT_TRUE(reports.due(35000, true, 1));
  TEST_ASSERT_FALSE(reports.due(37000, false, 2));
  TEST_ASSERT_FALSE(reports.due(38000, true, 2));
  TEST_ASSERT_TRUE(reports.due(43000, true, 2));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(normalAlertLastsOneSecond);
  RUN_TEST(continuousAlarmPulsesAndLatchesUntilRearmed);
  RUN_TEST(bootInContinuousModeRequiresClearBeam);
  RUN_TEST(reportsResumeWithoutReplayingOfflineIntervals);
  return UNITY_END();
}
