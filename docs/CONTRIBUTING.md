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


## Verify a macOS build

Record the macOS version, architecture, SDK, and Qt version. Test both the checkout build and the locally packaged bundle.

1. Build and install the current `main` revision using the [macOS setup instructions](../README.md#set-up-on-macos), then launch RelayGrid from Finder and run `bin/test` with Python 3. Quit RelayGrid and verify Command+Option+R launches it; press the shortcut again to focus the existing window. Open the demo to compare the Graph, Terminal Wall, Context tab, approval queue, and appearance picker with the [screenshot tour](SCREENSHOTS.md).
2. Start a Codex or Claude Code session in an existing tmux pane. Verify discovery, embedded input, pop-out, and an approval from the tile. Check that Command+C and Command+V use the clipboard and Control+C reaches the terminal.
3. Start a standalone agent in Terminal. Test window focus, then enable Screen Recording through Find and verify that the preview shows the intended terminal. Check the ambiguous-window fallback with multiple Terminal windows.
4. Verify worker detection and session metadata after a restart. Test private session creation and confirm its metadata is excluded from saved positions and profiles.
5. Run `bin/package-mac`. Unzip elsewhere and run the bundled app without relying on the original checkout. Repeat on each architecture intended for release.

The Linux fixture covers shared logic and Hyprland previews. Apple APIs, permissions, and packaging require a Mac.

## Prepare a Linux release

1. Set `pkgver` in `pkgbuild/PKGBUILD` to the release version, and update the macOS bundle version in `src/RelayGrid-Info.plist` if you are shipping macOS in the same release. Merge the version change through a pull request.
2. Run the **Linux checks** workflow manually on the commit you intend to tag. After the Arch, Debian 13, and Ubuntu 24.04 jobs pass, download the three Linux artifacts. Each contains an x86-64 executable archive and its SHA-256 checksum. These builds use the destination distribution’s Qt and system libraries.
3. Verify the checksums and test the archives on the matching distributions with RelayGrid’s dependencies installed. Attach the archives and checksum files to a GitHub release targeting the tested commit, with a tag matching the version, such as `v0.8.1`.
4. Publish as a stable release. In an older build, open **Find → Check for updates** and verify that the release notes and link are correct.

## Capture demo screenshots

Build the app, then use `--screenshot` with an output path. Add one of `--worker-preview`, `--terminal-preview`, `--context-preview`, `--approval-preview`, `--appearance-preview`, or `--private-preview` to select a view. Screenshot mode supplies demo sessions and exits after saving the image.

```bash
build/relaygrid --screenshot /tmp/relaygrid-approvals.png --approval-preview
build/macos/RelayGrid.app/Contents/MacOS/RelayGrid --screenshot /tmp/relaygrid-approvals.png --approval-preview
```
