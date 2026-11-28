import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: help
    required property var shell
    spacing: 12
    property int section: 0

    readonly property var controls: [
        [qsTr("Navigation"), [
            ["Super+Alt+R", qsTr("Open or focus RelayGrid on Omarchy")],
            ["Alt+1 / Alt+2", qsTr("Open Graph or Terminals")],
            ["Alt+T", qsTr("Toggle Graph and Terminals")],
            ["F6 / Alt+M / Ctrl+Shift+P", qsTr("Find sessions, workers, and actions")],
            ["Ctrl+Tab / Ctrl+Shift+Tab", qsTr("Select the next or previous session")],
            ["Alt+← / ↑ or Alt+→ / ↓", qsTr("Select the previous or next session")],
            ["Alt+J / Alt+K", qsTr("Select the next or previous session")],
            ["Ctrl+1–9", qsTr("Select a numbered session")],
            ["Ctrl+`", qsTr("Return to the previous session")],
            ["Return / Ctrl+Shift+T", qsTr("Open or focus the selected terminal")],
            ["F1", qsTr("Open Help")]
        ]],
        [qsTr("Graph and context"), [
            [qsTr("Wheel / pinch"), qsTr("Zoom around the pointer")],
            ["Ctrl++ / Ctrl+−", qsTr("Zoom in or out")],
            ["Ctrl+0 / Alt+F", qsTr("Fit the graph to the window")],
            ["Alt+R / Alt+G", qsTr("Cycle layouts or arrange by provider")],
            ["Alt+Shift+R", qsTr("Undo the last arrangement")],
            ["Alt+L / Esc", qsTr("Start or cancel a context link")]
        ]],
        [qsTr("Sessions and workers"), [
            ["Alt+N / Ctrl+N", qsTr("Start an agent")],
            ["Alt+P", qsTr("Start Private Codex")],
            ["Alt+I", qsTr("Track a running process by PID")],
            ["Alt+E / F2", qsTr("Rename the selected agent")],
            ["Ctrl+Shift+W", qsTr("Open the close-agent confirmation")],
            ["Ctrl+Shift+B", qsTr("Open bulk actions for sessions and workers")],
            ["Alt+W", qsTr("Show workers for the selected agent")],
            ["Alt+D", qsTr("Draft a task for a Codex worker")],
            [qsTr("Shift+wheel"), qsTr("Scroll history in the active Terminal Wall pane")]
        ]]
    ]

    readonly property var guide: [
        {
            title: qsTr("Get started"),
            paragraphs: [
                qsTr("RelayGrid brings coding agents from different providers into one workspace, including Claude Code, Codex, OpenCode, Gemini CLI, Copilot CLI, and Pi. New Agent starts the installed provider you choose in a tmux session. You can set a title and an absolute project directory. The session can keep running when you close RelayGrid."),
                qsTr("Use Find to look up a session by title, project, or provider, or to run an app action. Select a session to see its provider, project, and current details. Rename it from the details panel or the card menu. Track a running process by PID from Find when you want to add one manually."),
                qsTr("The confirmation under Close stops the selected running agent. Close the RelayGrid window to leave its running sessions available for your next visit."),
                qsTr("Open Bulk actions with Ctrl+Shift+B. Search, press Down to enter the list, and use the arrows and Space to select rows. Ctrl+A selects the matches. Tab to the action and press Space. You can close selected live sessions or hide selected worker cards and restore them later.")
            ],
            example: qsTr("Start Claude Code in your API repository and name the session “Implementation.” Start OpenCode in the same directory and name it “Review.” Type either title into Find to switch between them.")
        },
        {
            title: qsTr("Graph and terminals"),
            navigation: qsTr("Graph & terminals"),
            paragraphs: [
                qsTr("Graph lays out your sessions and workers as cards. Drag a card to move it, drag the background to pan, and scroll or pinch to zoom. Click the zoom percentage to fit the whole graph."),
                qsTr("Arrange cycles through Map, List, Activity, and Projects. By AI groups cards by provider. Reset restores the default card positions, and Undo restores the previous arrangement. Theme changes the palette and graph background. Background motion can be switched on or off in the Theme menu."),
                qsTr("Terminals displays a wall of live panes and external window previews. Select a pane to type, or select a session with the keyboard and press Return. Use Open for an external terminal. A tmux or Herdr session can accept input inside RelayGrid. History shows text from supported panes, and Shift+wheel scrolls history in the active wall pane."),
                qsTr("Activity badges on Graph and Terminals cards show Working or Idle when Codex reports its turn state. With other providers, RelayGrid samples local processes and can show CPU Active or Quiet. A quiet process may still be waiting for a remote response.")
            ],
            example: qsTr("Use Graph to see how your implementation and review sessions are connected. Switch to Terminals to watch their output side by side, then press Return on the session you want to use.")
        },
        {
            title: qsTr("Link sessions"),
            paragraphs: [
                qsTr("A link is directional and can connect sessions from different providers. The source supplies context and the destination receives the handoff you prepare. Click the port on the right side of the source card, then select the destination. You can also select the source and press Alt+L. Press Esc to cancel while choosing the destination."),
                qsTr("RelayGrid draws the connection and opens Context for the destination. Selecting the link lets you review and edit its draft. Use Paste into agent or Copy context when you are ready to share it. A reverse handoff uses its own link and draft."),
                qsTr("Links and their drafts are saved with the sessions. Use the × beside an incoming link to remove the link and its saved draft.")
            ],
            example: qsTr("Link a Claude Code “Research” session to a Gemini CLI “Implementation” session to hand off findings. If Implementation later has a question for Research, create the reverse link and write that question as a separate handoff.")
        },
        {
            title: qsTr("Write a handoff"),
            paragraphs: [
                qsTr("Select an incoming link in the destination’s Context tab. RelayGrid can pull recent output from a tmux or Herdr source. For an external terminal, copy the relevant excerpt into the draft. Refresh context requests a fresh snapshot from a supported source."),
                qsTr("A useful draft gives the recipient a goal, the key findings, relevant file paths or errors, any constraints, and a clear next action. Edit out noise and keep the evidence the next agent needs. RelayGrid saves edits as you type."),
                qsTr("Paste into agent places the draft in the supported destination terminal’s input. Review it there and press Enter to send it. Copy context puts the handoff on the clipboard for pasting into another terminal.")
            ],
            example: qsTr("Fix the retry loop in src/client.ts. Research found that an HTTP 429 resets the attempt counter. Keep the existing three-attempt limit and add a regression test for repeated 429 responses. Run the client tests and report the result.")
        },
        {
            title: qsTr("Work with workers"),
            paragraphs: [
                qsTr("A worker is a subagent that a parent session delegates a task to. Use your provider’s own terminal controls to delegate in Claude Code or another agent that supports subagents. RelayGrid reads Codex’s local worker records and draws a dashed line from each recorded worker to its parent."),
                qsTr("RelayGrid discovers Codex workers from local records, including workers started in the Codex terminal. Worker badges show Working, Done, or Stopped when those records establish a state, and Unknown when the state is unclear. Open Workers from the parent in Graph, press Alt+W, or click the worker badge on its tile in Terminals. Open a worker to read its recent activity. Use Parent to return to the session that spawned it, or Codex Agents to use Codex’s native worker controls."),
                qsTr("Use Delegate or Alt+D on a Codex session to draft a worker request. For an external terminal, paste the copied prompt into the parent session. Review the prompt in the parent terminal and press Enter. Give the worker a bounded task and say what it should report back.")
            ],
            example: qsTr("Ask a worker to inspect a failing retry test and report which assertion first diverges. You can also use a separate Claude Code, Codex, or OpenCode session for the investigation and send its findings to the implementation session through a link.")
        },
        {
            title: qsTr("Saved data and privacy"),
            navigation: qsTr("Data & privacy"),
            paragraphs: [
                qsTr("RelayGrid stores titles, card positions, context links, and linked drafts locally. They reappear when you reopen RelayGrid with those sessions running. RelayGrid can also restore the data for a Codex thread it recognizes when the thread resumes."),
                qsTr("Private Codex keeps recent turns in memory for the life of the private session. RelayGrid keeps its activity metadata in memory as well. Its graph metadata, preview, and context links are excluded from RelayGrid’s saved data. Prompts go to the model, and files changed by the agent stay on disk."),
                qsTr("The Usage indicator shows a provider’s available quota readings and reset windows. Open it for a breakdown by connected provider.")
            ],
            example: qsTr("Use a titled session and link for a handoff you need tomorrow. Use Private Codex for a temporary conversation, and keep any project changes you want to retain in your workspace files.")
        }
    ]

    component HelpText: Text {
        textFormat: Text.PlainText
        font.family: help.shell.mono
        color: help.shell.ink
        font.pixelSize: 12
    }

    component HelpTab: TabButton {
        id: tabButton
        padding: 8
        contentItem: HelpText {
            text: tabButton.text
            color: tabButton.checked ? help.shell.accent : help.shell.ink
            font.bold: tabButton.checked
            horizontalAlignment: Text.AlignHCenter
        }
        background: Rectangle {
            color: tabButton.checked ? help.shell.selection : tabButton.hovered ? help.shell.surface : help.shell.workspace
            border.color: tabButton.checked || tabButton.activeFocus ? help.shell.accent : help.shell.line
        }
    }

    TabBar {
        id: tabs
        objectName: "help-tabs"
        Layout.fillWidth: true
        spacing: 4
        padding: 0
        background: null
        HelpTab { text: qsTr("Controls") }
        HelpTab { objectName: "help-guide-tab"; text: qsTr("Guide") }
    }

    StackLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        currentIndex: tabs.currentIndex

        ScrollView {
            id: controlScroll
            objectName: "help-controls-scroll"
            property WheelMomentum wheel: WheelMomentum {
                view: controlScroll.contentItem
                reduceMotion: help.shell.reduceMotion
            }
            clip: true
            contentWidth: availableWidth
            ColumnLayout {
                width: controlScroll.availableWidth
                spacing: 6
                Repeater {
                    model: help.controls
                    ColumnLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 4
                        HelpText {
                            text: modelData[0]
                            color: help.shell.accent
                            font.bold: true
                            Layout.topMargin: 4
                            Layout.bottomMargin: 3
                        }
                        Repeater {
                            model: modelData[1]
                            Rectangle {
                                required property var modelData
                                Layout.fillWidth: true
                                implicitHeight: keyRow.implicitHeight + 10
                                color: help.shell.workspace
                                RowLayout {
                                    id: keyRow
                                    anchors.fill: parent
                                    anchors.margins: 5
                                    spacing: 10
                                    HelpText {
                                        text: modelData[0]
                                        color: help.shell.cyan
                                        Layout.preferredWidth: 220
                                        wrapMode: Text.Wrap
                                    }
                                    HelpText {
                                        text: modelData[1]
                                        Layout.fillWidth: true
                                        wrapMode: Text.Wrap
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        RowLayout {
            spacing: 12
            ColumnLayout {
                Layout.alignment: Qt.AlignTop
                Layout.preferredWidth: 160
                spacing: 4
                Repeater {
                    model: help.guide
                    ItemDelegate {
                        id: sectionButton
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true
                        implicitHeight: 34
                        highlighted: index === help.section
                        objectName: "help-section-" + index
                        Accessible.name: modelData.title
                        onClicked: {
                            help.section = index
                            guideScroll.contentItem.contentY = 0
                        }
                        contentItem: HelpText {
                            text: sectionButton.modelData.navigation || sectionButton.modelData.title
                            elide: Text.ElideRight
                            color: sectionButton.highlighted ? help.shell.accent : help.shell.ink
                        }
                        background: Rectangle {
                            color: sectionButton.highlighted ? help.shell.selection
                                : sectionButton.hovered ? help.shell.surface : help.shell.workspace
                            border.color: sectionButton.highlighted || sectionButton.activeFocus
                                ? help.shell.accent : help.shell.line
                        }
                    }
                }
            }

            ScrollView {
                id: guideScroll
                property WheelMomentum wheel: WheelMomentum {
                    view: guideScroll.contentItem
                    reduceMotion: help.shell.reduceMotion
                }
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentWidth: availableWidth
                ColumnLayout {
                    width: guideScroll.availableWidth
                    spacing: 12
                    id: guidePage
                    readonly property var topic: help.guide[help.section]
                    HelpText {
                        objectName: "help-guide-heading"
                        text: guidePage.topic.title
                        font.pixelSize: 17
                        font.bold: true
                        color: help.shell.accent
                    }
                    Repeater {
                        model: guidePage.topic.paragraphs
                        HelpText {
                            required property string modelData
                            Layout.fillWidth: true
                            text: modelData
                            wrapMode: Text.Wrap
                            lineHeight: 1.26
                        }
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: example.implicitHeight + 20
                        color: help.shell.workspace
                        border.color: help.shell.line
                        ColumnLayout {
                            id: example
                            anchors.fill: parent
                            anchors.margins: 10
                            spacing: 6
                            HelpText {
                                text: qsTr("Example")
                                color: help.shell.cyan
                                font.bold: true
                            }
                            HelpText {
                                Layout.fillWidth: true
                                text: guidePage.topic.example
                                wrapMode: Text.Wrap
                                lineHeight: 1.26
                            }
                        }
                    }
                }
            }
        }
    }
}
