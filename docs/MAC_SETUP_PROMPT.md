# RelayGrid macOS setup prompt

Copy the block below into an agent running on the Mac where you want RelayGrid installed. Share the private clone URL only if the agent needs it. Authenticate through Git or your provider’s sign-in flow.

```text
Set up RelayGrid on this Mac end to end. Install the app for my user in ~/Applications, open it, and verify that it can see and interact with a coding agent in tmux. Run the setup yourself. Ask me only for missing repository access, provider choice or sign-in, or a macOS approval that requires my interaction.

1. Confirm this machine is running macOS. Record its OS version and architecture with sw_vers and uname -m. Check the active Xcode Command Line Tools and macOS SDK with xcode-select -p and xcrun --sdk macosx --show-sdk-version. Consult the checkout’s macOS README for its deployment target and Qt SDK requirements. If the tools are missing, start xcode-select --install, tell me what to approve in the installer, then resume when it finishes.

2. Find an existing RelayGrid checkout and inspect its remote and local changes. Fetch the macos-port branch and use it for the build. If switching would disturb local work, use a separate checkout or Git worktree. If you need to clone, ask for the private GitHub clone URL and use git clone --branch macos-port. Use my existing Git authentication or let me sign in. Keep the repository private. If macos-port is absent on the remote and locally, report that blocker before attempting a build.

3. Read the macOS setup section in README.md and the Mac verification steps in docs/CONTRIBUTING.md on that branch. Check that relaygrid.pro has a macx target and bin/build has a Darwin path. Find Homebrew, including the standard Apple Silicon or Intel location when it is missing from PATH. If Homebrew is absent, use its official installation instructions and pause for any system prompt that needs me. Install missing dependencies using Homebrew. The documented prerequisites are qtbase, qtdeclarative, qtsvg, pkgconf, libvterm, tmux, and Python 3 for tests. Check qmake, pkg-config --modversion vterm, tmux -V, and python3 --version.

4. Run bin/build and bin/test from the repository. Diagnose build or test failures using the actual logs, and retry recoverable setup problems. Run the built executable with --check. Install with bin/install and verify that ~/Applications/RelayGrid.app exists. Keep any backup created by the installer. Open the installed app with open "$HOME/Applications/RelayGrid.app" and verify the installed app’s Graph and Terminals views. Use --demo for a UI smoke test if I have no signed-in provider yet.

5. Find the coding-agent CLI I already use, such as Codex or Claude Code. If I have neither, ask which one to install. Use that provider’s official CLI installer and check its version. Let me finish any interactive sign-in myself. Once signed in, start a clearly named smoke-test tmux session in an appropriate directory. Verify that the Finder-launched RelayGrid discovers it, shows its output in Terminals, and lets me focus the right pane. Use a harmless test prompt only with my approval. Check Command+C and Command+V and confirm that physical Control reaches the terminal. Keep my existing tmux sessions intact.

6. If I want standalone window previews, guide me through Find → Enable window previews and the macOS Screen Recording permission. Wait for my approval, reopen the app if macOS requests it, and verify a unique standalone terminal preview. For a normal install, skip packaging unless I ask for a distributable ZIP.

Report the installed app path, branch and commit, macOS and tool versions, build and test results, and which desktop checks you observed. List any remaining personal action or verification explicitly. Keep credentials out of commands, logs, and your summary.
```
