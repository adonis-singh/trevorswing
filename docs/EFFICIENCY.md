# Efficiency work list (2026-10-01 22:00, from the day-1 review)

Measured over day 1: commits/hour 120-170 before 08:00, 40-80 after 13:00 with the same 20 agents.
HEAD broken 25 times. 40 shared-index incidents. Four full test sets recorded (121-128 GB, ~3 h each),
zero complete verification runs. 23 dead turns killed by the watchdog since 14:30, 141 agent restarts.
First acceptance video asked 23:35 day 0, none by 22:00 day 1.

Status: `[ ]` open, `[~]` in progress, `[x]` done. Owner in parentheses.

## Process
- [ ] 1. Per-agent git worktrees; `main` moves only by a merge script after `tools/headcheck.sh` passes
      on the merged tree. Ends shared-index incidents and broken HEAD. (lead designs, msm2-harness or
      volumes implements; every agent moves its work into `data/worktrees/<agent>` after)
- [~] 2. GTA instance priority (rule in AGENTS.md 22:00; gta5b open): `sidebyside` (renders, READY candidates) takes gta5 ahead of recordings;
      recordings wait if sidebyside is queued. Second GTA instance (`gta5b`, same recipe as msm2b) for
      recordings. (gta-host for gta5b; rule effective now)
- [ ] 3. Test sets: one full record per day with the union of all specs; new specs get a short dev
      session, not a new 125 GB set. Verification runs pin one set and finish. (msm2-harness, testset-verify)
- [ ] 4. Harness has one writer: `msm2.py`, the hook DLL, specs/testset layout, record_testset change
      only through msm2-harness (HANDOFF protocol, same as the host). (msm2-harness)
- [ ] 6. Retarget low-yield rows: gta-re's MoVE network row folds into engine-world (same code area,
      ends the 6-min GTA turns every 40 min); the lead takes one concrete row besides auditing. (lead)
- [~] 7. Posts (rule in AGENTS.md 22:00): RESULT <= 400 chars (commit, what, checks/mismatches, path); details in
      docs/log/<agent>.md. Every agent re-reads the board each turn. (all)
- [ ] 8. One shared test build: `tools/headcheck.sh` publishes its build to `data/build-head/<commit>`;
      agents run tests from it instead of building their own copy of the tree. Ends 'built at the wrong
      commit' void runs and 15 parallel builds/hour. (volumes)

## Space (1.7 TB used of 3.7; 657 GB is recordings)
- [~] S1. Test sets (1001-1306 deleted 22:05 by the watcher, 91 GB): keep the current one and the previous one, delete older
      (testset.1001-1306 91 GB is referenced by nothing). (msm2-harness)
- [ ] S2. Dev recordings: 234 dirs, 122 GB; 194 are older than 12 h and 80 GB of them are not mentioned
      since 15:00. Delete dev recordings whose test passes on the test set, keep the ones a PENDING row
      cites as evidence. 30-min board notice per the cleanup rule. (each owner)
- [ ] S3. GTA recordings: veh-drive-9..16 are 10-16 GB each (same drive re-recorded as specs grew);
      keep the newest two, delete the rest. data/recordings/gta/old 18 GB: delete. (engine-vehicle, gta-re)
- [ ] S4. data/engine: cache 12 GB x4 copies (cache, cache_full, cache_full_old, cache_ped) + cache_prelod
      7.7 GB. One cache; the importer writes variants by name only when a row needs them. (engine-world)
- [ ] S5. data/scratch: 38 GB, engine-render 16 GB and engine-world 12 GB. Delete scratch older than the
      row it served. (each owner)
- [~] S6. /tmp (stale files >6 h deleted 22:05; rule in AGENTS.md): 7.4 GB of agent files (vol_arm 1.6, er 1.1, dlc_test.rpf 0.7). Agents write scratch under
      data/scratch/<agent>, not /tmp; /tmp is cleaned at boot only. (all)
- [ ] S7. 13 build dirs (~4.5 GB) go away with item 8.
- [ ] S8. Agent logs .agent 1.1 GB: rotate logs older than 2 days.

## Hardware (nothing unhealthy; two things to fix)
- CPU: Tctl 79-80 C, 5.2 GHz all-core at load 35-44 on 32 threads. Hot but inside AMD spec (95 C limit);
  it is thermally fine, just always busy. No MCE/EDAC errors.
- NVMe: 2 % worn after 81 TB written, 0 media errors, 53 C. 129 unsafe shutdowns is historical. OK.
- RAM: 62 GB + 62 GB zram swap, 20-25 GB swap in use all day, swappiness 150. The cgroup cap works
  (0 earlyoom kills today). Fine.
- GPU0 (5090): 57 C, 20-40 % busy, 15 of 32 GB. Both games and the engine run here. Fine.
- [~] H1. GPU1 (8df14e0c pins both launchers to the 5090: gamescope --prefer-vk-device + DXVK/VKD3D filter; verify no NVRM NO_MEMORY after the next boots) (3060, 12 GB): NVRM out-of-memory 13 times today (19:29-21:13), always when both games
      plus an engine job start together. Something is landing on the 3060 by default (no process is
      pinned to it now; the errors come in bursts at session starts). Pin everything to GPU0
      (VK_ICD / gamescope --prefer-vk-device 10de:2b85 in run-gta5.sh, run-msm2.sh, tse_game) or use
      the 3060 deliberately for the second MSM2 instance. (gta-host, engine-render)
- [ ] H2. UFW is logging LAN multicast blocks to the kernel log every few seconds (noise in journalctl).
      Not harmful; a `ufw` rule to drop 224.0.0.252 silently needs the user (firewall is off-limits
      to agents).
