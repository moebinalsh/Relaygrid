# Contributing to RelayGrid

Use the setup steps in the [README](../README.md) to install build dependencies and run the demo. Follow the [project constitution](../AGENTS.md) when using agents to modify the repository.

## Repository map

| Location | Responsibility |
| --- | --- |
| `src/backend.cpp` | Agent discovery, graph state, pane operations, handoffs |
| `src/threads.cpp` | Codex thread identity and local activity |
| `src/windowmatch.cpp`, `src/toplevels.cpp` | Matching sessions to desktop windows |
| `src/terminal.cpp`, `src/private-session.cpp` | Embedded terminal and private Codex execution |
| `src/*.qml`, `src/resources.qrc` | Desktop UI and bundled assets |
| `bin/`, `pkgbuild/` | Build, test, setup, and Arch package |
| `tests/` | Process, pane, and handoff fixtures |

## Verify a Linux installation

On each target, record the distribution version, architecture, Qt version, and desktop session. Use a fresh checkout and a standard desktop user.

1. Run `bin/setup`. Confirm the agent choices are independent, installed agents are recognized, and the app is available from the launcher.
2. Run `~/.local/bin/relaygrid --demo`. Check the graph, keyboard navigation, and the terminal wall. On Omarchy, change the desktop theme and verify the UI updates.
3. Start two real agents in ordinary terminals. Confirm discovery, linking, copy and paste of a handoff, and restoration after restarting RelayGrid.
4. If you chose tmux, start another agent from RelayGrid. Check live output, typing, terminal pop-out, and handoff draft placement. Verify submission still requires pressing Enter.
5. Run `bin/test` with Python 3 available and repeat setup to check an upgrade over an existing install.

Window previews and focus are compositor-dependent. Test Hyprland previews with `grim`. With other desktops, use the original terminal wherever window matching is unavailable.

Before release, record results from Omarchy and the actual Debian-family desktop, confirm the license with Moe Bin, and review screenshots and Git history for private data.
