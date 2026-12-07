#include <unity.h>

#include "DetectionClock.h"
#include "DetectionInput.h"
#include "HardwareConfig.h"

void setUp() {}
void tearDown() {}

void activeLowRequiresStableSignal() {
  DetectionInput sensor(false);
  TEST_ASSERT_FALSE(sensor.update(true, 0));
  TEST_ASSERT_FALSE(sensor.update(false, 10));
  TEST_ASSERT_FALSE(sensor.update(true, 40));
  TEST_ASSERT_FALSE(sensor.update(false, 60));
  TEST_ASSERT_FALSE(sensor.update(false, 109));
  TEST_ASSERT_FALSE(sensor.active());
  TEST_ASSERT_TRUE(sensor.update(false, 110));
  TEST_ASSERT_TRUE(sensor.active());
}

void heldObstacleReportsOnceAndStableClearRearms() {
  DetectionInput sensor(false);
  TEST_ASSERT_FALSE(sensor.update(false, 0));
  TEST_ASSERT_TRUE(sensor.update(false, 50));
  TEST_ASSERT_FALSE(sensor.update(false, 1500));
  TEST_ASSERT_FALSE(sensor.update(true, 1600));
  TEST_ASSERT_FALSE(sensor.update(false, 1649));
  TEST_ASSERT_TRUE(sensor.active());
  TEST_ASSERT_FALSE(sensor.update(true, 1700));
  TEST_ASSERT_FALSE(sensor.update(true, 1750));
  TEST_ASSERT_FALSE(sensor.active());
  TEST_ASSERT_FALSE(sensor.update(false, 1800));
  TEST_ASSERT_TRUE(sensor.update(false, 1850));
}

void activeHighCanBeConfigured() {
  DetectionInput sensor(true);
  TEST_ASSERT_FALSE(sensor.update(false, 0));
  TEST_ASSERT_FALSE(sensor.update(true, 20));
  TEST_ASSERT_TRUE(sensor.update(true, 70));
}

void activeLowSensorDetectsAndRearms() {
  DetectionInput sensor(false);
  TEST_ASSERT_FALSE(sensor.update(true, 0));
  TEST_ASSERT_FALSE(sensor.update(true, 500));
  TEST_ASSERT_FALSE(sensor.update(false, 1000));
  TEST_ASSERT_TRUE(sensor.update(false, 1050));
  TEST_ASSERT_FALSE(sensor.update(false, 3000));
  TEST_ASSERT_FALSE(sensor.update(true, 3100));
  TEST_ASSERT_FALSE(sensor.update(true, 3150));
  TEST_ASSERT_FALSE(sensor.active());
  TEST_ASSERT_FALSE(sensor.update(false, 3200));
  TEST_ASSERT_TRUE(sensor.update(false, 3250));
}

void warmupTracksStateWithoutReporting() {
  DetectionInput sensor(true, {1000, 50, 50, 0});
  TEST_ASSERT_FALSE(sensor.update(true, 0));
  TEST_ASSERT_FALSE(sensor.update(true, 50));
  TEST_ASSERT_TRUE(sensor.active());
  TEST_ASSERT_FALSE(sensor.update(true, 1500));
  TEST_ASSERT_FALSE(sensor.update(false, 1600));
  TEST_ASSERT_FALSE(sensor.update(false, 1650));
  TEST_ASSERT_FALSE(sensor.update(true, 1700));
  TEST_ASSERT_TRUE(sensor.update(true, 1750));
}

void dashboardTimingAndSkipApplyImmediately() {
  DetectionInput sensor(true, {60000, 400, 50, 3000});
  sensor.setFilter({10000, 100, 50, 0});
  TEST_ASSERT_TRUE(sensor.warmingUp(9999));
  TEST_ASSERT_FALSE(sensor.warmingUp(10000));
  sensor.setFilter({60000, 100, 50, 0});
  TEST_ASSERT_TRUE(sensor.warmingUp(20000));
  sensor.armAfter(20000, 0);
  TEST_ASSERT_FALSE(sensor.warmingUp(20000));
  TEST_ASSERT_EQUAL_INT64(0, sensor.warmupRemainingMs(20000));
  TEST_ASSERT_FALSE(sensor.update(true, 20000));
  TEST_ASSERT_TRUE(sensor.update(true, 20100));
}

void armAfterDelayIgnoresMotionUntilTheCountdownEnds() {
  DetectionInput sensor(true, {0, 100, 50, 0});
  sensor.armAfter(1000, 15000);
  TEST_ASSERT_EQUAL_INT64(15000, sensor.warmupRemainingMs(1000));
  TEST_ASSERT_FALSE(sensor.update(true, 2000));
  TEST_ASSERT_FALSE(sensor.update(true, 2100));
  TEST_ASSERT_FALSE(sensor.update(false, 15000));
  TEST_ASSERT_FALSE(sensor.update(false, 15050));
  TEST_ASSERT_FALSE(sensor.warmingUp(16000));
  TEST_ASSERT_FALSE(sensor.update(true, 16000));
  TEST_ASSERT_TRUE(sensor.update(true, 16100));
}

void warmupRemainingCountsDown() {
  DetectionInput sensor(true, {60000, 400, 50, 3000});
  TEST_ASSERT_EQUAL_INT64(60000, sensor.warmupRemainingMs(0));
  TEST_ASSERT_EQUAL_INT64(1, sensor.warmupRemainingMs(59999));
  TEST_ASSERT_EQUAL_INT64(0, sensor.warmupRemainingMs(60000));
  DetectionInput ir(false);
  TEST_ASSERT_EQUAL_INT64(0, ir.warmupRemainingMs(0));
}

void minimumActiveTimeRejectsSpikes() {
  DetectionInput sensor(true, {0, 400, 50, 0});
  TEST_ASSERT_FALSE(sensor.update(true, 0));
  TEST_ASSERT_FALSE(sensor.update(true, 399));
  TEST_ASSERT_FALSE(sensor.update(false, 399));
  TEST_ASSERT_FALSE(sensor.active());
  TEST_ASSERT_FALSE(sensor.update(true, 1000));
  TEST_ASSERT_FALSE(sensor.update(true, 1399));
  TEST_ASSERT_TRUE(sensor.update(true, 1400));
}

void cooldownDropsRepeatedActivations() {
  DetectionInput sensor(true, {0, 50, 50, 3000});
  TEST_ASSERT_FALSE(sensor.update(true, 0));
  TEST_ASSERT_TRUE(sensor.update(true, 50));
  TEST_ASSERT_FALSE(sensor.update(false, 500));
  TEST_ASSERT_FALSE(sensor.update(false, 550));
  TEST_ASSERT_FALSE(sensor.update(true, 1000));
  TEST_ASSERT_FALSE(sensor.update(true, 1050));
  TEST_ASSERT_TRUE(sensor.active());
  TEST_ASSERT_FALSE(sensor.update(false, 3000));
  TEST_ASSERT_FALSE(sensor.update(false, 3050));
  TEST_ASSERT_FALSE(sensor.update(true, 3100));
  TEST_ASSERT_TRUE(sensor.update(true, 3150));
}

void synchronizationRecoversEarlierDetectionTime() {
  DetectionClock clock;
  constexpr int64_t detectionMs = 650;
  TEST_ASSERT_FALSE(clock.ready());
  TEST_ASSERT_EQUAL_INT64(0, clock.timestampAt(detectionMs));

  clock.synchronize(1732300000375LL, 2500);
  TEST_ASSERT_TRUE(clock.ready());
  TEST_ASSERT_EQUAL_INT64(1732299998LL, clock.timestampAt(detectionMs));
  TEST_ASSERT_EQUAL_INT64(1732300000LL, clock.timestampAt(2500));
  TEST_ASSERT_EQUAL_INT64(1732300001LL, clock.timestampAt(3125));
}

void parsesUtcHttpDateAcrossLeapDays() {
  TEST_ASSERT_EQUAL_INT64(1732300000LL, parseHttpDate("Fri, 22 Nov 2024 18:26:40 GMT"));
  TEST_ASSERT_EQUAL_INT64(1709251199LL, parseHttpDate("Thu, 29 Feb 2024 23:59:59 GMT"));
  TEST_ASSERT_EQUAL_INT64(0, parseHttpDate("Mon, 29 Feb 2100 00:00:00 GMT"));
  TEST_ASSERT_EQUAL_INT64(0, parseHttpDate("Fri, 22 Nov 2024 18:26:40 PST"));
  TEST_ASSERT_EQUAL_INT64(0, parseHttpDate(""));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(activeLowRequiresStableSignal);
  RUN_TEST(heldObstacleReportsOnceAndStableClearRearms);
  RUN_TEST(activeHighCanBeConfigured);
  RUN_TEST(activeLowSensorDetectsAndRearms);
  RUN_TEST(warmupTracksStateWithoutReporting);
  RUN_TEST(warmupRemainingCountsDown);
  RUN_TEST(dashboardTimingAndSkipApplyImmediately);
  RUN_TEST(armAfterDelayIgnoresMotionUntilTheCountdownEnds);
  RUN_TEST(minimumActiveTimeRejectsSpikes);
  RUN_TEST(cooldownDropsRepeatedActivations);
  RUN_TEST(synchronizationRecoversEarlierDetectionTime);
  RUN_TEST(parsesUtcHttpDateAcrossLeapDays);
  return UNITY_END();
}
