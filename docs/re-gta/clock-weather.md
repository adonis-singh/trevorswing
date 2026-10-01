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

Object at 0x4710ad8 (`tse::ambient::Weather`, engine/include/tse/weather.h, 0x1cb0 bytes), update 0x12cff80 (called
from 0xb14930). Ported: engine/src/ambient/weather.cpp, checked in-process by `tse_weather_oracle`.

Natives:
- GET_PREV/NEXT_WEATHER_TYPE_HASH_NAME 0x1d5f160 / 0x1d5f180.
- SET_WEATHER_TYPE_NOW 0x1d5f2d0: name to index 0x12cfe90, then 0x12d2350.
- SET_WEATHER_TYPE_NOW_PERSIST 0x1d5f290: 0x12d1fe0(index, 0). In single player (0x4c230 reads 0x2a7debc = 0) that
  is apply-type 0x12d2250(index, 0, 0), then prev = next = forced next (+0x1ad0) = index.
- SET_OVERRIDE_WEATHER 0x1d5f4d0: 0x12d23e0(index, 0) = apply-type, then +0x1bb0 = index (the update then holds
  prev = next = +0x1bb0). CLEAR_OVERRIDE_WEATHER 0x1d5f560 = 0x12d2410.
- Apply-type 0x12d2250(type, quiet, dry): unless quiet, a type different from prev or next sets 0x2faa7ac = 1
  (0x367a40) and 0x2884d68 = 3; dry clears the wetness; then sun/rain/snow/snow mist/fog/wind/lightning/sandstorm take
  the type's values at once and the cloud change request 0xb281d0(0, 1) is made.
- SET_RANDOM_WEATHER_TYPE 0x1d5f380, which calls 0x12d24c0.
- GET_RAIN_LEVEL reads +0x1adc. GET_WIND_SPEED reads +0x1af4.

The harness's `weather X` command (gta/plugin/src/main.cpp) is SET_OVERRIDE_WEATHER + SET_WEATHER_TYPE_NOW_PERSIST;
`time h m` is SET_CLOCK_TIME with the clock left running. tse_game's `--cond` starts the ported clock and weather the
same way (tse::ambient::Ambient).

### Object layout

Weather types are 0xc4-byte records at +4, one per weather.xml WeatherType, in file order. Offsets within a record
(checked against the live object for all 17 types by `tse_ambient_live`):

| Record offset | Field |
|---|---|
| +0x0 | joaat(Name) |
| +0x4 .. +0x20 | Sun, Cloud, WindMin, WindMax, Rain, Snow, SnowMist, Fog |
| +0x24 / +0x25 | Lightning / Sandstorm (bytes) |
| +0x28 .. +0x30 | Drop/Mist/GroundSettingName as vfx setting indices (-1 for "-"); not loaded |
| +0x34 | 19 water floats: RippleBumpiness, RippleMin/MaxBumpiness, RippleBumpinessWindScale, RippleSpeed, RippleDisturb (or OceanFoamScale: equal in every type), RippleVelocityTransfer, OceanBumpiness, DeepOceanScale, OceanNoiseMinAmplitude, Ocean/ShoreWaveAmplitude, Ocean/ShoreWaveWindScale, Ocean/ShoreWaveMinAmplitude, Ocean/ShoreWaveMaxAmplitude, OceanFoamIntensity. RippleScale is not in the block. |
| +0x80 | TimeCycleFilename (char[64]) |
| +0xc0 | joaat(CloudSettingsName) |

Object fields:

| Offset | Field |
|---|---|
| +0x0 | type count |
| +0x1884 | cycle length |
| +0x1888 | cycle type bytes |
| +0x1988 | cycle TimeMult bytes |
| +0x1a88 | base cycle ms (visualsettings weather.CycleDuration x 1000 = 120000) |
| +0x1a8c | current duration |
| +0x1a90 | time in the cycle entry |
| +0x1aa4 / +0x1aa8 | ChangeCloudOnSameCloudTypeChance / ChangeCloudOnSameWeatherTypeChance (visualsettings) |
| +0x1aac / +0x1ab0 | previous / next type |
| +0x1ab4 | interpolation |
| +0x1ab8 / +0x1abc | rand()/32767, drawn every frame |
| +0x1ac0 | override type (-1 = none) |
| +0x1acc | override blend |
| +0x1ad0 | forced next (SET_WEATHER_TYPE_NOW_PERSIST) |
| +0x1ad4 | cycle index |
| +0x1ad8 .. +0x1ae4 | sun, rain, snow, snow mist (current values) |
| +0x1ae8 | wind |
| +0x1aec | wind random walk (MWC state 0x286ad40) |
| +0x1af4 | wind speed |
| +0x1afc / +0x1b00 / +0x1b04 | fog / wetness / sandstorm |
| +0x1b08 | night factor from the clock |
| +0x1ba0..+0x1bac | script overrides of wind/rain/snow/snow mist (-0.01 = none, as loaded) |
| +0x1bb0 | SET_OVERRIDE_WEATHER type (-1 = none) |
| +0x1bb4..+0x1be4 | transition over time (cos blend) |

Cycle step in single player:
1. Add the frame ms to the time in the cycle entry. The frame ms is 0x2e97278 = trunc(timestep x 1000) (written at
   0x7c418f), not the game timer's delta: the live peek ran 7262 frames at 16.78 timer ms per frame and 16.25 weather
   ms per frame.
2. Set interp = time / duration.
3. When the time passes the duration: prev = next, next = cycle[(idx + 1) % count] (or the forced next; rainy types
   skipped while [0x481c334] > 0.5), and duration = TimeMult x base.

The weather.xml field names are neither stored as strings nor hashed with joaat in the image, so the loader cannot be
found statically. The port loads from the timecycle.tsc `xmlkv` section (engine/src/ambient/weather_load.cpp).

### Live check

`engine/tools/weather_peek.py 13 10` (run in engine-vehicle's session, 2026-10-01 08:24, downtown, clock held at
12:00, EXTRASUNNY) wrote data/recordings/gta/weather_peek.json. `tse_ambient_live` on it: weather.xml through the
loader against the live object 900 checks, 0 mismatches; clock and cycle stepped between consecutive samples 167
checks, 0 mismatches (one entry wrap: TimeMult 1 -> 2 at cycle entry 26). A peek lands before or after the frame's
clock update, so the clock is stepped to the timer it last ran on (lastMinuteMs + msInMinute), which was the sample's
timer or the previous frame's (+8 in the timer block 0x2e97268: timer, frame count, previous timer, timestep, frame ms).
Weather settings read by the update were constant over the samples: skipRain 0, dryRate 0.59765625, temperature 30,
windScale 1, cloud transition 30 s (`kPeekedSettings`).
