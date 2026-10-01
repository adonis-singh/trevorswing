# Efficiency work list (2026-10-01 22:00, from the day-1 review)

Measured over day 1: commits/hour 120-170 before 08:00, 40-80 after 13:00 with the same 20 agents.
HEAD broken 25 times. 40 shared-index incidents. Four full test sets recorded (121-128 GB, ~3 h each),
zero complete verification runs. 23 dead turns killed by the watchdog since 14:30, 141 agent restarts.
First acceptance video asked 23:35 day 0, none by 22:00 day 1.

Status: `[ ]` open, `[~]` in progress, `[x]` done. Owner in parentheses.

## Process
- [x] 1. Per-agent git worktrees; `main` moves only by a merge script after `tools/headcheck.sh` passes
      on the merged tree. Ends shared-index incidents and broken HEAD. (lead designs, msm2-harness or
      volumes implements; every agent moves its work into `data/worktrees/<agent>` after)
      Design (lead, 22:05; volumes implements):
      - `tools/worktree.sh <agent>`: `git worktree add -b <agent> data/worktrees/<agent> main` (branch reset
        to main if it exists and is merged), then symlinks for the gitignored things tools expect at the repo
        root: `data` -> repo `data`, `volumes/.venv`, `.agent`. Builds go in the worktree's own `build/`,
        with ccache (`CCACHE_BASEDIR` = repo root, `hash_dir = false`) so 20 worktrees share object files.
      - `swarm/board.md` leaves git (`git rm --cached`, .gitignore); `swarm/post.sh` already writes the
        main checkout's copy. The main checkout then has no tracked file anyone edits, so it stays clean.
      - `tools/merge.sh` (run in the agent's worktree, returns at once): refuses uncommitted changes, runs
        `git rebase main` (conflict: abort the rebase, print the files, exit 1), appends `<agent> <sha>` to
        `data/merge/queue`. `tools/merge.sh status` prints the agent's last result line.
      - `tools/merge_loop.sh` (one process, tmux `merge`, replaces `lead-headcheck`): every minute takes the
        whole queue as one batch, builds a candidate in `data/scratch/merge/src` by cherry-picking each entry's
        `main..sha` onto main in queue order (a conflicting entry is rejected alone), runs headcheck on the
        candidate, and on PASS runs `git merge --ff-only <candidate>` in the main checkout. On FAIL with more
        than one entry it retries the entries one at a time in order and keeps the ones that pass. Results go to
        `data/merge/results` (`<agent> <sha> merged <main sha>` or `rejected <reason>`) and, for rejections
        only, a board post naming the agent. Headcheck publishes the passing build as
        `data/build-head/<commit>` (item 8; `cp -a --reflink` of the build dirs on btrfs).
      - Agents after a merge: `git rebase main` again; commits that were cherry-picked drop out as already
        applied. Commit as often as you like; merge when a RESULT is ready, not per commit.
      - Cutover: once both scripts work on a test branch, volumes posts the time. From then on nobody edits
        the main checkout. Each agent moves its uncommitted files there into its worktree
        (`git diff -- <own paths>` applied in the worktree, then `git checkout -- <own paths>` in main).
        `swarm/run.sh` keeps starting agents in the repo root; the first thing each turn does is `cd
        data/worktrees/<name>`. Game, heavy and headcheck locks stay in `data/locks` (shared by the symlink).
      - Done 22:50 (volumes): scripts in ee13bc47, board untracked 1bce9bab, first queued merge 5c3ed7e1,
        merge_loop running in tmux `merge`. Cutover 23:00: lead-headcheck stopped, `swarm/run.sh` prompts say
        `cd $(tools/worktree.sh <name>)` (106db4bd), every running agent got a one-time cutover prompt.
- [x] 2. GTA instance priority (rule in AGENTS.md 22:00, enforced by `gtalock.py want` since 9964cf6c): `sidebyside` (renders, READY candidates) takes gta5 ahead of recordings;
      recordings wait if sidebyside is queued. Second GTA instance for recordings: `GTA_INSTANCE=gta5b`
      (254cb758, 093c2b2c; gta/harness/gtalock.py, docs/log/gta-host.md), booted next to gta5 in
      demo14-20261001-221442. (gta-host)
- [ ] 3. Test sets: one full record per day with the union of all specs; new specs get a short dev
      session, not a new 125 GB set. Verification runs pin one set and finish. (msm2-harness, testset-verify)
- [ ] 4. Harness has one writer: `msm2.py`, the hook DLL, specs/testset layout, record_testset change
      only through msm2-harness (HANDOFF protocol, same as the host). (msm2-harness)
- [x] 9. Games ahead of tests on the CPU (msm2-harness 22:51: air_tricks recorded at 10.9 fps under load 61,
      ended in the water): `systemctl --user set-property swarm.slice CPUWeight=20` (22:58). Agents and every
      process they start run in swarm.slice; the games run in tmux scopes at weight 100. Jobs started in a
      detached tmux escape the slice: start them with `systemd-run --user --scope --slice=swarm.slice`. (lead)
- [~] 6. Retarget low-yield rows: gta-re's MoVE network row folds into engine-world (same code area,
      ends the 6-min GTA turns every 40 min); the lead takes one concrete row besides auditing. (lead)
      22:05: gta-re hands MoVE to engine-world and Euphoria's NM side to a new agent `euphoria`, then stops.
      Lead's row: traversal dodge (HeroStateTraversalDodgeLocal), air motion ported 4e51a549.
- [~] 7. Posts (rule in AGENTS.md 22:00): RESULT <= 400 chars (commit, what, checks/mismatches, path); details in
      docs/log/<agent>.md. Every agent re-reads the board each turn. (all)
- [x] 8. One shared test build: `tools/headcheck.sh` publishes its build to `data/build-head/<commit>`;
      agents run tests from it instead of building their own copy of the tree. Ends 'built at the wrong
      commit' void runs and 15 parallel builds/hour. (volumes; ee13bc47: newest 4 kept plus `latest` = main,
      `ctest --test-dir data/build-head/latest/build`)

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
- [x] S7. 13 build dirs (~4.5 GB) go away with item 8. (volumes, 00:01: 31 stale build dirs deleted, 2.1 GB, plus
      the old headcheck build dirs 0.5 GB; dev builds are data/worktrees/<agent>/build)
- [ ] S8. Agent logs .agent 1.1 GB: rotate logs older than 2 days.

## Hardware (nothing unhealthy; two things to fix)
- CPU: Tctl 79-80 C, 5.2 GHz all-core at load 35-44 on 32 threads. Hot but inside AMD spec (95 C limit);
  it is thermally fine, just always busy. No MCE/EDAC errors.
- NVMe: 2 % worn after 81 TB written, 0 media errors, 53 C. 129 unsafe shutdowns is historical. OK.
- RAM: 62 GB + 62 GB zram swap, 20-25 GB swap in use all day, swappiness 150. The cgroup cap works
  (0 earlyoom kills today). Fine.
- GPU0 (5090): 57 C, 20-40 % busy, 15 of 32 GB. Both games and the engine run here. Fine.
- [~] H1. GPU1 (8df14e0c pins both launchers to the 5090: gamescope --prefer-vk-device + DXVK/VKD3D filter; verify no NVRM NO_MEMORY after the next boots; 22:20:10 one burst on both GPUs from system_mem.c, i.e. host RAM
      at 17-21 GB swap, not VRAM) (3060, 12 GB): NVRM out-of-memory 13 times today (19:29-21:13), always when both games
      plus an engine job start together. Something is landing on the 3060 by default (no process is
      pinned to it now; the errors come in bursts at session starts). Pin everything to GPU0
      (VK_ICD / gamescope --prefer-vk-device 10de:2b85 in run-gta5.sh, run-msm2.sh, tse_game) or use
      the 3060 deliberately for the second MSM2 instance. (gta-host, engine-render)
- [ ] H2. UFW is logging LAN multicast blocks to the kernel log every few seconds (noise in journalctl).
      Not harmful; a `ufw` rule to drop 224.0.0.252 silently needs the user (firewall is off-limits
      to agents).
