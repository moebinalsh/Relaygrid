"""Give the test real local processes and deterministic multiplexer replies."""

from datetime import datetime, timezone
import json
import base64
import fcntl
import os
from pathlib import Path
import pty
import shutil
import subprocess
import sys
import tempfile
import termios

with tempfile.TemporaryDirectory(prefix="relaygrid-test-") as fixture:
    root = Path(fixture)
    env = dict(os.environ, PATH=f"{root}:{os.environ['PATH']}",
               QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software",
               RELAYGRID_DELIVERY=str(root / "delivery"), RELAYGRID_ATTACH=str(root / "attach"),
               RELAYGRID_SCROLL=str(root / "scroll"), RELAYGRID_FOCUS=str(root / "focus"),
               RELAYGRID_TMUX_SOCKET=str(root / "custom.sock"), CODEX_HOME=str(root / "codex-home"))
    for key in ("QT_QPA_PLATFORMTHEME", "TMUX", "HERDR_PANE_ID", "HERDR_SOCKET_PATH", "HERDR_SESSION"):
        env.pop(key, None)
    sessions = Path(env["CODEX_HOME"]) / "sessions" / datetime.now(timezone.utc).strftime("%Y/%m/%d")
    sessions.mkdir(parents=True)
    parent = "11111111-1111-1111-1111-111111111111"
    child = "22222222-2222-2222-2222-222222222222"
    task_ref = "44444444-4444-4444-4444-444444444444"
    env["RELAYGRID_APPROVAL_PANE"] = str(root / "approval-pane")
    env["RELAYGRID_CLAUDE_APPROVAL"] = str(root / "claude-approval")
    env["RELAYGRID_ROOT_ROLLOUT"] = str(sessions / "rollout-root.jsonl")
    for name, thread, source in (
        ("root", parent, "cli"),
        ("worker", child, {"subagent": {"thread_spawn": {"parent_thread_id": parent, "agent_nickname": "Mystery", "agent_path": "/root/fixture_worker"}}}),
        ("internal", "33333333-3333-3333-3333-333333333333", {"subagent": {"other": "guardian"}}),
    ):
        transcript = [
            {"type": "session_meta", "payload": {"id": thread, "source": source, "cwd": "/tmp/test-project", "session_id": parent if name == "worker" else thread}},
            {"type": "response_item", "payload": {"type": "message", "role": "assistant", "content": [{"text": "Worker finished the checks."}]}},
            {"type": "response_item", "payload": {"type": "reasoning", "content": [{"text": "HIDDEN"}]}},
            {"type": "event_msg", "payload": {"type": "task_complete"}},
        ]
        if name == "root":
            transcript.insert(1, {"type": "event_msg", "payload": {
                "type": "token_count",
                "info": {"total_token_usage": {"input_tokens": 1200, "output_tokens": 300, "total_tokens": 1500}},
                "rate_limits": {"limit_id": "codex", "primary": {"window_minutes": 300, "used_percent": 25,
                    "resets_at": int(datetime.now(timezone.utc).timestamp()) + 3600}},
            }})
            transcript.insert(2, {"type": "event_msg", "payload": {"type": "token_count", "info": None}})
        if name == "worker":
            transcript.insert(1, {"type": "event_msg", "payload": {"type": "user_message", "message": f"Run the task. [RelayGrid task {task_ref}]"}})
        (sessions / f"rollout-{name}.jsonl").write_text("".join(json.dumps(entry) + "\n" for entry in transcript))

    def controlling_terminal():
        os.setsid()
        fcntl.ioctl(0, termios.TIOCSCTTY, 0)

    agents = []
    try:
        for provider in ("codex", "claude", "opencode", "aider", "fixture-agent"):
            tool = root / provider
            sleep = shutil.which("sleep") or "/bin/sleep"
            # macOS system binaries carry immutable metadata that cannot be
            # applied to a user-owned fixture copy. Preserve executable mode,
            # but not platform flags or extended metadata.
            shutil.copyfile(sleep, tool)
            shutil.copymode(sleep, tool)
            master, slave = pty.openpty()
            options = (
                {"HERDR_PANE_ID": "w1:p2"} if provider == "claude" else
                {"TMUX": f"{env['RELAYGRID_TMUX_SOCKET']},123,0"} if provider == "codex" else {}
            )
            if provider == "codex":
                with (sessions / "rollout-worker.jsonl").open("rb") as rollout:
                    agent = subprocess.Popen([tool, "60"], stdin=slave, stdout=slave, stderr=slave,
                                             env=dict(env, **options), preexec_fn=controlling_terminal,
                                             pass_fds=(rollout.fileno(),))
            else:
                agent = subprocess.Popen([tool, "60"], stdin=slave, stdout=slave, stderr=slave,
                                         env=dict(env, **options), preexec_fn=controlling_terminal)
            os.close(slave)
            agents.append((agent, master))

        supervisor = root / "relaygrid"
        subprocess.run(["cc", "-x", "c", "-", "-o", supervisor], input=b"#include <unistd.h>\nint main(void) { pause(); return 0; }\n", check=True)
        master, slave = pty.openpty()
        agent = subprocess.Popen([supervisor, "--private-codex", "/bin/false"],
                                 stdin=slave, stdout=slave, stderr=slave,
                                 env=env, preexec_fn=controlling_terminal)
        os.close(slave)
        agents.append((agent, master))
        env["RELAYGRID_PRIVATE_PID"] = str(agent.pid)
        env["RELAYGRID_SOURCE"] = str(agents[0][0].pid)
        env["RELAYGRID_TARGET"] = str(agents[1][0].pid)
        env["RELAYGRID_EXTERNAL"] = str(agents[2][0].pid)
        env["RELAYGRID_AIDER"] = str(agents[3][0].pid)
        env["RELAYGRID_UNKNOWN"] = str(agents[4][0].pid)
        tools = {
            "tmux": """#!/bin/sh
socket=
if [ "$1" = -S ]; then socket="$2"; shift 2; fi
case "$1" in
    new-session)
        [ -n "$RELAYGRID_LAUNCH" ] && [ "$3" = -s ] || exit 2
        printf '%s' "$4" > "$RELAYGRID_LAUNCH"
        printf '%s' "${10}" > "$RELAYGRID_LAUNCH.command";;
    list-panes)
        [ "$socket" = "$RELAYGRID_TMUX_SOCKET" ] || exit 2
        session=test
        if [ -n "$RELAYGRID_LAUNCH" ] && [ -f "$RELAYGRID_LAUNCH" ]; then
            session=$(cat "$RELAYGRID_LAUNCH")
        fi
        printf '%%4\t%s\t$1\t%s\t/dev/pts/9999\n' "$RELAYGRID_SOURCE" "$session";;

    attach-session) [ "$socket" = "$RELAYGRID_TMUX_SOCKET" ] || exit 2
        printf '%s\n' "$@" > "$RELAYGRID_ATTACH"; exec sleep 5;;
    if-shell) [ "$socket" = "$RELAYGRID_TMUX_SOCKET" ] || exit 2
        printf '%s\n' "$@" > "$RELAYGRID_SCROLL";;
    display-message)
        if [ -n "$RELAYGRID_LAUNCH" ] && [ -f "$RELAYGRID_LAUNCH" ] && [ "$4" = %4 ] && [ "$5" != '#{pane_in_mode}' ]; then
            printf '%s\t%s\t/dev/pts/9999\n' "$(cat "$RELAYGRID_LAUNCH")" "$RELAYGRID_SOURCE"
        else
            printf '0\n'
        fi;;
    send-keys) for arg do payload="$arg"; done; printf '%s' "$payload" > "$RELAYGRID_DELIVERY";;
    capture-pane)
        [ "$socket" = "$RELAYGRID_TMUX_SOCKET" ] || exit 2
        case " $* " in
            *' -S '*) printf '\033[32mBuild complete\033[0m\n';;
            *) if [ -f "$RELAYGRID_APPROVAL_PANE" ]; then cat "$RELAYGRID_APPROVAL_PANE"; else printf '   \n'; fi;;
        esac;;
    *) exit 1;;
esac
""",
            "herdr": """#!/bin/sh
case "$1 $2 $3" in
    'pane read w1:p2')
        if [ "$5" = visible ]; then
            if [ -f "$RELAYGRID_CLAUDE_APPROVAL" ]; then cat "$RELAYGRID_CLAUDE_APPROVAL"; else sleep 0.32; printf '  \n'; fi
        else printf '%s\n' 'Review complete'; fi;;
    'pane send-keys w1:p2') printf '%s' "$4" > "$RELAYGRID_DELIVERY";;
    'pane send-text w1:p2') printf '%s' "$4" > "$RELAYGRID_DELIVERY";;
    *) exit 1;;
esac
""",
        }
        env["WAYLAND_DISPLAY"] = "relaygrid-fixture"
        env["RELAYGRID_PREVIEW_FILE"] = str(root / "preview.png")
        (root / "preview.png").write_bytes(base64.b64decode(
            "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAAAAAA6fptVAAAACklEQVR4nGNgAAAAAgABSK+kcQAAAABJRU5ErkJggg=="))
        tools["grim"] = """#!/bin/sh
[ "$1" = "-T" ] && [ "$2" = "1a" ] && cat "$RELAYGRID_PREVIEW_FILE"
"""
        tools["hyprctl"] = """#!/bin/sh
case "$1 $2" in
    '-j clients') printf '[{"pid":%s,"address":"0x123","mapped":true,"class":"foot","stableId":"1a"}]\n' "$RELAYGRID_EXTERNAL";;
    'dispatch hl.dsp.focus({ window = "address:0x123" })')
        printf '%s' "$2" > "$RELAYGRID_FOCUS"
        echo ok;;
    *) exit 1;;
esac
"""
        for name, body in tools.items():
            path = root / name
            path.write_text(body)
            path.chmod(0o700)

        subprocess.run(sys.argv[1:], env=env, check=True)
    finally:
        for agent, master in agents:
            agent.terminate()
            agent.wait()
            os.close(master)
