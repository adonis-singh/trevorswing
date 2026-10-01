// GTA V's game clock (CClock), docs/re-gta/clock-weather.md. Not ported: the calls SET_CLOCK_TIME, ADD_TO_CLOCK_TIME
// and ADVANCE_CLOCK_TIME_TO make into other systems (0x9b8160 on 0x3f59810, the player ped's +0x900 reset 0x981750)
// and the re-keying of the obfuscated value at 0x47128b0 the update starts with.
#include "tse/clock.h"

namespace tse::ambient {

namespace {

constexpr int32_t kDaysInMonth[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};  // 0x28dec90
constexpr int32_t kMonthKey[12] = {0, 3, 3, 6, 1, 4, 6, 2, 5, 0, 3, 5};                  // 0x266ad40
constexpr int32_t kMonthKeyLeap[12] = {6, 2, 3, 6, 1, 4, 6, 2, 5, 0, 3, 5};              // 0x266ad70

bool leap(int32_t y) { return y % 400 == 0 || (y % 100 != 0 && y % 4 == 0); }

int32_t daysIn(int32_t month, int32_t year) { return month == 1 && leap(year) ? 29 : kDaysInMonth[month]; }

int wrapHours(int32_t& h) {
    int carry = 0;
    while (h > 23) h -= 24, carry++;
    while (h < 0) h += 24, carry--;
    return carry;
}

void wrapMonth(int32_t date[4]) {
    while (date[2] > 11) date[2] -= 12, date[3]++;
    while (date[2] < 0) date[2] += 12, date[3]--;
}

int32_t totalSeconds(const Clock& c) {
    uint32_t days = 0;
    for (int32_t y = 1900; y < c.year; y++) days += 365 + leap(y);
    for (int32_t m = 0; m < c.month; m++) days += static_cast<uint32_t>(daysIn(m, c.year));
    days += static_cast<uint32_t>(c.day);
    uint32_t s = static_cast<uint32_t>(c.hour) * 3600u + static_cast<uint32_t>(c.minute) * 60u + static_cast<uint32_t>(c.second);
    return static_cast<int32_t>(days * 86400u + s);
}

int32_t* date(Clock& c) { return &c.weekday; }
int32_t* hms(Clock& c) { return &c.hour; }

int32_t msInto(int32_t msPerMinute, int32_t second) {
    float f = static_cast<float>(static_cast<uint32_t>(msPerMinute)) * (static_cast<float>(second) / 60.0f);
    return static_cast<int32_t>(f);
}

}  // namespace

int32_t clockWeekday(int32_t day, int32_t month, int32_t year) {
    int32_t century = year / 100, yy = year - century * 100;
    const int32_t* key = leap(year) ? kMonthKeyLeap : kMonthKey;
    int32_t c4 = century - static_cast<int32_t>(static_cast<uint32_t>(century < 0 ? century + 3 : century) & 0x7ffffffcu);
    int32_t v = yy + day - 2 * c4 + key[month] + static_cast<int8_t>(yy) / 4 + 6;
    return v % 7;
}

int clockAddMinutes(int32_t t[3], int m) {
    t[1] += m;
    int carry = 0;
    while (t[1] >= 60) {
        t[0] += 1;
        carry += wrapHours(t[0]);
        t[1] -= 60;
    }
    while (t[1] < 0) {
        t[0] -= 1;
        carry += wrapHours(t[0]);
        t[1] += 60;
    }
    return carry;
}

int clockAddHms(int32_t t[3], int h, int m, int s) {
    t[2] += s;
    int carry = 0;
    while (t[2] > 59) t[2] -= 60, carry += clockAddMinutes(t, 1);
    while (t[2] < 0) t[2] += 60, carry += clockAddMinutes(t, -1);
    int carryM = clockAddMinutes(t, m);
    t[0] += h;
    return carryM + carry + wrapHours(t[0]);
}

void clockAddDays(int32_t d[4], int days) {
    d[1] += days;
    int32_t dim = daysIn(d[2], d[3]);
    while (d[1] > dim) {
        d[1] -= dim;
        d[2]++;
        wrapMonth(d);
        dim = daysIn(d[2], d[3]);
    }
    while (d[1] < 1) {
        if (d[2] == 0) {
            d[1] += kDaysInMonth[11];
            d[2] = -1;
        } else {
            d[2]--;
            d[1] += daysIn(d[2], d[3]);
        }
        wrapMonth(d);
    }
}

void clockUpdate(Clock& c, const ClockFrame& f) {
    const int32_t perMinute = c.msPerMinute;
    c.timeSet = 0;
    int32_t total = totalSeconds(c);
    c.msAdvanced = static_cast<float>(static_cast<uint32_t>(perMinute)) * (static_cast<float>(total - c.totalSeconds) / 60.0f);
    c.totalSeconds = total;
    if (f.gamePaused || f.replayMode == 2) return;
    if (c.stopped || (c.paused & 1) || c.mode == 1) {
        c.lastMinuteMs = f.timerMs - c.msInMinute;
        return;
    }
    if (c.lastMinuteMs > f.timerMs) c.lastMinuteMs = f.timerMs;
    uint32_t elapsed = f.timerMs - c.lastMinuteMs;
    while (static_cast<int32_t>(elapsed) >= perMinute) {
        c.lastMinuteMs += static_cast<uint32_t>(perMinute);
        clockAddDays(date(c), clockAddHms(hms(c), 0, 1, 0));
        c.weekday = clockWeekday(c.day, c.month, c.year);
        elapsed = f.timerMs - c.lastMinuteMs;
    }
    c.msInMinute = elapsed;
    c.second = static_cast<int32_t>((static_cast<float>(elapsed) * 60.0f) / static_cast<float>(perMinute));
}

void clockSetTime(Clock& c, int h, int m, int s, uint32_t timerMs) {
    c.hour = h, c.minute = m, c.second = s;
    c.msInMinute = static_cast<uint32_t>(msInto(c.msPerMinute, s));
    c.lastMinuteMs = timerMs - c.msInMinute;
}

void clockAddTime(Clock& c, int h, int m, int s) {
    clockAddDays(date(c), clockAddHms(hms(c), h, m, s));
    c.weekday = clockWeekday(c.day, c.month, c.year);
    c.msInMinute = static_cast<uint32_t>(msInto(c.msPerMinute, c.second));
}

void clockAdvanceTo(Clock& c, int h, int m, int s, uint32_t timerMs) {
    clockSetTime(c, h, m, s, timerMs);
    // The original compares the new time with the clock after storing it, so the day never advances.
    if (h * 3600 + m * 60 + s < c.hour * 3600 + c.minute * 60 + c.second) {
        clockAddDays(date(c), 1);
        c.weekday = clockWeekday(c.day, c.month, c.year);
    }
}

}  // namespace tse::ambient
