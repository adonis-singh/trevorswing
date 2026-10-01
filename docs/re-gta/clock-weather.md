# GTA V game clock and weather (GTA5_Enhanced 1.0.1158.13)

RVAs are relative to 0x140000000 in `data/gta-re/GTA5_Enhanced.dump.exe`.

## CClock

Port: `engine/src/ambient/clock.cpp` (`tse/clock.h`). Oracle: `tse_clock_oracle`.

### Globals

| RVA | Meaning |
|---|---|
| 0x4712860 | ms per game minute (2000) |
| 0x4712870 | weekday (0 = Sunday) |
| 0x4712874 | day of month, 1-based |
| 0x4712878 | month, 0-based |
| 0x471287c | year |
| 0x4712880 / 84 / 88 | hour / minute / second |
| 0x4712890 | timer ms at which the current minute began |
| 0x4712894 | ms into the current minute |
| 0x471289c | stopped |
| 0x471289d | paused (bit 0, PAUSE_CLOCK) |
| 0x47128a0 | seconds since 1900-01-01, uint32 |
| 0x47128a4 | game ms advanced this update (float) |
| 0x47128b0 | obfuscated copy, re-keyed by 0x122e100 (not ported) |
| 0x4712788 | byte, set by SET_CLOCK_TIME, cleared by the update |
| 0x471278c | 1 = clock held |

The dump starts at Saturday 2011-01-01 (month 0), 12:00:00.

Inputs read by the update: timer ms 0x2e97268, game-paused bytes 0x2e97414..17, replay mode 0x3e31acc (2 = hold).
Tables: days per month 0x28dec90, weekday keys 0x266ad40 and the leap-year keys 0x266ad70.

### Functions

| RVA | What |
|---|---|
| 0x12b9010 | update, once per frame (called through a table) |
| 0x12b9830 | set time (SET_CLOCK_TIME, handler 0x1be2270) |
| 0x12b98c0 | ADD_TO_CLOCK_TIME |
| 0x12b9a30 | ADVANCE_CLOCK_TIME_TO |
| 0x12b7b10 | add h/m/s to an hms block, returns the day carry |
| 0x12b7c20 | add minutes to an hms block |
| 0x12b7ea0 | add days to a date block (weekday, day, month, year) |

Other handlers: PAUSE_CLOCK 0x1be22a0, GET_CLOCK_HOURS 0x1be2300, GET_MILLISECONDS_PER_GAME_MINUTE 0x1be2390.

Update:
1. Clear 0x4712788.
2. Recompute the seconds since 1900. Set msAdvanced = `(float)(uint)msPerMinute * ((float)(total - prev) / 60)`.
3. Return if the game is paused or replay mode is 2.
4. If the clock is stopped, paused or held, slide the minute start so that the ms into the minute stay the same.
5. Otherwise clamp the minute start to the timer. While `(int)(timer - start) >= msPerMinute`, add one minute (with the day carry into the date) and recompute the weekday.
6. second = `(int)((float)elapsed * 60 / (float)msPerMinute)`.

ADVANCE_CLOCK_TIME_TO compares the new time with the clock after storing it, so it never advances the day.
The two other calls in the update, 0x9b8160(0x3f59810, 0) and 0x981750(player ped + 0x900), belong to other systems.

## CWeather

Object at 0x4710ad8, update 0x12cff80 (called from 0xb14930). Port in progress.

Natives:
- GET_PREV/NEXT_WEATHER_TYPE_HASH_NAME 0x1d5f160 / 0x1d5f180.
- SET_WEATHER_TYPE_NOW 0x1d5f2d0: name to index 0x12cfe90, then 0x12d2350.
- SET_RANDOM_WEATHER_TYPE 0x1d5f380, which calls 0x12d24c0.
- GET_RAIN_LEVEL reads +0x1adc.
- GET_WIND_SPEED reads +0x1af4.

### Object layout

Weather types are 0xc4-byte records at +8, one per weather.xml WeatherType. Offsets within a record:

| Record offset | Field |
|---|---|
| +0x0 | hash |
| +0x8 | Sun |
| +0x10 / +0x14 | WindMin / WindMax |
| +0x18 | Rain |
| +0x1c | Snow |
| +0x20 | SnowMist |
| +0x24 | Fog |
| +0x28 | Lightning (byte) |
| +0x29 | Sandstorm (byte) |
| +0x38 | water and ripple floats |

Object fields:

| Offset | Field |
|---|---|
| +0x0 | type count |
| +0x1884 | cycle length |
| +0x1888 | cycle type bytes |
| +0x1988 | cycle TimeMult bytes |
| +0x1a88 | base cycle ms (CycleDuration × 1000 = 120000) |
| +0x1a8c | current duration |
| +0x1a90 | time in the cycle entry |
| +0x1aac / +0x1ab0 | previous / next type |
| +0x1ab4 | interpolation |
| +0x1ab8 / +0x1abc | rand()/32767, drawn every frame |
| +0x1ac0 | override type (−1 = none) |
| +0x1acc | override blend |
| +0x1ad0 | forced next |
| +0x1ad4 | cycle index |
| +0x1ad8 | sun (current value) |
| +0x1adc | rain (current value) |
| +0x1ae8 | wind |
| +0x1aec | wind random walk (MWC state 0x286ad40) |
| +0x1af4 | wind speed |
| +0x1afc | fog |
| +0x1b00 | wetness |
| +0x1b08 | night factor from the clock |
| +0x1ba0..+0x1bac | script overrides (< 0 = none) |
| +0x1bb4..+0x1be4 | transition over time (cos blend) |

Cycle step in single player:
1. Add the frame ms to the time in the cycle entry.
2. Set interp = time / duration.
3. When the time reaches the duration: prev = next, next = cycle[(idx + 1) % count] (skipping rainy types while [0x481c334] > 0.5), and duration = TimeMult × base.

The weather.xml field names are neither stored as strings nor hashed with joaat in the image, so the loader cannot be found statically. The port loads from the timecycle.tsc `xmlkv` section and is checked against a live peek of the object.
