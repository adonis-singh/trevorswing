#!/usr/bin/env python3
"""Transfer each worker's visible Cursor context and preserve Codex thread IDs."""
import argparse
from collections import deque
from datetime import datetime
import json
from pathlib import Path
import re
import subprocess
import uuid


def git(root, *args):
    return subprocess.run(["git", "-C", str(root), *args], capture_output=True,
                          text=True, check=True).stdout.strip()


def atomic(path, text):
    tmp = path.with_name(path.name + ".tmp")
    tmp.write_text(text)
    tmp.replace(path)


def clip(text, limit):
    return text if len(text) <= limit else "[earlier text omitted; read source if needed]\n" + text[-limit:]


def text_messages(path):
    messages = deque(maxlen=8)
    with path.open(errors="replace") as stream:
        for line in stream:
            try:
                event = json.loads(line)
            except (ValueError, TypeError):
                continue
            item = event.get("item", {})
            if event.get("type") == "item.completed" and item.get("type") == "agent_message":
                messages.append(item.get("text", ""))
                continue
            if event.get("type") != "assistant":
                continue
            message = event.get("message", {})
            if not isinstance(message, dict):
                continue
            for part in message.get("content", []):
                if isinstance(part, dict) and part.get("type") == "text" and part.get("text"):
                    messages.append(part["text"])
    return "\n\n".join(messages)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("name")
    action = parser.add_mutually_exclusive_group()
    action.add_argument("--board-updates", action="store_true")
    action.add_argument("--session-from", type=Path)
    args = parser.parse_args()
    if not re.fullmatch(r"[a-z][a-z0-9-]*", args.name):
        parser.error("invalid agent name")
    repo = Path(git(Path(__file__).parent, "rev-parse", "--path-format=absolute",
                    "--git-common-dir")).parent
    state = repo / ".agent" if args.name == "lead" else repo / ".agent/swarm" / args.name
    state.mkdir(parents=True, exist_ok=True)

    if args.session_from:
        if not args.session_from.exists():
            return
        with args.session_from.open(errors="replace") as stream:
            for line in stream:
                try:
                    event = json.loads(line)
                except ValueError:
                    continue
                if event.get("type") == "thread.started":
                    thread = str(uuid.UUID(event["thread_id"]))
                    atomic(state / "codex_session_id", thread + "\n")
                    return
        return

    board_path = repo / "swarm/board.md"
    if args.board_updates:
        board = board_path.read_bytes()
        offset_file = state / "codex_board_offset"
        previous = int(offset_file.read_text()) if offset_file.exists() else None
        if previous is None or previous > len(board):
            updates = b"\n".join(board.splitlines()[-180:]).decode(errors="replace")
        else:
            updates = board[previous:].decode(errors="replace")
        atomic(state / "board_updates.md", clip(updates, 24000) or "No new board posts.\n")
        atomic(offset_file, str(len(board)))
        return

    wt = repo / "data/worktrees" / args.name
    if not wt.exists():
        parser.error("create the agent worktree with tools/worktree.sh first")
    board = board_path.read_text()
    posts = re.split(r"(?=^## \d{2}-\d{2} \d{2}:\d{2}  )", board, flags=re.M)
    mine = [post for post in posts if post.splitlines() and
            re.fullmatch(r"## \d{2}-\d{2} \d{2}:\d{2}  " + re.escape(args.name), post.splitlines()[0])]
    aliases = {"camera-port": "port-camera", "launch-port": "port-launch",
               "swing-port": "port-swing", "zip-port": "port-zip"}
    role_log = wt / "docs/log" / (aliases.get(args.name, args.name) + ".md")
    status = git(wt, "status", "--short")
    docs = role_log.read_text() if role_log.exists() else "No dedicated role log; use board and PENDING."
    sections = [
        f"# Codex handoff: {args.name}\n\nCaptured {datetime.now().astimezone().isoformat(timespec='seconds')}.\n",
        "## User authorization and end goal\n"
        "The user requested replacing Cursor/Opus with Codex CLI gpt-6.1-sol at xhigh reasoning, ten total workers including lead, "
        "with every existing agent continuing its own context and work. No new paid API route or billing changes. "
        "The end goal remains a standalone C++ executable independent of both game executables, reading the "
        "user's GTA/MSM2 game data. Latest GOAL additions: Peter and Miles, their native movement, animation, "
        "voice, suit catalogue, cloth and shaders; GTA's world, vehicles, traffic and NPCs. Phase 1 is also "
        "the oracle/testing host. User accepted fall_rt140 on October 2 at 22:46; other acceptance needs "
        "explicit evidence and user verdicts. DRIVING1 is approved for standalone only; player ragdoll choice remains open per GOAL/BLOCKED.\n",
        "## Reorientation\n"
        f"Current main at capture: {git(repo, 'rev-parse', '--short', 'main')}. Worktree: {wt}.\n"
        "Read current main AGENTS.md/GOAL.md/PROGRESS.md/PENDING.md/docs/ENVIRONMENT.md. The old worktree "
        "may carry stale Cursor instructions: follow current main for runner/model and current ownership. "
        "Preserve uncommitted changes. Commit only owned files; merge via tools/merge.sh. Existing jobs "
        "were terminated during the user-requested stop; validate locks/PIDs before restarting. "
        "Do not recreate finished ports or discard partial ones. Stop if root STOP/DONE exists.\n",
        "## Worktree status at interruption\n```\n" + clip(status or "clean", 7000) + "\n```\n",
        "## Recent worktree commits\n```\n" + git(wt, "log", "-12", "--oneline") + "\n```\n",
        "## Worktree divergence (main-only, worktree-only commits)\n```\n" +
        git(wt, "rev-list", "--left-right", "--count", "main...HEAD") + "\n```\n",
        "## Recent posts by this agent\n" + clip("\n".join(mine[-6:]), 12000) + "\n",
        f"## Latest role log\nFull source: {role_log}\n\n" + clip(docs, 9000) + "\n",
    ]
    handoff = re.search(r"^## .*Handoff.*$", docs, flags=re.M | re.I)
    if handoff:
        sections.append("## Explicit prior handoff\n" + docs[handoff.start():handoff.start()+4000] + "\n")
    pending = (repo / "PENDING.md").read_text()
    relevant = [line for line in pending.splitlines() if args.name in line]
    sections.append("## PENDING entries mentioning this agent\n" + clip("\n".join(relevant), 9000) + "\n")
    old_chat = state / "chat_id"
    sections.append("## Cursor provenance\nOld chat ID: " +
                    (old_chat.read_text().strip() if old_chat.exists() else "not available") + "\n")
    candidates = sorted((state / "logs").glob("run-*.jsonl"), reverse=True)
    included = 0
    for path in candidates:
        if path.stat().st_size < 3000:
            continue
        messages = text_messages(path)
        if messages:
            sections.append(f"Visible assistant context from {path}:\n\n" + clip(messages, 5000) + "\n")
            included += 1
            if included == 2:
                break
    last_message = state / "last-message.md"
    latest_codex = sorted((state / "logs").glob("codex-*.jsonl"), reverse=True)
    if latest_codex:
        path = latest_codex[0]
        sections.append(f"## Latest Codex workstream before consolidation\nFull log: {path}\n\n" +
                        clip(text_messages(path), 12000) + "\n")
    if last_message.exists():
        sections.append("## Latest Codex final response\n" + clip(last_message.read_text(), 6000))
    sections.append("## Recent shared board context\n" + clip("\n".join(posts[-24:]), 20000))
    atomic(state / "handoff.md", "\n".join(sections))
    print(state / "handoff.md")


if __name__ == "__main__":
    main()
