# Located functions (MSM2 v1.131.0.0)

RVAs (image base 0x140000000). Confidence: **high** = read in disassembly; **medium** = from
decompilation, consistent with call sites; **located** = role known, body not documented. The same
list is in `re/names.tsv` (used by `re/disasm.py` and `re/decomp.sh` for labels). Details are in the
notes file named in each heading.

## Hero object graph, frame entry points and movers (`hooks-for-recorder.md`)

| RVA | Name | Role / signature | Confidence |
|---|---|---|---|
| 0xf230a0 | GetHeroPointerCache | HeroPointerCache* (Actor*); slot map in hooks-for-recorder.md | high |
| 0xf013a0 | HeroLocal_BatchUpdateA | void(Component** list, int n, float dt); ClassInfo 0xb1eff90 +0x00 | high |
| 0xf02130 | HeroLocal_UpdateA | void(HeroLocal*, float dt); one call per frame for the player (frame hook) | high |
| 0xf01410 | HeroLocal_BatchUpdateB | second hero phase batch (ClassInfo +0x18) | high |
| 0xf02480 | HeroLocal_UpdateB | void(HeroLocal*, float dt, bool) | high |
| 0x350f0e0 | MoverStandard_GetVelocity | vf16: void(this, Vec3* out, bool excludePlatform) | high |
| 0x35145b0 | MoverStandard_Move | void(this, Vec3* disp, Vec3* facing, flag, 0); every mover step | high |
| 0x119e880 | HeroState_Move | void(state, Vec3* disp, Vec3* facing, flag) -> MoverStandard_Move | high |
| 0x144e060 | StickWorldDirection | world-space stick direction via MoveInputLock (52 callers) | medium |
| 0x144da50 | InputQueryByHash | input value for a 32-bit action hash | medium |
| 0x3603c70 | GetGameSetting | game setting by id (id 0x5b read by swing and hunter) | medium |

## State machine (engine and swing states) (`swing-state-machine.md`)

| RVA | Name | Role / signature | Confidence |
|---|---|---|---|
| 0x3673ab0 | State_OnEnter | base OnEnter reached by every state (136 call sites) | high |
| 0x3673d70 | State_TimeInState | float(state) = now - state+0xe0 | high |
| 0x3673d20 | State_TimeInPhase | float(state, 0) | medium |
| 0x119fac0 | HeroState_RequestTransition | void(driver, ClassInfo*, data) | high |
| 0x119deb0 | HeroState_InitProcessor | sets processor +0xf0 = HeroPointerCache | medium |
| 0x119f2a0 | HeroStateLocal_InitDriver | sets driver +0x110 TM, +0x128 cache, +0x118/+0x120/+0x130 | medium |
| 0x1119d70 | TM_TransitionSwing | TransitionManager vf +0x3b8: swing start conditions, RequestState(HeroStateSwing) | high |
| 0x113f010 | TM_ScriptedSwingStartA | synchronous hunt + commit swing start | medium |
| 0x113f490 | TM_ScriptedSwingStartB | synchronous hunt + commit swing start | medium |
| 0x111a4b0 | TM_TransitionSwingJump | TM vf +0x3c0: release -> HeroStateSwingJump | high |
| 0x111a870 | TM_TransitionSwingCorner | TM vf +0x3c8 | medium |
| 0x111cb10 | TM_TransitionPointLaunch | TM vf +0x400 | medium |
| 0x1127070 | TM_TransitionWallRun | TM vf +0x5c8 | medium |
| 0x1105420 | TM_TransitionJump | TM vf +0xe0 | medium |
| 0x1328600 | HeroStateSwing_OnEnter | processor vf11; hero velocity -> +0x26c | high |
| 0x1328fd0 | HeroStateSwing_OnExit | processor vf13 | high |
| 0x132a8c0 | HeroStateSwing_RefreshAttach | refreshes driver local attach A +0x4f8 | medium |
| 0x132f260 | HeroStateSwingLocal_OnEnter | driver vf11; physics defaults | high |
| 0x1330070 | HeroStateSwingLocal_CheckTransitions | driver vf12; 17-step exit priority table | high |
| 0x1330b80 | HeroStateSwingLocal_OnExit | driver vf13 | high |
| 0x13310f0 | HeroStateSwingLocal_BatchA | ClassInfo 0xb24b850 +0x00 -> UpdateMotion | high |
| 0x1331160 | HeroStateSwingLocal_BatchB | ClassInfo +0x18 -> Update | high |
| 0x133b2b0 | HeroStateSwingLocal_UpdateMotion | void(this, float dt); whole swing tick | high |
| 0x133bf70 | HeroStateSwingLocal_Update | void(this, float dt); bookkeeping, SwingCollider line test | high |

## Swing physics (`swing-physics.md`)

| RVA | Name | Role / signature | Confidence |
|---|---|---|---|
| 0x1333910 | Swing_UpdateInputAndConfig | stick, input strength, config pointers +0x398..+0x3c0 | medium (config stores high) |
| 0x1334640 | Swing_Physics | void(this, Vec3* outDisp, float dt); 4 sub-steps of dt/4 | high |
| 0x1334140 | Swing_Facing | void(this, Vec3* out, float dt, bool* flag) | medium |
| 0x1339490 | Swing_WorldAttachA | World(+0x4f8) | high |
| 0x1339540 | Swing_WorldAttachB | World(+0x504) | high |
| 0x13317e0 | Swing_ContactDamp | velocity damping against the mover contact normal | medium |
| 0x1332c90 | Swing_ModeAndDamping | mode machine +0x698 (0..3), pull-back damping | medium |
| 0x132a410 | Swing_ArcAngles | tilt and arc angle of the hero around the pivot | high |
| 0x13327d0 | Swing_EngageBoost | speed boost at swing start | medium |
| 0x13332b0 | Swing_SteerToTangent | rotate velocity toward the arc tangent | medium |
| 0x1332a60 | Swing_Drag | quadratic drag from SwingDragItem | high |
| 0x1331c40 | Swing_Steering | stick turn with SwingMotionTurnParams | medium |
| 0x13374e0 | Swing_TangentVel | velocity re-pitched to the arc tangent | medium |
| 0x1335f80 | Swing_PivotShift | simulation pivot from TruePivotFactor* | medium |
| 0x1337cb0 | Swing_Gravity | float gravity from SwingMotionGravityParams | medium |
| 0x133c4c0 | Swing_FloorLift | push down near the bottom of the arc | medium |
| 0x1331320 | Swing_LookAhead | sideways nudge from collider samples | medium |
| 0x1336440 | Swing_SpeedLimit | speed caps (TerminalVelocityPureMax, +0x604/+0x608) | medium |
| 0x13366c0 | Swing_SwingFloor | floor clearance (FloorOffset) | medium |
| 0x14684c0 | SwingCollider_Update | probe samples used by steering and look-ahead | located |

## Swing release (`swing-release.md`)

| RVA | Name | Role / signature | Confidence |
|---|---|---|---|
| 0x1338830 | Swing_ComputeRelease | release velocity +0x628 and gravity +0x624 | medium |
| 0x1338120 | Swing_ChooseReleaseAnim | release animation choice | medium |
| 0x12f0380 | HeroStateJumpLocal_Motion | generic jump motion used by HeroStateSwingJumpLocal | located |
| 0x12f08d0 | HeroStateJumpLocal_Update | generic jump update | located |

## Attach points (SwingPointHunter) (`attach-points.md`)

| RVA | Name | Role / signature | Confidence |
|---|---|---|---|
| 0xf40900 | SPH_BatchPre | ClassInfo +0x10: clear, UpdateInputState | high |
| 0xf40890 | SPH_BatchSelect | ClassInfo +0x00 -> SelectBest | high |
| 0xf41830 | SPH_UpdateInputState | camera matrix +0xfac8, stick +0xfb14, ideal parameters | medium |
| 0xf415c0 | SPH_StickTurnDirection |  | medium |
| 0xf4a9b0 | SPH_SlopeBounds |  | medium |
| 0xf475b0 | SPH_GetAttachPoint | attach point, pivot, normal for TransitionSwing (via 0xf47550); port/attach/point.cpp | high |
| 0xf490b0 | SPH_MinSlopeForDirection |  | high |
| 0xf44c60 | SPH_Job | background job: gather, generate, line tests | medium |
| 0xf423e0 | SPH_GatherVolumes | volume query (max 128) | medium |
| 0xf45570 | SPH_BuildFaces | faces of a volume record | high |
| 0xf43170 | SPH_GenerateCandidates | per volume face candidates, top-16 queue | high |
| 0xf47c20 | SPH_ClampToFace |  | medium |
| 0xf45ac0 | SPH_RefineSide |  | medium |
| 0xf46370 | SPH_RefineCeiling |  | medium |
| 0xf41010 | SPH_BlendRayAndClosest |  | medium |
| 0xf4b400 | SPH_WithinReach |  | medium |
| 0xf49570 | SPH_PointNearOtherVolume |  | medium |
| 0xf4ad80 | SPH_CheckAttach | returns 3 when OK | high |
| 0xf44c90 | SPH_SegmentHitsOtherVolume |  | medium |
| 0xf4b830 | SPH_SwingClearsFloor |  | medium |
| 0xf46860 | SPH_Score | float(S, C, ceil); five terms, -1 = reject | high |
| 0xf48260 | SPH_FacingIdeal |  | high |
| 0xf48550 | SPH_FacingSide |  | medium |
| 0xf492c0 | SPH_OffsetForNormal |  | medium |
| 0xf489f0 | SPH_LengthFit |  | high |
| 0xf49a60 | SPH_IssueLineTests |  | medium |
| 0xf4a540 | SPH_SelectBest | argmax over queue with clear line test | high |
| 0xf4a1f0 | SPH_HuntNow | synchronous query from a matrix | medium |
| 0xf4a070 | SPH_CommitHistory | history rings after a swing start | medium |

### DropoffHunter (`dropoff-hunter.md`)

| RVA | Name | Role / signature | Confidence |
|---|---|---|---|
| 0xf0ad20 | Dropoff_Construct | handles 0xffff, overrides 1e30 | high |
| 0xf0ab60 | Dropoff_BatchIssue | AsyncRequestCollision on active components | high |
| 0xf0abd0 | Dropoff_BatchSnapshot | +0x170 = +0x50 (issued start points) | high |
| 0xf0acb0 | Dropoff_BatchCollect | collect on active components | high |
| 0xf0af60 | Dropoff_AsyncRequestCollision | forward sweep + count downward probes; port/dropoff | high |
| 0xf0c700 | Dropoff_Collect | forward distance, floor points, first drop-off; port/dropoff | high |
| 0xf0bb50 | Dropoff_HighestPoint | void(D, &out, maxDist, minDistSq); hunter floor probes | high |
| 0xf0baa0 | Dropoff_NearestPointForActor | bool(A, &out, flag, actor) -> 0xf0b700 | high |
| 0xf0b700 | Dropoff_NearestPoint | bool(D, &a, &out, unused) | high |

## Web-zip and point launch (`webzip-pointlaunch.md`)

| RVA | Name | Role / signature | Confidence |
|---|---|---|---|
| 0x13a5300 | ZipToPointLaunchLocal_OnEnter |  | medium |
| 0x13a8ac0 | ZipToPointLaunchLocal_BatchA | -> UpdateMotion | medium |
| 0x13ab400 | ZipToPointLaunchLocal_UpdateMotion | exit direction tracking | medium |
| 0x13a8b30 | ZipToPointLaunchLocal_BatchB | dodge clear test | medium |
| 0x13a5ae0 | ZipToPointLaunchLocal_CheckTransitions | launch velocity, -> HeroStateJump | high |
| 0x13a6ba0 | ZipToPointLaunchLocal_OnExit |  | medium |
| 0x139e0e0 | ZipToPointLaunch_BatchA | processor zip flight | medium |
| 0x139e220 | ZipToPointLaunch_BatchB |  | medium |
| 0x13a12f0 | ZipToPointLaunch_StartFlying |  | medium |
| 0x139f910 | ZipToPointLaunch_ZipSpeedSetup | yank speed from HeroPointLaunchConfig | high |
| 0x13a4b10 | ZipToPointLaunch_FlightUpdate | substate 0 per frame | medium |
| 0x1390520 | HeroStateWebZip_OnEnter |  | medium |
| 0x1392450 | HeroStateWebZip_BatchA | vf25 0x1391b30 motion, vf26 0x1391ee0 facing | high |
| 0x1391b30 | HeroStateWebZip_Motion |  | medium |
| 0x1391670 | HeroStateWebZip_Setup |  | medium |
| 0x1392610 | HeroStateWebZip_BatchB | moving platform compensation | medium |
| 0x1394260 | HeroStateWebZipLocal_OnEnter |  | medium |
| 0x13959f0 | HeroStateWebZipLocal_BatchA |  | medium |
| 0x1395ad0 | HeroStateWebZipLocal_BatchB |  | medium |
| 0x1394750 | HeroStateWebZipLocal_CheckTransitions |  | medium |
| 0x1395cd0 | WebZipExitVelocity | exit velocity and gravities from WebZipSetupConfig | medium |
| 0x1396a30 | HeroStateWebZipLocal_UpdateCollProbes |  | medium |
| 0x114c900 | Targeting_IssueWebZipAttachCollision | web-zip target ray fan | medium |

## Swing camera (`swing-camera.md`)

| RVA | Name | Role / signature | Confidence |
|---|---|---|---|
| 0x105a660 | HeroCameraManager_BatchA |  | high |
| 0x105a9b0 | HeroCameraManager_BatchB | -> Update | high |
| 0x105a760 | HeroCameraManager_BatchC | final camera matrix -> cm+0x1c0 | high |
| 0x10665a0 | HeroCameraManager_Update |  | high |
| 0x1059220 | HeroCameraManager_GetMatrix | vf17 | high |
| 0xf7ee30 | FollowController_Update | runs traversal camera modules | high |
| 0xf74650 | SwingCam_Update | module at cm+0xc98 | medium |
| 0xf77810 | SwingCam_BaseOffset | -> 0xf77400 | medium |
| 0xf75120 | SwingCam_Fov |  | medium |
| 0xf76160 | SwingCam_XOffset |  | medium |
| 0xf76630 | SwingCam_YOffset |  | medium |
| 0xf76cf0 | SwingCam_ZOffset |  | medium |
| 0xf75470 | SwingCam_Pitch |  | medium |
| 0xf75c60 | SwingCam_Roll |  | medium |

## Config access (`config.md`)

| RVA | Name | Role / signature | Confidence |
|---|---|---|---|
| 0x107dd00 | GetHeroSwingConfig | HeroSwingConfig from the hero config holder | high |
| 0x107dec0 | GetPointLaunchConfig | HeroTraversalConfig+0x1f0 or override | high |
| 0x107e070 | GetHeroTraversalConfig |  | high |
| 0x107df40 | GetSharedHeroConfig |  | high |
| 0xf2ef00 | HeroTraversalTracker_Construct | lays out the swing config block +0x370..+0x740 | high |

## Math helpers (`swing-physics.md`)

| RVA | Name | Role / signature | Confidence |
|---|---|---|---|
| 0x424bc0 | LinearStep | clamp((x-a)/(b-a),0,1), degenerate 0/0.5/1 | high |
| 0x4c15d0 | NegElevation | -atan2(v.y, |v.xz|) | high |
| 0x4c1700 | RobustLength | max-component scaled length | high |
| 0x42a120 | Distance |  | high |
| 0x38a3d0 | Normalize |  | high |
| 0x3113c10 | MoveTowards |  | high |
| 0x3113f10 | MoveTowardsVec |  | medium |
| 0x3113120 | ExpDecay |  | medium |
| 0x3113210 | SpringStep |  | high |
| 0x3113520 | RotateToward |  | medium |
| 0x31235c0 | QuatFromAxisAngle |  | high |
| 0x31297d0 | RotateVector |  | high |
| 0x311e450 | QuatToMatrix |  | high |
| 0x311d2f0 | BasisFromDirection |  | medium |
| 0x3129a20 | Slerp |  | medium |
| 0x3129880 | SlerpDir |  | medium |
| 0x3128980 | FromYawPitch |  | high |
| 0x31272c0 | AngleBetween | acos(clamp(dot)) tail-calls acos | high |
| 0x3126590 | EngineAcos | double A&S 4.4.46 polynomial | medium |
| 0x3126910 | EngineAtan2 | double | medium |
| 0x3126ed0 | EngineSinCos | double, vroundsd range reduction | low |
| 0x2bec040 | Collision_Rcpps | only reachable vrcpps (collision) | high |

## Further math helpers (`math.md`)

| RVA | Name | Role / signature | Confidence |
|---|---|---|---|
| 0x3128bc0 | SmallestAxis | int(Vec3*): index of smallest |component| | high |
| 0x3128d00 | FromLenYawPitch | Vec3*(out, L, yaw, pitch) | high |
| 0x3128ae0 | FromYawNegPitch | Vec3*(out, yaw, pitch, L): SinCos(-pitch) | high |
| 0x3127090 | EngineSin | double polynomial, x/2pi - 0.25 | high |
| 0x3126af0 | EngineCos | double polynomial | high |
| 0x3126740 | EngineAsin | double, same polynomial as EngineAcos | high |
| 0x3127300 | AngleBetweenUnnorm | acos(dot/(Len(a)*Len(b))), 0 if product <= 1e-15 | high |
| 0x3129160 | RotateAxisAngle | Vec3*(out, v, axis, ang): Rodrigues | high |
| 0x311c020 | AxisAngleToMat3 | Mat3*(out, axis, ang) | high |
| 0x3113b60 | ExpLerpVec | Vec3*(out, a, b, c, dt): (b-a)*(1-expf(c*dt))+a | high |
| 0x311dad0 | BasisFromDirectionPos | Mat4*(out, pos, dir, up) | high |
| 0x311e700 | BasisFromDirectionY | Mat3*(out, dir, up): rows side, dir, side x dir | high |
| 0x311e5a0 | QuatToMatrix4 | Mat4*(out, Quat*) | high |
| 0x3114f10 | QuatToMatrix_dup | byte-identical to 0x311e450 | high |
| 0x3123850 | MatrixToQuat | Quat*(out, row0*, row1*, row2*) | high |
| 0x31233f0 | QuatSlerp | Quat*(out, a, b, t), lerp above cos 0.9999 | high |
| 0x311b490 | Mat3Slerp | Mat3*(out, A, B, t) via quaternions | high |
| 0x28c35d0 | QuatNormalize | Quat*(out, q), (0,0,0,1) if zero | high |
| 0x3124020 | QuatFromTo | Quat*(out, a, b): shortest arc | high |
| 0x3122820 | QuatToAxisAngle | void(q, Vec3* axis, float* angle) | high |
| 0x31151c0 | Mat4_Mul | Mat4::operator*(this, Mat4* ret, Mat4* b) | high |
| 0x311bb30 | Mat4_MulImpl | Mat4*(out, a, b), packed | high |
| 0x3118560 | Mat4_Inverse | cofactor inverse, zeros if det==0 | high |
| 0x3b4cd0 | Mat3_Inverse | cofactor inverse, zeros if det==0 | high |
| 0x3117860 | Mat4_InverseAffine | Mat3_Inverse + translation | high |
| 0x3118e10 | Mat4_InverseRigid | transpose + translation | high |
| 0x5067a80 | sincosf_vec | MSVC static CRT sincosf, (sin, cos) in xmm0 lanes 0/1 | high |
| 0x3114970 | Ease | float(t, a, b): ease-in shape a / ease-out shape b mixed by EaseInOut | high |
| 0x3114cf0 | EaseOut | float(t, s): sine/quad/cubic/quartic/quintic ease-out by shape s | high |
| 0x3114710 | EaseInOut | float(t, s): same families, in-out | high |
| 0x3114b70 / 0x3114ca0 | EaseInOut3 / EaseInOut4 | cubic / quartic in-out | high |
| 0x31126d0 | ProfileStep | float(x0, x1, float* vel, acc, dec, vmax, dt, vEnd, float* T): trapezoidal motion profile step | high |
| 0x5069580 | vsinf_sse41 | vector sinf, __isa_available >= 2 path | high |
| 0x506d930 | vsinf_special | inf/NaN lane handler of vsinf_sse41 large path: inf → x·0, NaN → x·x | high |

## Traversal abilities (`abilities/*.md`)

Main entry points only; each ability file has the full list. All names are in `re/names.tsv`.

| RVA | Name | Role | Confidence |
|---|---|---|---|
| 0x111a870 / 0x1385fa0 | TM_TransitionSwingCorner / SwingCornerLocal_Update | corner tether entry / per-frame | high |
| 0x111bd60 / 0x1311f20 | TM_TransitionSlingshot / SlingshotLocal_Launch | slingshot entry / launch | high |
| 0x12d3750 | FallLocal_DiveInput | player dive (jump type 0xc) | high |
| 0x111c4e0 | TM_TransitionAirDive | swing-fail dive | high |
| 0xf34cb0 / 0x110f620 | Tracker_UpdateChargeJump / TM_TransitionGroundJump | charge jump build-up / ground jump and charge launch | high |
| 0x12e8950 | JumpLocal_CheckTransitions | shared air CheckTransitions, only path from ground to TransitionSwing | high |
| 0x1133780 | TM_TransitionAirTrick | air trick entry | high |
| 0x1120960 / 0x143fbe0 | TM_TransitionWingsuitGlide / WingsuitGlideLocal_Update | web wings entry / flight integrator | high / medium |
| 0x1127070 / 0x1428000 | TM_TransitionWallRun / WallRunMoveLocal_Update | wall run entry / per-frame | high / medium |
| 0x1122ad0 / 0x13eb1f0 | TM_TransitionWallCrawlEnter / WallCrawlMoveLocal_Move | wall crawl entry / per-frame | high / medium |
| 0xf00f60 | HeroLocal_RequestState | every state request (ClassInfo in rdx) | high |
| 0x1148b20 | Targeting_WebZipAim | Vec3 aim (targeting, out); camera row 2 from 0x1059030; docs/re/webzip.md 3 | high |
| 0x114e8b0 | Targeting_BuildWebZipFallback | fallback zip entry +0x14a30 from the fan results; webzip.md 3 | high |
| 0x1142750 | Targeting_GatherPerches | perch candidates from LedgePathHunter list 2 into +0x9b10; webzip.md 3.3 | high |
| 0x1150be0 | Targeting_BuildPerchNear | type-1 perch record along the stick into list +0x13378; webzip.md 3.3 | high |
| 0x114f6c0 | Targeting_BuildPerchAlt | type-2 perch record along the velocity into list +0x13328; webzip.md 3.3 | high |
| 0x1141450 | Targeting_InsertPerch | bool (list, n*, max, rec): ranks by Score, best first | high |
| 0x1149db0 | Targeting_IssuePerchSweeps | (targeting, origin, req): direct test, arc and ledge sweeps per type-2 record | high |
| 0x1148210 | Targeting_SelectPerch | PerchRecord* (targeting): CollectSwept over the type-2 list into +0x13ec0 | high |
| 0x1152e20 | Targeting_PerchSwingReach | bool (targeting, p): with the zip component, p reachable from the swing | high |
| 0x39c130 | Entity_WorldBounds | (entity, Vec4* out): world bounding sphere of [entity] | high |
| 0xfa1470 | LedgePath_LedgeAtRef | bool (out, src, P, d, mode): 0xfa1530 on the path src.handle resolves to | high |
| 0xfa1530 | LedgePath_LedgeAt | bool (out, src, comp, xform, P, d, mode): ledge point best aligned with the ray | high |
| 0x114d3c0 | Targeting_WebZipProbeToSide | bool (targeting, entry, handle*): forward probe hit -> one attach side | high |
| 0x1059030 | HeroCameraManager_GetCurrentMatrix | vf16 (this, Mat4* out); current frame camera matrix | high |
| 0x2beea10 | Coll_GetResult | result* (u32* handle); consumes the handle | high |
| 0x2c00900 | Coll_IssueSweep | u32* (mgr, u32* out, params, from*, to*, radius, ...) | high |
| 0x2c006d0 | Coll_IssueRay | u32* (mgr, u32* out, params, from*, to*, ...) | high |
| 0x14686c0 | SwingCollider_Issue | (collider): wall plant rays, swing line ray, look-ahead sweeps; ported port/attach/collider.cpp | high |
| 0x1467270 | SwingCollider_IssueWallPlantRays | 3x3 rays along velocity when the wall plant component flag is set | high |
| 0x1466cd0 | SwingCollider_IssueLookAheadTests | 7 forward sweeps + 4x2 side sweeps, 40 m | high |
| 0x14678c0 | SwingCollider_ReadLineTest | swing line fraction/hit, blocked time | high |
| 0x1467590 | SwingCollider_ReadSweeps | 15 sweep results: distance, hit, normal | high |
| 0x1468470 | SwingCollider_LineBroken | bool (collider): stuck > 0.05 or blocked > 0.1 | high |
| 0x1467aa0 | SwingCollider_WallHit | bool (collider, Vec3* normal): averaged normal of the 3x3 wall ray hits (0x1466b70 jumps here) | high |
| 0x111b670 | TM_TransitionWebZip | HTM +0x3e0: web-zip td build (flags, attach/zip-point builders, kind, re-zip count) and request 0xb2550a0 | high |
| 0x1161d80 | WebZipManager_Ctor | HeroWebZipManager: counters 0, timers -1, +0x60 = 1 | high |
| 0x1161e50 | WebZipManager_Update | timers and lockout per update-list manager (dt * scale) | high |
| 0x1162000 | WebZipManager_StateChange | from HTM 0x11396f0 on every hero state change | high |
| 0x1162150 | WebZipManager_SetLockout | +0x48 += inc, +0x54 = lockout | high |
| 0x1162120 | WebZipManager_SetStage | +0x5c = 3 or 4 by +0x48 | high |
| 0x1457040 | Targeting_FanOrigin | origin of the auto-dive probes and the fan | high |
| 0x12eab40 | HeroStateAirLocal_vf36 | calls TM_TransitionWebZip with the air flags and the jump type | high |
| 0xf3c840 | JumpTypeZipWindow | web-zip press window per jump type | high |
| 0xf2fcd0 | Tracker_JumpState | tracker +0x130 | high |
| 0xf329f0 | Tracker_SetFallMode | only writer of +0x130; anim tag 0xcf48f8a7 per mode | high |
| 0xf37ca0 | Tracker_MomentumReward | turn penalties on +0x338/+0x33c or FallMomentum | high |
| 0xf2fe00 | Tracker_BonusCap8 | FallMomentum cap, component bonus +8 | high |
| 0xf30000 | Tracker_BonusCapC | FallMomentum cap, component bonus +0xc | high |
| 0x13805e0 | HeroStateWebZipLocal_Ctor | probe handles 0xffff, +0x28c = 0, every zip entry | high |
| 0x1392b30 | HeroStateWebZip_Ctor | processor: vtable, +0x108/+0x110 = 0 | high |
| 0x350ec00 | MoverStandard_MovementMode | vf18: 0 standing, 1 unstandable contact, 2 airborne (+0x716) | medium |
| 0x11414b0 | Targeting_Context | context snapshot and flags +0x234..+0x248 | high |
| 0x1457950 | StickCone | stick direction limited to 10/45 deg around the camera XZ forward (oracle-tested) | high |
| 0x1394c10 | WebZipLocal_EntryEffects | driver vf19: camera zip mode, +0x2e0, camera modifier handle +0x28c | high |
| 0x1396590 | WebZipLocal_LaunchVelocity | slingshot / +0x30d launch solver from HeroSlingshotConfig | high |
| 0x1380170 | AutoLaunchSling_CheckTransitions | CheckTransitions with the sling exit velocity | high |
| 0x111d9d0 | HTM_TransitionLedgeCrestOrSling | HTM vf129 +0x408 (bool dl): ledge crest, AutoLaunchSling or point launch from the perch record (webzip.md 1.2) | high |
| 0x1380040 | AutoLaunchSlingTD_Init | td type 0x07cc7d15, size 0xb4, +0xac 20, +0xb0 0 | high |
| 0x13934b0 | ZipTarget_SetPerch | zt+0x2c = rec+0x5c, zt+0x24 = 0, flags \|= 0x2000 | high |
| 0x137fee0 | AutoLaunchSlingProc_Init | processor vf10: 0x13904e0 then +0x1b6 = 1 | high |
| 0x13904e0 | WebZipProc_Init | processor vf10: base init, +0x1b6/+0x1b7/+0x1be/+0x184 = 0 | high |
| 0x12161a0 | LedgeCrestProc_OnEnter | HeroStateLedgeCrest processor vf11: td copy, clip event times, arc solve, clip rate | high |
| 0x1216580 | LedgeCrestProc_OnExit | processor vf13: web lines dropped into a jump or released | high |
| 0x1216fc0 | LedgeCrestProc_OnClipEvent | Start/StopWebLineEvent HandType into +0x178 / +0x179 | high |
| 0x12dddb0 | HeroStateJump_WebLine | vf35: kind 1 line at +0x44c, delayed release at +0x448 | high |
| 0x12ddf90 | HeroStateJump_WebFarEnd | vf36: actor (r1*20 + r3) + r2*5, entity 0 | high |
| 0x12f3170 | HeroStateJumpOverLedge_WebFarEnd | vf36: platform matrix of +0x498 times local +0x49c | high |
| 0x12f2f90 | HeroStateJumpOverLedge_ProcOnEnter | processor vf11: ledge entity +0x498, platform-local point +0x49c | high |
| 0x1216670 | LedgeCrest_BatchMotion | batch: 0x12171e0(p, dt*p+0x18) for active processors | high |
| 0x1216d30 | LedgeCrest_EndBasis | (p, out, flag): BasisFromDirPos(ledge point + 0.8 dir (+ yoff), p+0x17c, up) | high |
| 0x1216e50 | LedgeCrest_TimeToEnd | time until the arc reaches the end height; 0 below it, FLT_MAX without a root | high |
| 0x12171e0 | LedgeCrestProc_Motion | (p, dt): gravity step and push toward the ledge, MoverStandard_Move | high |
| 0x1217830 | LedgeCrestDrv_OnEnter | driver vf11: dir/speed/anim, blend 1, camera mode | high |
| 0x12178f0 | LedgeCrestDrv_CheckTransitions | driver vf12: HeroStateJump once the arc is done | high |
| 0x1217a50 | LedgeCrestDrv_OnExit | driver vf13: HTT_SetReleaseBlend(0.7*blend, blend) | high |
| 0xf3ba10 | JumpArcSolve | (T, H, dy, &g, &v): launch speed and gravity of a rise-H arc ending dy higher | high |
| 0xfa5300 | LedgeRef_Build | (out, handle, t, flag, 0): ledge point +4, direction +0x10 | high |

## Animation graph engine (`anim.md`)

| RVA | Name | Role / signature | Confidence |
|---|---|---|---|
| 0x28c6230 | AnimGraph_Init | graph ctor; graph+0x68 = 1.0 default request blend scale | high |
| 0x28c7080 | AnimGraph_Request | (graph, u32* out, class hash, 0, f32 blend, 0); blend < 0 -> graph+0x68 | high |
| 0x28cff60 | AnimGraph_BlendTime | blend-in T from class times / previous transition table | high |
| 0x28d7da0 | AnimClass_FindTransition | binary search {u32 hash, f32 secs} at prev+0x40 | high |
| 0x28d8ef0 | AnimInstance_Init | class words 14..17 -> instance +0x41c..+0x428 | high |
| 0x28dab40 | AnimInstance_BlendIn | (instance, f32 secs) | high |
| 0x28daba0 | AnimInstance_BlendOut | (instance, f32 secs, 1) | high |
| 0x28d75c0 | AnimNode_Dispatch | node type -> handler | high |
| 0x291f940 | AnimCmd_EmitBlend | blend command (type 3), mode at +0xc | high |
| 0x2923030 | AnimCmd_Print | debug printer of the command tree | high |
| 0x2921c50 | AnimOps_Run | 0x58-byte op program, 15 op types | high |
| 0x292fa70 | AnimOp_Additive | op 6: q = nlerp(qa, qb*qa, w), t = ta + w tb | high |
| 0x2930ce0 / 0x2931f50 | AnimOp_Lerp / AnimOp_LerpB | ops 5 / 7, nlerp (same code) | high |
| 0x2933120 | AnimOp_Difference | op 8, conjugates | medium |
| 0x12168c0 | LedgeCrestTD_Init | HeroStateLedgeCrest td ctor: type 0xb23845c, 0x54 bytes, defaults +0x40..+0x50 | high |
