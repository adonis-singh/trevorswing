# engine-ambient log

PENDING Phase 2 row 6: police/wanted, weather cycle, day-night, ambient audio.

## 2026-10-01

- Split with engine-render: this agent ports CClock/CWeather and fills `tse::Conditions`; engine-render keeps the
  timecycle and the renderer.
- CClock decoded and ported (`engine/src/ambient/clock.cpp`, notes in `docs/re-gta/clock-weather.md`).
  `tse_clock_oracle` runs the exe's update, SET_CLOCK_TIME, ADD_TO_CLOCK_TIME, ADVANCE_CLOCK_TIME_TO and the
  hms/minute/day helpers in-process on random clocks (edge years, out-of-range fields, paused/held states,
  timer behind the minute start, elapsed past 2^31). 300000 cases, 0 mismatches; coverage 10.2M game minutes,
  10372 day changes, 456 year changes. Nine planted mutations (leap rule, float order, clamp, December
  wrap, weekday offset, minute wrap, flag clear, hold mode, msAdvanced order) were all caught.
- CWeather ported (fbea548): update 0x12cff80 with its subfunctions, SET_WEATHER_TYPE_NOW 0x12d2350,
  SET_RANDOM_WEATHER_TYPE 0x12d24c0, on the exact 0x1cb0-byte object (`tse/weather.h`). `tse_weather_oracle`:
  25000 single updates, 1129100 frames in 50-400 frame sequences, 5000 set-now, 5000 random; 0 mismatches over
  the object, the globals written (lightning 0x41a6d58, cloud request 0xb281d0's bytes, water block 0x2fa6a74)
  and both RNGs. The imports rand/cosf/timeGetTime are bound to the same generators as the port; the tail call
  0x12d1690 (wind field) is stubbed and its arguments checked. 10/10 non-equivalent mutations caught (4 more were
  equivalent: exact x0.5 regrouping, +0*v, the h == 50 and r == 0 boundaries where both branches agree).
- weather.xml loader written (weather_load.cpp; CycleDuration and the cloud chances from visualsettings.dat).
  The water block has 19 floats and weather.xml lists 21 water fields per type, so the order is checked against a
  live peek (`engine/tools/weather_peek.py`, `engine/tools/weather_layout.py`), requested on the board.
- CWanted located (docs/re-gta/wanted.md); tunables are dispatch.meta's CDispatchData.
