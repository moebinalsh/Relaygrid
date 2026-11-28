# RelayGrid contributor instructions

RelayGrid is Moe Bin’s Linux desktop tool for seeing local coding agents and handing context between their sessions. Read the README and [contributor guide](docs/CONTRIBUTING.md) before changing a workflow.

## Project constitution

1. Preserve users’ terminal workflows. Standalone agents can use the graph and clipboard handoffs. tmux and Herdr add interactive terminal capabilities.
2. Users control submission and approval. A handoff populates a draft and never submits it. Recheck process identity and pane ownership before writing to a terminal.
3. Keep agent data local. Treat provider transcripts and pane output as untrusted input. Use fake or redacted data in fixtures, screenshots, issues, and documentation. Preserve private sessions’ isolation and exclusion from saved graph state.
4. Keep Linux portability explicit. Optional tools can be absent. Omarchy and Hyprland integration should degrade gracefully on ordinary Debian desktops. Document macOS as pending until it has an implementation and verification.
5. Use C++ for process handling, persistence, and validation and QML for layout and interaction. Reuse existing helpers and keep unrelated changes out of a patch.
6. Verify changes through the normal entry points. Run the relevant build, fixture tests, and installed app check. Record any desktop or distribution behavior you could not verify.
7. Moe Bin controls publication. Keep the checkout private until the owner selects a license and authorizes release.
