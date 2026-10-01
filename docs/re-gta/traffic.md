# GTA V ambient traffic: tasks and population — GTA5_Enhanced

RVAs are from `data/gta-re/GTA5_Enhanced.dump.exe`. The exe has no RTTI. Class names come from FiveM's
`gta_vtables.h` list, matched by task type, constructor shape and the natives that create them.

## Task chain of an ambient driver

Every task class here derives from rage aiTask. Fields at +0x10 (ped or vehicle), +0x20 (subtask), +0x34 (u16
type), +0x36/+0x37 (FSM state, current/previous). vf20 (+0xa0) is UpdateFSM(task, state, event); event 0 is
OnEnter and event 1 is OnUpdate.

| task | type | vtable | size | constructor / creator |
|---|---|---|---|---|
| CTaskCarDrive (ped) | 0x9d | 0x26aa370 | 0x100 | 0x164a620(task, vehicle, speed, drivingStyle, b). Builds the vehicle task at +0xe0 through 0xf6f030 |
| CTaskCarDriveWander (ped) | 0x97 | 0x26aa5a0 | 0x100 | 0x164b900. Created by TASK_VEHICLE_DRIVE_WANDER (0x225ce50), with speed clamped to 175 |
| CTaskVehicleCruiseNew | 0x1d3 | 0x2648950 | 0x5f0 | 0xf6f030(vehicle, missionParams, b) when vehicle +0xc28 != 0xd |
| CTaskVehicleCruiseBoat | 0x1d4 | 0x2648f40 | 0x110 | 0xf6f030 when vehicle +0xc28 == 0xd |
| CTaskVehicleGoToPointWithAvoidanceAutomobile | 0x1cc | 0x264ae10 | 0x1b0 | built in cruise state 2 OnEnter (0xf87fb0). Its base type 0x1c5 is overwritten |
| (child of 0x1cc, probably CTaskVehicleGoToPointAutomobile) | 0x1cb | 0x264b0c0 | 0x110 | built in 0x1cc state 0 OnEnter (0xf96a10) |
| (task 0x1d9) | 0x1d9 | 0x264a300 | 0x120 | 0xf6d640. CTaskCarDrive uses it when the vehicle is type 8, 9 or 1 (with 0xe3c550) |

- Vehicle mission base constructor (CTaskVehicleMissionBase): 0xf7cb90(task, sVehicleMissionParams*).
- The params block holds:
  - +0x20: f32, 1.0 by default
  - +0x24: driving style flags
  - +0x28: target arrive distance, 4.0
  - +0x2c: cruise speed
- Task field +0xb4 (u32) is the driving flags. Bit 10 selects the "use the front of the vehicle" position helper
  0x16194e0(out, vehicle, bit10, b).

### CTaskVehicleCruiseNew (vtable 0x2648950)

- UpdateFSM 0xf87540. State handlers (OnEnter / OnUpdate):
  - 0: 0xf87830 / 0xf87c30. Starts the route search into the node list at +0x108 via 0x161b5b0.
  - 2 (cruising): 0xf87fb0 / inline. OnEnter creates the 0x1cc subtask. OnUpdate:
    - target coords and speed via 0xf8b570
    - follow-route helper at +0x598 (0x1626e40, 0x1626fa0, 0x1627080, 0x1620950, 0x1620910)
  - 3: 0xf89030 / 0xf89180
  - 4: 0xf89710 / 0xf89850
  - 5: 0xf89950 / 0xf89b30
  - 6: 0xf89d00 / 0xf89e10
  - 7: 0xf89e50 / 0xf89fa0
  - 8: 0xf8a090 / 0xf8a1f0
  - 9: 0xf8a220 / 0xf8a370
  - 10: 0xf8a440 / 0xf8a550
  - 11: 0xf8a5b0
- Members:
  - +0x108: node list, 0x160 bytes, constructor 0x1619eb0.
  - +0x120: follow-route helper. 0x1621d30 builds it from the node list.
  - +0x580: 0x16367c0 object; 0x1636810 is called on it in state 2.
  - +0x5b8: f32 current target speed.
  - +0x5c0: f32, 20.0.
  - +0x5d0: timer, game time + 3000.
- 0xf86ae0(task, lane, b, b): changes the target lane in the node list, then rebuilds the follow-route helper.
- Game timer: u32 at 0x2e97268 (ms).

### Ambient behaviour pick (0x164b9d0, CTaskCarDriveWander)

- RNG: multiply-with-carry at 0x286ad30, multiplier 0x5cdcfaa7. index = (state & 0x7fffffff) % n.
- It chooses among 5, 6 and 7 (writes ped intelligence +0xb54/+0xb58, vehicle +0x96a bits).

## Vehicle fields read by these tasks

| off | meaning |
|---|---|
| +0x180 | pointer to a matrix (+0x30 = position) |
| +0x960 | CHandlingData* (+0x140 read as a speed by CTaskCarDrive: 0.9 x, min 40) |
| +0xc10 | CVehicleIntelligence* (+0x7c8 task manager, +0x8c8/+0x8d0 the cruise task's pointers, +0x9ae) |
| +0xc28 | vehicle type (0xd boat; 8, 9 and 1 take another path in CTaskCarDrive) |
| +0xb60..0xb6c | 16 bytes passed to the route search |
| +0x13d4..+0x13e0 | a pending node and lane (consumed by cruise OnEnter state 0) |
