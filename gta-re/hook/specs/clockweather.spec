# CClock's update 0x12b9010 and CWeather's update 0x12cff80 (engine/src/ambient/clock.cpp, weather.cpp, owner
# engine-ambient, docs/re-gta/clock-weather.md); replay engine/tests/clock_weather_replay.cpp. The clock dumps hold
# its statics 0x4712780..0x47128c0 and the update's inputs (game timer 0x2e97268, pause flags 0x2e97414..17, replay
# mode 0x3e31acc). The weather dumps hold the 0x1cb0-byte object, its frame inputs (timer step and frame ms, the
# clock's hour and minute, the settings 0x481c208/0x481c30c/0x481c334/0x481c350, camera z 0x4152478, the player ped's
# z at +0x98, the cloud transition time [0x42d5a48]+0x38), the globals it writes (lightning 0x41a6d58, cloud request
# 0x42d58c4/0x28abfdc, water block 0x2fa6a74..0x2fa6ac4, type cut 0x2faa7ac/0x2884d68) and both random generators
# (the thread's CRT rand seed at crt+0x1c, the MWC at 0x286ad40).
hook clock_update 12b9010
  pre clock img+0x4712780 0x140
  pre timers img+0x2e97260 0x20
  pre flags img+0x2e97410 0x10
  pre replay img+0x3e31ac8 0x8
  post clock img+0x4712780 0x140
hook weather_update 12cff80
  pre weather img+0x4710ad8 0x1cb0
  pre timers img+0x2e97260 0x20
  pre flags img+0x2e97410 0x10
  pre replay img+0x3e31ac8 0x8
  pre clock img+0x4712880 0x8
  pre settings img+0x481c200 0x160
  pre camera img+0x4152470 0x10
  pre ped [[img+0x434a958]+0x8] 0xa0
  pre clouds [img+0x42d5a48] 0x40
  pre crt crt 0x40
  pre rng img+0x286ad40 0x8
  pre lightning img+0x41a6d58 0x4
  pre cloud img+0x42d58c4 0x2
  pre cloudArg img+0x28abfdc 0x1
  pre water img+0x2fa6a74 0x50
  pre typeCut img+0x2faa7ac 0x1
  pre cutFrames img+0x2884d68 0x4
  post weather img+0x4710ad8 0x1cb0
  post crt crt 0x40
  post lightning img+0x41a6d58 0x4
  post cloud img+0x42d58c4 0x2
  post cloudArg img+0x28abfdc 0x1
  post water img+0x2fa6a74 0x50
  post typeCut img+0x2faa7ac 0x1
  post cutFrames img+0x2884d68 0x4
