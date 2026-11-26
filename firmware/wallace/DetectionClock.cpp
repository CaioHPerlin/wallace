#include "DetectionClock.h"

#include <stdio.h>
#include <string.h>

namespace {
bool leapYear(int year) {
  return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}

int leapYearsThrough(int year) {
  return year / 4 - year / 100 + year / 400;
}
}  // namespace

void DetectionClock::synchronize(int64_t unixMs, int64_t monotonicMs) {
  unixOffsetMs_ = unixMs - monotonicMs;
  ready_ = true;
}

int64_t DetectionClock::timestampAt(int64_t monotonicMs) const {
  return ready_ ? (unixOffsetMs_ + monotonicMs) / 1000 : 0;
}

int64_t parseHttpDate(const char* value) {
  const char* const months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                               "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  const int monthLengths[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  char monthName[4] = {};
  int day, year, hour, minute, second;
  int consumed = 0;
  if (strlen(value) != 29 ||
      sscanf(value, "%*3[A-Za-z], %2d %3[A-Za-z] %4d %2d:%2d:%2d GMT%n",
             &day, monthName, &year, &hour, &minute, &second, &consumed) != 6 ||
      consumed != 29 || year < 1970 || hour < 0 || hour > 23 || minute < 0 ||
      minute > 59 || second < 0 || second > 59) {
    return 0;
  }

  int64_t days = 365LL * (year - 1970) + leapYearsThrough(year - 1) -
                 leapYearsThrough(1969);
  for (unsigned month = 0; month < sizeof(monthLengths) / sizeof(monthLengths[0]); ++month) {
    const int length = monthLengths[month] + (month == 1 && leapYear(year));
    if (strcmp(monthName, months[month]) == 0) {
      if (day < 1 || day > length) {
        return 0;
      }
      days += day - 1;
      return ((days * 24 + hour) * 60 + minute) * 60 + second;
    }
    days += length;
  }
  return 0;
}
