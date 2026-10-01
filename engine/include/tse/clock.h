// GTA V's game clock (CClock), ported from GTA5_Enhanced 1.0.1158.13. Addresses and field map in
// docs/re-gta/clock-weather.md; engine/tests/clock_oracle.cpp compares every function with the original code.
#pragma once
#include <cstdint>

namespace tse::ambient {

// CClock's statics. Each field names the GTA global it mirrors.
struct Clock {
    int32_t msPerMinute = 2000;  // 0x4712860 (GET_MILLISECONDS_PER_GAME_MINUTE)
    // date 0x4712870: weekday 0 = Sunday, day 1-based, month 0-based
    int32_t weekday = 6, day = 1, month = 0, year = 2011;
    // time 0x4712880
    int32_t hour = 12, minute = 0, second = 0;
    uint32_t lastMinuteMs = 0;  // 0x4712890: game timer at the last whole game minute
    uint32_t msInMinute = 0;    // 0x4712894: game timer ms since then
    uint8_t stopped = 0;        // 0x471289c
    uint8_t paused = 0;         // 0x471289d (PAUSE_CLOCK, bit 0)
    int32_t totalSeconds = 0;   // 0x47128a0: seconds since 1900-01-00 00:00 at the last update
    float msAdvanced = 0;       // 0x47128a4: msPerMinute * game minutes since the previous update
    uint8_t timeSet = 0;        // 0x4712788: SET_CLOCK_TIME this frame (cleared by the update)
    int32_t mode = 0;           // 0x471278c: 1 holds the clock
};

// Game state the update reads.
struct ClockFrame {
    uint32_t timerMs;     // game timer 0x2e97268
    bool gamePaused;      // any of 0x2e97414..0x2e97417
    int32_t replayMode;   // 0x3e31acc (2 = replay playback)
};

void clockUpdate(Clock& c, const ClockFrame& f);                         // 0x12b9010
void clockSetTime(Clock& c, int h, int m, int s, uint32_t timerMs);     // 0x12b9830 (SET_CLOCK_TIME)
void clockAddTime(Clock& c, int h, int m, int s);                       // 0x12b98c0 (ADD_TO_CLOCK_TIME)
void clockAdvanceTo(Clock& c, int h, int m, int s, uint32_t timerMs);   // 0x12b9a30 (ADVANCE_CLOCK_TIME_TO)

// The date/time helpers the functions above use.
int clockAddHms(int32_t hms[3], int h, int m, int s);  // 0x12b7b10, returns the day carry
int clockAddMinutes(int32_t hms[3], int m);           // 0x12b7c20, returns the day carry
void clockAddDays(int32_t date[4], int days);         // 0x12b7ea0 (date = weekday, day, month, year; weekday kept)
int32_t clockWeekday(int32_t day, int32_t month, int32_t year);

}  // namespace tse::ambient
