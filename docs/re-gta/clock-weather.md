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
| +0x1b60..+0x1b88 | the wind field's groups: +0 field+8 (explosions, add 0x12d2ba0), +8 field+0x58 (0x12d2aa0), +0x10 field+0x80 (0x12d2b10), +0x18 field+0xa8 (0x12d2830), +0x20 field+0x30 (directional, 0x12d2c50 and the player), +0x28 field+0xd0 (gusts) |
| +0x1b90 / +0x1b94 | gust angle, current / target (radians) |
| +0x1ba0..+0x1bac | script overrides of wind/rain/snow/snow mist (-0.01 = none, as loaded) |
| +0x1bb0 | SET_OVERRIDE_WEATHER type (-1 = none) |
| +0x1bb4..+0x1be4 | transition over time (cos blend) |

Cycle step in single player:
1. Add the frame ms to the time in the cycle entry. The frame ms is 0x2e97278 = trunc(timestep x 1000) (written by
   the timer update 0x158d20, and at 0x7c418f during replay playback), not the game timer's delta: the live peek ran
   7262 frames at 16.78 timer ms per frame and 16.25 weather ms per frame.
2. Set interp = time / duration.
3. When the time passes the duration: prev = next, next = cycle[(idx + 1) % count] (or the forced next; rainy types
   skipped while [0x481c334] > 0.5), and duration = TimeMult x base.

The weather.xml field names are neither stored as strings nor hashed with joaat in the image, so the loader cannot be
found statically. The port loads from the timecycle.tsc `xmlkv` section (engine/src/ambient/weather_load.cpp).

### Wind field

The object at [0x3d73c30] (0xc290 bytes, constructor 0x1c5e8c0, vtable 0x2709a80) holds six disturbance groups at
+8, +0x30, +0x58, +0x80, +0xa8, +0xd0 (vtables 0x2709ac0, 0x2709bc0, 0x2709b00, 0x2709b40, 0x2709b80, 0x2709c00;
vf 8 reserves, vf 0x20 adds a record, vf 0x30 counts; entries at +0x18 with the count at +0x20, the gust group's at
+0x40 / +0x48; byte +8 enables a group's random spawns, cleared by the init) and the wind grid from +0x280 (0xc000
bytes, cleared by 0x1c5eb30). The weather init 0x12cf3f0 mode 1 (0x12cf417..0x12cf562) builds it, points the weather's
+0x1b60 slots at the groups and reserves 4, 16, 8, 8, 16, 64 entries. The weather update ends with 0x12d1690(weather
+0x1b60, wind speed): the gust angle walks towards a target redrawn from the MWC generator, the player ped (when there
is one) adds a directional record (0x1c61610: position, velocity / 10 from vf 0x388, size from its model's bounds)
to the +0x20 group, the field's direction and strength go to +0x140..+0x1f0 (scale [0x42eaaf4]), water at the
position 0x2e97660 (0xb0c0c0, the river flow 0x3340d0 when it is a river) adds its own term, and the grid origin goes to
0x481e6fc..0x481e708; then the field update 0x1c5ec80 (time step 0x2e97274, timers 0x2e97268 / 0x2e9722c, skipped in
replay playback) moves the noise tables 0x29427e0 / 0x29428e0, updates every group (0x1c5f3d0, 0x1c5f690, 0x1c61660)
and spawns gusts (0x1c5fa50).

Ported as lift.py translations (engine/src/ambient/wind.cpp, tse/wind.h, regenerated by
engine/tools/ambient/lift_wind.sh): the init part from 0x12cf417 (13 functions) and the update (20 functions, with
CPed GetVelocity 0x1b826c0: ped +0x4d0 for a fixed archetype type 0xd, the collider's +0x80, ped +0x300 when +0x1128 & 4,
ped +0x210 when +0x278 & 1, else zero 0x481dd50); the allocator, water depth 0xb0c080 (max(0, water height 0xb0c0c0
minus z), the water type) and river flow go to tse::wind::WindHost. Recordings: gta-re/hook/specs/wind.spec (the
sampled update with its regions, the field and its group entries, the player's velocity sources and the thread's TLS
block; water depth and river flow from the wind's call sites only), replayed by `tse_wind_replay`
(engine/tests/wind_replay.cpp); session `wind_walk` in engine/tools/gta_wanted_session.py. `tse_wind_oracle` runs the exe's init and update and the translations from the same arena and
globals on the image's weather 0x4710ad8, with disturbances added by the exe's own adds in every group, the groups'
spawn flags set at random and a fake ped whose physics instance, archetype, collider and flags are drawn per case:
5,000 cases, 200,000 updates (160,320 with the player), 242 MB written by the exe, 0 mismatches; planted changes in
the time accumulator (0x1c5ece4) and a group update (0x1c5f690) are caught.

### Live check

`engine/tools/weather_peek.py 13 10` (run in engine-vehicle's session, 2026-10-01 08:24, downtown, clock held at
12:00, EXTRASUNNY) wrote data/recordings/gta/weather_peek.json. `tse_ambient_live` on it: weather.xml through the
loader against the live object 900 checks, 0 mismatches; clock and cycle stepped between consecutive samples 167
checks, 0 mismatches (one entry wrap: TimeMult 1 -> 2 at cycle entry 26). A peek lands before or after the frame's
clock update, so the clock is stepped to the timer it last ran on (lastMinuteMs + msInMinute), which was the sample's
timer or the previous frame's (+8 in the timer block 0x2e97268: timer, frame count, previous timer, timestep, frame ms).
Weather settings read by the update were constant over the samples: skipRain 0, dryRate 0.59765625, temperature 30,
windScale 1, cloud transition 30 s (`kPeekedSettings`).

### Recorded check

`gta-re/hook/specs/clockweather.spec` records every clock update 0x12b9010 (statics 0x4712780..0x47128c0, timer,
pause flags, replay mode) and weather update 0x12cff80 (the object, every frame input, the globals it writes, the CRT
rand seed at crt+0x1c, the MWC). `tse_clock_weather_replay` (engine/tests/clock_weather_replay.cpp) runs the ports on
each call's pre dumps and compares the post dumps. The weather update returns at once while any of 0x2e97414..17 is
set (0x12cff91; Ambient::step does the same) and takes another path in replay playback; those calls are counted, not
run. It tail-calls the wind update, which changes +0x1b90..+0x1b97 and the MWC on almost every frame (measured on
tse_wind_oracle's exe runs), so those are not compared; the weather's own MWC draw is checked through windLerpTarget.
timeGetTime is the post object's overtimeLastSysMs, which the update always stores. Recorded in every session of
engine/tools/gta_wanted_session.py.

## Game timers (fwTimer)

Update 0x158d20, once per frame (callers 0x10830, 0x12200, 0x50a8a0, 0x6122f0, 0x6b5b20). It reads
QueryPerformanceCounter twice through 0x12c8a0: the first read against the previous one at 0x2e97220 gives the frame
time (x seconds per tick 0x2e1dab8, 1.0f / QueryPerformanceFrequency, set at 0x12d311), and the second is stored at
0x2e97220. From the frame time, the configuration 0x286ba50..0x286ba64 (four floats 1.0, then 1/3000 and 1/15 s,
probably scales and the step bounds; set by the static initialiser 0x158bf0) and the pause flags 0x2e97414..0x2e97425, it advances nine 0x20-byte timer
records 0x2e97228..0x2e97344: timer ms +0, frame count +4, previous timer +8, step in seconds +0xc, frame ms +0x10.
The game timer is the record at 0x2e97268, so step 0x2e97274 and frame ms 0x2e97278. It also writes the frame-rate
statistics 0x2e1da40..0x2e1daa0 and calls 0x1411bc0 (only with [0x47669a2] set) and 0x1c12480 (one byte at
0x4819938). During replay playback 0x7c4030 overwrites the records from the replay ([0x3e2d710] vf 0x120).

Translated with lift.py (engine/tools/ambient/lift_timer.sh, `tse::timer`, tse/gta_timer.h): timerInit(frequency)
is 0x158bf0 plus the seconds per tick, and timerUpdate(TimerHost&) is 0x158d20 with QueryPerformanceCounter as
TimerHost::counter. 0x1411bc0's virtual call is an open site. `tse_timer_oracle`: 20,000 cases, 1,000,000 updates with
random configuration, tick rates, pause flags and 60 Hz frames with jitter, stalls and hitches, 0 mismatches.
`gta-re/hook/specs/timer.spec` + `tse_timer_replay` check it on recordings (the counter reads from the timer_counter
hook). tse_game runs timerInit(10 MHz) at boot and timerUpdate at the top of every frame on a counter of
frame x 10^7 / 60, and the clock and weather read the image's timers.
