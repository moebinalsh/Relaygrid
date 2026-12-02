<p align="center">
  <img src="pkgbuild/relaygrid.svg" alt="" width="112">
</p>

<h1 align="center">RelayGrid</h1>

<p align="center">
  Open coding-agent terminals, start sessions, and hand off context from one native desktop app.
</p>

<p align="center">
  <a href="#install-on-linux"><strong>Install on Linux</strong></a>
  · <a href="#set-up-on-macos">Set up on macOS</a>
  · <a href="docs/SCREENSHOTS.md">Screenshot tour</a>
  · <a href="#develop">Develop</a>
</p>

## What you can do with RelayGrid

| Feature | What it does for you |
| :--- | :--- |
| 🎛️ **Live Terminal Wall** | Watch multiple agents side by side and type into a live tmux or Herdr pane without leaving RelayGrid. |
| 🗺️ **Session Graph** | See which agents are running, group sessions by project or provider, and follow links between collaborators. |
| 🤖 **Saved Agents** | Keep a cast of reusable specialists with animated avatars. Pick one, review its startup context, and launch with that context as the first message. |
| 🔗 **Context Handoffs** | Pull recent terminal output or write your own notes, then review a draft before handing it to another agent. |
| 👾 **Codex Workers** | Track worker activity alongside the parent session and keep pending approvals in one place. |
| 🔒 **Private Codex** | Start an ephemeral Codex session with local history and memory disabled. |
| ⌨️ **Keyboard Controls** | Find and switch sessions without reaching for the mouse. On Omarchy, **Super+Alt+R** opens or focuses RelayGrid. |

## RelayGrid in action

[![RelayGrid Terminal Wall showing live Codex, Claude Code, and OpenCode panes](docs/images/readme-terminal.webp)](docs/images/terminal-preview.png)

**Work inside your agent terminals.** Use the Terminal Wall to watch several agents side by side. Select a tmux or Herdr tile to type into its live pane, or select a session in Graph to open its terminal beside the session map.

| Start a session | Hand off context |
| --- | --- |
| [![New Agent dialog with provider, title, and project directory fields](docs/images/readme-launch.webp)](docs/images/launch-agent.png) | [![Linked Codex and Claude Code sessions beside an editable context draft](docs/images/readme-context.webp)](docs/images/context.png) |
| Choose **New Agent** or press **Alt+N** on Linux. Pick an installed provider and optionally set a title and project directory. RelayGrid opens the CLI in tmux, so the session keeps running when you close the app. | Drag from a card’s **+** to another card’s input dot. In **Context**, pull recent tmux or Herdr output or add notes. Review the draft, paste it, then press Enter in the destination terminal when ready. **Copy context** also works with standalone terminals. |

These screenshots use sample sessions from the Linux demo. The [screenshot tour](docs/SCREENSHOTS.md) also covers workers, approvals, and themes.

RelayGrid uses Qt Quick on Linux and macOS. It discovers Codex, Claude Code, OpenCode, Gemini CLI, Copilot CLI, Pi, Cursor Agent, Aider, Amp, Goose, Qwen Code, and Kiro CLI. A live indicator marks running sessions.

## Install on Linux

| Distribution | Before you start |
| --- | --- |
| Omarchy and Arch-family systems | Use an up-to-date Pacman system. |
| Debian 13 or newer | Use the standard APT repositories. |
| Ubuntu 24.04 LTS | Enable [Universe](https://help.ubuntu.com/community/Repositories/Ubuntu) in Software & Updates, or run `sudo add-apt-repository universe`. |

### 1. Get the source

Use a regular terminal as your desktop user. If you already have a checkout, open its RelayGrid directory and continue to step 2. To clone it, use Git and authenticate with a GitHub account that has access to the private repository.

```bash
git clone --branch main https://github.com/moebinalsh/relaygrid.git
cd relaygrid
```

### 2. Run setup

```bash
bin/setup
```

Choose whether to install Codex or Claude Code. Setup reuses either CLI if it already finds it on your PATH. Choose **yes** for tmux if you want to start sessions from RelayGrid and type into their embedded terminals. Setup shows the plan before requesting sudo for missing system packages, then builds the app, installs it into `~/.local/bin`, and adds a desktop launcher. Run any newly installed CLI once to finish signing in to its provider.

<details>
<summary>Unattended setup commands</summary>

| Install | Command |
| --- | --- |
| RelayGrid only | `bin/setup --yes` |
| RelayGrid and tmux, using your existing agents | `bin/setup --yes --tmux` |
| RelayGrid, tmux, Codex, and Claude Code | `bin/setup --yes --tmux --agent codex --agent claude` |

</details>

### 3. Open RelayGrid

On Omarchy, setup adds **Super+Alt+R** to open or focus RelayGrid. If that shortcut is already assigned, setup keeps the existing binding. You can also launch **RelayGrid** from your desktop app menu or run `~/.local/bin/relaygrid`. To check the interface without a provider account, open the sample workspace.

```bash
~/.local/bin/relaygrid --demo
```

For a real session, open RelayGrid normally and choose **New Agent**, or start an existing CLI in its usual terminal and find its card on **Graph**.

### Update and troubleshoot

- **Check for updates.** RelayGrid checks for a stable release on startup and highlights **Find** when one is available. Open **Find** and choose **Check for updates** to see the latest stable GitHub release and its notes. **Open release** takes you to the download page.
- **Update from source.** Fast-forward a clean `main` checkout with `git pull --ff-only`, then rerun `bin/setup` to rebuild and reinstall.
- **APT cannot find Qt packages on Ubuntu.** Check that Universe is enabled, then rerun setup. Setup refreshes the APT package lists before installing missing dependencies.
- **A provider is missing from New Agent.** Check that its CLI and tmux are installed. If the CLI needs a custom PATH, launch `~/.local/bin/relaygrid` from the shell where that CLI is available.
- **A terminal opens as a preview.** For input inside RelayGrid, start the agent through **New Agent** or run it in an existing tmux or Herdr pane. Use **Open ↗** to focus a matched standalone window.

## Set up on macOS

For an agent-assisted install, copy the [macOS setup prompt](docs/MAC_SETUP_PROMPT.md) into an agent running on the target Mac.

Build from **the same `main` branch as Linux** to get the shared Graph, Terminal Wall, themes, context handoffs, and approval queue. The source target is **macOS 14.4 or newer** on Apple Silicon or Intel. Build on the Mac you intend to use. Native macOS verification is pending. See [Qt’s macOS requirements](https://doc.qt.io/qt-6/macos.html) and [Homebrew’s installation requirements](https://docs.brew.sh/Installation). Prebuilt Homebrew packages may require a newer macOS version.

### 1. Install the build tools

Install the Xcode Command Line Tools from Terminal. Wait for the installer to finish before continuing.

```bash
xcode-select --install
```

Use Xcode 16 or newer, or Command Line Tools with a macOS 15 SDK or newer, for the current Qt 6 kit. Check the active SDK and confirm Git is available.

```bash
xcrun --sdk macosx --show-sdk-version
git --version
```

Install [Homebrew](https://brew.sh/) if needed and follow its instructions to add it to your shell’s PATH. Then install Qt 6, the build dependencies, and tmux.

```bash
brew install qtbase qtdeclarative qtsvg pkgconf libvterm tmux
"$(brew --prefix qtbase)/bin/qmake" -v
pkg-config --modversion vterm
tmux -V
```

Python 3 is required for `bin/test`. Install it with `brew install python` if `python3 --version` fails.

### 2. Check out RelayGrid

Copy the private repository’s clone URL from GitHub. Replace `YOUR_PRIVATE_REPOSITORY_URL` in the next command and authenticate with an account that has access.

```bash
git clone --branch main "YOUR_PRIVATE_REPOSITORY_URL" RelayGrid
cd RelayGrid
```

For an existing checkout, fetch and update `main`. Use a separate checkout if you have local work to preserve.

### 3. Build and open RelayGrid

```bash
bin/build
open build/macos/RelayGrid.app
```

To install it in Finder’s user Applications folder, run `bin/install` and open `~/Applications/RelayGrid.app`. The installer also starts a small per-user launcher so **Command+Option+R** opens or focuses RelayGrid, matching Omarchy’s **Super+Alt+R** workflow. The launcher starts automatically at login and does not require Accessibility permission. To create a ZIP for another Mac of the same architecture, run `bin/package-mac`. The ZIP contains the app and its Qt dependencies and uses ad hoc signing. It is intended for local testing before notarization; run `bin/install` on the destination Mac to enable the shortcut.

### 4. Connect a coding agent

Install and sign in to the provider CLI you want to use, such as Codex or Claude Code. RelayGrid does not provide provider credentials. In RelayGrid, choose **New Agent**, or start a CLI yourself in a tmux pane for interactive input and approval prompts.

```bash
tmux new-session -s relaygrid-test
codex
```

Switch to **Terminals** in RelayGrid and select the pane to type. If your CLI is installed in a custom shell path, launch `build/macos/RelayGrid.app/Contents/MacOS/RelayGrid` from that shell. Finder launches use standard Homebrew and user tool directories.

### 5. Enable optional window previews

For standalone terminals, open **Find → Enable window previews** and allow RelayGrid under **System Settings → Privacy & Security → Screen Recording**. Reopen the app if macOS asks. RelayGrid needs a unique matching window for a standalone preview. With multiple windows in the same terminal app, use tmux for exact pane selection.

Use **Option** for shortcuts shown with Alt and **Command** for shortcuts shown with Ctrl. Use **Control+Tab** or **Control+Shift+Tab** to cycle sessions. In a terminal pane, **Command+C/V** handles the clipboard and physical **Control** sends terminal control characters.

### 6. Verify the build

Run `bin/test` and try the [macOS desktop verification steps](docs/CONTRIBUTING.md#verify-a-macos-build). For a demo without a provider login, run `build/macos/RelayGrid.app/Contents/MacOS/RelayGrid --demo`.

## Use your existing agents

1. Start Codex, Claude Code, or another supported agent in your usual terminal.
2. Open RelayGrid and link two agent cards.
3. Add or paste context into the draft, then use **Copy context** to bring it into the destination terminal.

Install tmux if you want RelayGrid to launch agents or interact with their live tmux panes. Starting a session in tmux or Herdr also lets RelayGrid capture recent output and place a draft into the destination terminal for review.

Use `relaygrid --demo` to explore with sample sessions. Click **Run demo worker** to see it appear on the graph, send a pulse along its parent link, and fill the Activity panel as it finishes. Demo mode keeps its graph separate and leaves agent terminals alone.

## Saved Agents

Open **Saved Agents** to launch a reusable session with a provider, project directory, avatar, and editable startup context. Pick a starter preset for debugging, PR review, tests, refactoring, documentation, performance, accessibility, dependency upgrades, UI, security, CI, or releases. Use **New preset** to write your own. You can also choose **Save as preset** in **New Agent**.

Click **Launch** to review or edit the startup context, then click **Launch** again to start the session and send it as the first message. Review edits apply to that launch only. To start in another session’s project, right-click its graph card and choose **Launch saved agent here**. You can add recent terminal output during review.

## Switch without the mouse

Press **F6** or **Alt+M** to open Find and search sessions by title, provider, or project. Find also lists app actions. Use the arrow keys and Enter to open the result. **Alt+Left/Up** and **Alt+Right/Down** move to the previous or next live agent. **Ctrl+Tab** and **Ctrl+Shift+Tab** also work. **Ctrl+1–9** opens the corresponding slot in the top strip. **Ctrl+backtick** toggles back to the previously selected live agent. Use **Alt+W** to inspect workers separately.

Press **Alt+Shift+T** to focus **Filters** in Graph or Terminals. Use **Tab** and **Shift+Tab** to reach the approval queue when it is present, **Bulk Action** and **Layout** in Terminals. **Newest First** is inside **Filters**. Press **Enter** or **Space** to activate a control and **Esc** to close its menu. **Ctrl+Shift+B** opens Bulk Action directly. **Alt+Shift+A** reviews the selected session’s approval or opens the queue. Press **F1** for Controls and Guide, and **Ctrl+F** inside Help to search the active tab.

The interface uses a graphite palette with amber focus accents and pixel-art branding. The embedded terminal keeps the Omarchy ANSI palette, and graph motion follows Hyprland’s animation setting.

<details>
<summary>Shortcut reference</summary>

| Shortcut | Action |
| --- | --- |
| Alt+M or Ctrl+Shift+P | Search sessions and commands |
| Alt+T | Toggle the terminal wall and graph |
| Alt+Shift+T | Focus the view toolbar at Filters |
| Tab / Shift+Tab | Move through the toolbar or open menu |
| Enter / Space | Activate the focused toolbar control |
| Ctrl+Shift+B | Open Bulk Action |
| Alt+Shift+A | Review the selected approval, or open the queue |
| F1 | Open Controls and Guide |
| Ctrl+F | Search the active Help tab |
| Alt+I | Track a running process by PID |
| F6 / Alt+M | Find sessions and actions |
| Ctrl+Tab / Ctrl+Shift+Tab | Next / previous agent |
| Ctrl+1–9 | Open a numbered agent slot |
| Ctrl+backtick | Return to the previous agent |
| Alt+J / Alt+K | Alternate next / previous controls |
| Alt+L | Arm a link, then select its destination |
| Alt+N | Start an agent |
| Alt+P | Start Private Codex |
| Alt+E | Edit the selected agent’s title |
| Ctrl+Shift+W | Close the selected agent |
| Alt+W | View the selected agent’s workers |
| Alt+D | Draft a Codex delegation |
| Ctrl++ / Ctrl+− | Zoom in / out |
| Ctrl+0 or Alt+F | Fit the graph |
| Alt+R | Cycle Graph arrangements |
| Alt+G | Arrange by AI type |
| Alt+Shift+R | Undo arrangement |
| Esc | Cancel a pending link |
| Ctrl+Shift+T | Focus the terminal |

</details>

## Terminal wall

Use **Terminals** or **Alt+T** to switch between the graph and the terminal wall. It shows independently refreshed tmux and Herdr output in separate tiles. Click a tile to attach input, or use the normal session shortcuts and **Ctrl+Shift+T**. Only the selected tile attaches an interactive client. The others keep updating from pane snapshots. Use the arrow in a tile header to jump back to its node on the graph, and use **Layout** to choose **Compact**, **Comfortable**, or **Spacious** tiles.

For a regular Wayland terminal, RelayGrid can display a read-only window preview when it can uniquely match the agent to a terminal on Hyprland and capture that window with `grim`. Click the preview or choose **Open ↗** to focus the original window and type there. **Ctrl+Shift+T** also opens the selected terminal. Interactive input inside RelayGrid is available for tmux and Herdr panes because their hosts provide attachable terminal sessions. If the visible pane is blank, the wall tries recent terminal history. In demo mode, the wall displays sample panes.

## Manage a session

Use **Alt+I** or **Track running process** in the command palette to add an unrecognized agent by PID. It must be owned by your account. **Untrack process** in the card menu removes the manual registration without stopping the process. The Linux process start time prevents a recycled PID from taking over the card.

Use **Title**, **Alt+E**, or the card’s right-click menu to give a session a display title. New sessions can also receive a title when you start them. Titles are saved with the session in RelayGrid. Clear the title to restore the provider name.

Use **Close**, **Ctrl+Shift+W**, or the card’s right-click menu to stop the selected agent after confirmation. This sends a graceful termination request to the exact running agent process. Codex workers that run inside a parent process can be inspected from RelayGrid and managed through Codex.

## Private Codex

Use **◈ Private** or **Alt+P**. RelayGrid starts a Codex prompt loop in an isolated tmux server with zero scrollback. Each turn runs with `codex exec --ephemeral`, local history and memory disabled, and log and SQLite paths under the user runtime directory. Recent conversation stays in RAM while the session runs. Type `/exit` to end it.

Teal **PRIVATE** labels distinguish these sessions. RelayGrid skips their preview capture, context links, and saved graph metadata. Prompts still go to the model, and deliberate edits to workspace files stay on disk. Private mode currently supports Codex.

## Use an agent terminal

Click a tmux or Herdr agent card to attach its terminal in the right pane. Click inside to type, or press Ctrl+Shift+T to focus it. Drag the divider to resize the pane. Shift-drag selects terminal text, Ctrl+Shift+C copies it, and Ctrl+Shift+V pastes it. Scroll with the wheel or Shift+Page Up/Down. In tmux, scrolling back to the bottom returns to live input. Use the **History** tab for a scrollable snapshot of a tmux or Herdr pane.

Use **Pop out** to open a multiplexer session in your system terminal, or **Focus terminal** to go to a standalone window. Closing RelayGrid or selecting another card detaches the embedded client and leaves the agent running. Standalone terminals still appear on the graph with clipboard handoffs. To attach interactively, start the agent in RelayGrid, tmux, or Herdr.

## Connect and share context

1. Drag agent cards to move them or drag the grid to pan. Use the **− / +** buttons, wheel, or trackpad pinch to zoom. Click the percentage to fit the graph. **Arrange** groups agents by project. **By AI** groups by provider, including Codex, Claude Code, and OpenCode. Both keep workers next to their parents. The graph fits the saved arrangement after the startup viewport has been sized. **Undo** restores the last layout.
2. Drag from the source card’s **+** to the destination card’s input dot. With the keyboard, select the source, press **Alt+L**, then select the destination with an agent shortcut. The **Context** tab opens with the new link under **Incoming links**.
3. Select a link to pull recent terminal output from a tmux or Herdr source. For other terminals, paste the excerpt you want to share into the editor.
4. Review the draft. **Paste into agent** puts it into the linked destination’s tmux or Herdr input as one line. Open that terminal and press Enter when ready. **Copy context** works with any destination.

RelayGrid saves titles, card positions, links, and context drafts locally. They survive closing and reopening RelayGrid while the linked sessions are still running. RelayGrid also restores them when it identifies a resumed Codex thread. Removing a link removes its saved draft. Private sessions are excluded from saved graph data. **New agent** launches the selected CLI in a tmux session and selects it in the embedded terminal. Agent sessions started this way continue when RelayGrid closes.

## Monitor and delegate

**Alt+M** opens a searchable list of sessions and commands. Use arrows and Enter to jump to an agent. In the graph, green status marks are live processes, solid links carry context, and dashed purple links show Codex parent–worker relationships. Select a parent and open **Workers**, press **Alt+W**, or click the **↳** count on its card. Select a worker to read recent assistant output, inspect its own workers, jump to **Parent**, or open the native **Codex Agents** view.

Select a Codex session and press **Alt+D** to draft a request for a worker. Click **Use worker test task** for a read-only project check, then confirm and press Enter in the agent's terminal to submit. Workers appear when Codex records a local thread-spawn rollout. RelayGrid reads recent rollouts and does not assign a separate PTY to in-process workers.

## Develop

```bash
bin/build
bin/test
env -u QT_QPA_PLATFORMTHEME QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software build/relaygrid --check
```

`bin/install` builds and installs for the current user when the dependencies are already installed. `bin/install --package` builds the Arch package. See [contributor setup and two-machine acceptance checks](docs/CONTRIBUTING.md) and [repository instructions for coding agents](AGENTS.md).

## Credits

Created by **Moe Bin**.
