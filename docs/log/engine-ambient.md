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
- CWeather object layout and cycle step decoded; port next.
