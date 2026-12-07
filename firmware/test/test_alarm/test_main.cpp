#include <unity.h>

#include "AlarmState.h"
#include "SoundPreset.h"

void setUp() {}
void tearDown() {}

void testAlertLastsThreeSeconds() {
  AlarmState alarm;
  TEST_ASSERT_TRUE(alarm.update(100, false, 0, false, true));
  TEST_ASSERT_TRUE(alarm.normalAlert(3099));
  TEST_ASSERT_FALSE(alarm.normalAlert(3100));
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

void alertElapsedTracksTheSoundingAlert() {
  AlarmState alarm;
  TEST_ASSERT_EQUAL_INT64(-1, alarm.alertElapsed(0));
  alarm.update(100, false, 0, false, true);
  TEST_ASSERT_EQUAL_INT64(0, alarm.alertElapsed(100));
  TEST_ASSERT_EQUAL_INT64(2999, alarm.alertElapsed(3099));
  TEST_ASSERT_EQUAL_INT64(-1, alarm.alertElapsed(3100));

  AlarmState continuous;
  continuous.update(0, true, 1, true, false);
  continuous.update(50, true, 1, true, false);
  continuous.update(200, true, 1, false, true);
  TEST_ASSERT_EQUAL_INT64(5000, continuous.alertElapsed(5200));
}

void soundPresetsParseAndRepeat() {
  Sound sound = Sound::Beep;
  TEST_ASSERT_TRUE(parseSound("siren", sound));
  TEST_ASSERT_EQUAL(Sound::Siren, sound);
  TEST_ASSERT_FALSE(parseSound("unknown", sound));
  TEST_ASSERT_FALSE(parseSound("chime", sound));
  TEST_ASSERT_EQUAL(Sound::Siren, sound);
  TEST_ASSERT_EQUAL_STRING("alarm_clock", soundName(Sound::AlarmClock));

  TEST_ASSERT_EQUAL_UINT16(0, soundFrequency(Sound::Beep, -1));
  TEST_ASSERT_EQUAL_UINT16(2700, soundFrequency(Sound::Beep, 0));
  TEST_ASSERT_EQUAL_UINT16(0, soundFrequency(Sound::Beep, 200));
  TEST_ASSERT_EQUAL_UINT16(2000, soundFrequency(Sound::Siren, 0));
  TEST_ASSERT_EQUAL_UINT16(3500, soundFrequency(Sound::Siren, 500));
  TEST_ASSERT_EQUAL_UINT16(2000, soundFrequency(Sound::Siren, 1000));
  TEST_ASSERT_EQUAL_UINT16(2900, soundFrequency(Sound::AlarmClock, 420));
  TEST_ASSERT_EQUAL_UINT16(0, soundFrequency(Sound::AlarmClock, 700));
  TEST_ASSERT_EQUAL_UINT16(3136, soundFrequency(Sound::SpaceCat, 0));
  TEST_ASSERT_EQUAL_UINT16(0, soundFrequency(Sound::SpaceCat, 1999));
  TEST_ASSERT_EQUAL_UINT16(3136, soundFrequency(Sound::SpaceCat, 2000));
  TEST_ASSERT_EQUAL_UINT16(3150, soundFrequency(Sound::Classic, 0));
  TEST_ASSERT_EQUAL_UINT16(2750, soundFrequency(Sound::Classic, 40));
  TEST_ASSERT_EQUAL_UINT16(0, soundFrequency(Sound::Classic, 900));
  TEST_ASSERT_TRUE(parseSound("classic", sound));
  TEST_ASSERT_EQUAL(Sound::Classic, sound);
  TEST_ASSERT_TRUE(parseSound("space_cat", sound));
  TEST_ASSERT_EQUAL(Sound::SpaceCat, sound);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(testAlertLastsThreeSeconds);
  RUN_TEST(continuousAlarmPulsesAndLatchesUntilRearmed);
  RUN_TEST(bootInContinuousModeRequiresClearBeam);
  RUN_TEST(reportsResumeWithoutReplayingOfflineIntervals);
  RUN_TEST(alertElapsedTracksTheSoundingAlert);
  RUN_TEST(soundPresetsParseAndRepeat);
  return UNITY_END();
}
