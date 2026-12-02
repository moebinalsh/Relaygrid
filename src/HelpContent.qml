import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: help
    required property var shell
    spacing: 12
    property int section: 0
    readonly property var searchWords: helpSearch.text.toLowerCase().trim().split(/\s+/).filter(word => word.length)
    readonly property var controlResults: controls.map(group => [
        group[0], group[1].filter(row => matches([group[0], row[0], shortcutLabel(row[0]), row[1]].join(" ")))
    ]).filter(group => group[1].length > 0)
    readonly property int controlResultCount: controlResults.reduce((count, group) => count + group[1].length, 0)
    readonly property var guideResults: guide.map((topic, index) => ({ topic, index }))
        .filter(entry => matches([entry.topic.title, entry.topic.navigation || "",
            ...entry.topic.paragraphs, entry.topic.example].join(" ")))

    onGuideResultsChanged: {
        if (guideResults.length && !guideResults.some(entry => entry.index === section))
            showSection(guideResults[0].index)
    }

    function shortcutLabel(keys) {
        if (!shell.macOS)
            return keys
        if (keys === "Ctrl+Tab / Ctrl+Shift+Tab")
            return "Control+Tab / Control+Shift+Tab"
        return keys.replace(/\bCtrl\b/g, "Command").replace(/\bAlt\b/g, "Option")
    }

    function matches(text) {
        const normalized = text.toLowerCase()
        return searchWords.every(word => normalized.includes(word))
    }

    function showSection(index) {
        section = index
        if (guideScroll.contentItem) {
            guideScroll.wheel.stopWheelMomentum()
            guideScroll.contentItem.contentY = guideScroll.contentItem.originY
        }
    }

    function focusSearch() {
        helpSearch.forceActiveFocus()
        helpSearch.selectAll()
    }

    function focusGuideResult() {
        const index = guideResults.findIndex(entry => entry.index === section)
        if (index >= 0)
            guideItems.itemAt(index)?.forceActiveFocus()
    }

    readonly property var controls: [
        [qsTr("Navigation"), [
            [shell.macOS ? "Command+Option+R" : "Super+Alt+R", qsTr("Open or focus RelayGrid")],
            ["Alt+1 / Alt+2", qsTr("Open Graph or Terminals")],
            ["Alt+T", qsTr("Toggle Graph and Terminals")],
            ["F6 / Alt+M / Ctrl+Shift+P", qsTr("Find sessions, workers, and actions")],
            ["Ctrl+Tab / Ctrl+Shift+Tab", qsTr("Select the next or previous session")],
            ["Alt+← / ↑ or Alt+→ / ↓", qsTr("Select the previous or next session")],
            ["Alt+J / Alt+K", qsTr("Select the next or previous session")],
            ["Ctrl+1–9", qsTr("Select a numbered session")],
            [qsTr("Left / Right"), qsTr("Page through the session strip when a tab or arrow is focused")],
            ["Ctrl+`", qsTr("Return to the previous session")],
            ["Return / Ctrl+Shift+T", qsTr("Open or focus the selected terminal")],
            ["F1", qsTr("Open Help")],
            ["Ctrl+F", qsTr("Focus search in Controls or Guide")]
        ]],
        [qsTr("View toolbar"), [
            ["Alt+Shift+T", qsTr("Focus Filters in Graph or Terminals")],
            ["Tab / Shift+Tab", qsTr("Move forward or backward through toolbar buttons and menu options")],
            ["Enter / Space", qsTr("Open the focused control or toggle an option")],
            ["Esc", qsTr("Close the current menu")],
            ["Ctrl+Shift+B", qsTr("Open Bulk Action for sessions and workers")],
            ["Alt+Shift+A", qsTr("Review the selected approval, or open the queue")]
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
            ["Alt+W", qsTr("Show workers for the selected agent")],
            ["Alt+D", qsTr("Draft a task for a Codex worker")],
            [qsTr("Shift+wheel"), qsTr("Scroll history in the active Terminal Wall pane")]
        ]]
    ]

    readonly property var guide: [
        {
            title: qsTr("Get started"),
            paragraphs: [
                ...(shell.macOS ? [qsTr("On a Mac, Option is the Alt key in the listed shortcuts. Use Command for app shortcuts shown with Ctrl. Control+Tab switches sessions. In the embedded terminal, Command+C or Command+V uses the clipboard and the physical Control key goes to the shell.")] : []),
                qsTr("RelayGrid brings coding agents from different providers into one workspace, including Claude Code, Codex, OpenCode, Gemini CLI, Copilot CLI, and Pi. New Agent starts the installed provider you choose in a tmux session. You can set a title and an absolute project directory. The session can keep running when you close RelayGrid."),
                qsTr("Use Find to look up a session by title, project, or provider, or to run an app action. Select a session to see its provider, project, and current details. Rename it from the details panel or the card menu. Track a running process by PID from Find when you want to add one manually."),
                qsTr("The confirmation under Close stops the selected running agent. Close the RelayGrid window to leave its running sessions available for your next visit."),
                qsTr("Open Bulk Action next to Filters or press Ctrl+Shift+B. Search or filter by agent type and status, then sort by creation time if needed. Press Down from search to enter the list. Use the arrows and Space to select rows, or Ctrl+A to select the matches. Tab to the action and press Space.")
            ],
            example: qsTr("Start Claude Code in your API repository and name the session “Implementation.” Start OpenCode in the same directory and name it “Review.” Type either title into Find to switch between them.")
        },
        {
            title: qsTr("Graph and terminals"),
            navigation: qsTr("Graph & terminals"),
            paragraphs: [
                qsTr("The session strip shows complete tabs. Use its arrows or scroll over it to browse more sessions. Selecting a session from the keyboard brings its tab into view."),
                qsTr("Graph lays out your sessions and workers as cards. Drag a card to move it, drag the background to pan, and scroll or pinch to zoom. Click the zoom percentage to fit the whole graph."),
                qsTr("Arrange cycles through Map, List, Activity, and Projects. By AI groups cards by provider. Reset restores the default card positions, and Undo restores the previous arrangement. The Theme tab changes the palette and graph background. The Layout tab lets you mix card styles with any theme or reset to that theme’s defaults. Use Profiles to save up to three themes and layouts. The Layout dropdown in Terminals changes the tile size. Background motion can be switched on or off in the Theme tab."),
                qsTr("Terminals displays a wall of live panes and external window previews. Select a pane to type, or select a session with the keyboard and press Return. Use Open for an external terminal. A tmux or Herdr session can accept input inside RelayGrid. History shows text from supported panes, and Shift+wheel scrolls history in the active wall pane."),
                qsTr("Turn on Approvals First in Filters to move sessions awaiting approval to the top. Activity badges on Graph and Terminals cards show Working or Idle when Codex reports its turn state. With other providers, RelayGrid samples local processes and can show CPU Active or Quiet. A quiet process may still be waiting for a remote response.")
            ],
            example: qsTr("Use Graph to see how your implementation and review sessions are connected. Switch to Terminals to watch their output side by side, then press Return on the session you want to use.")
        },
        {
            title: qsTr("Link sessions"),
            paragraphs: [
                qsTr("A link is directional and can connect sessions from different providers. The source supplies context and the destination receives the handoff you prepare. Drag from the + on the source card to the dot on the destination card. The arrow snaps to the dot when it is close enough. Using the keyboard, select the source, press Alt+L, and select the destination with an agent shortcut. Press Esc to cancel while choosing the destination."),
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
                qsTr("The header Usage indicator shows available provider quotas and reset windows. A selected Codex session can also show its input, output, and total tokens when those figures are recorded in the session log.")
            ],
            example: qsTr("Use a titled session and link for a handoff you need tomorrow. Use Private Codex for a temporary conversation, and keep any project changes you want to retain in your workspace files.")
        },
        {
            title: qsTr("Keyboard and view controls"),
            navigation: qsTr("Keyboard workflow"),
            paragraphs: [
                qsTr("Press Alt+Shift+T to focus Filters in Graph or Terminals. Enter or Space opens it. Tab or Shift+Tab moves between switches, Space toggles a switch, and Esc closes the menu. Newest First is inside Filters. Use Tab from the closed Filters button to reach Bulk Action and the Layout dropdown in Terminals. Shift+Tab reaches the approval indicator when requests are pending."),
                qsTr("Filters can show creation times, hide completed workers, show only running sessions, or bring approvals to the top. Approvals First keeps waiting sessions visible when Running Sessions Only is on. Newest First shows timestamps while it is active and restores the previous layout or order when turned off."),
                qsTr("Use Ctrl+F in Help to search the current tab. Controls matches shortcut keys and actions. Guide also searches the text and examples within each topic."),
                qsTr("Use F6 to Find actions by name. Search for Filters, Bulk Action, Toggle Newest First, Terminal Layout, or Change theme. Use Up and Down to choose a result, then press Enter. In Theme, use Tab to reach Layout or Profiles and Space to open the focused tab or control."),
                qsTr("In Bulk Action, Tab reaches the type, status, and date-order selectors. From the search field, Down focuses the results. Move with the arrows, select with Space, or select all current matches with Ctrl+A. Tab to Close sessions or Hide workers. Closing a live session asks for confirmation. Hidden workers can be restored in Bulk Action."),
                qsTr("Alt+Shift+A reviews the selected session’s pending request or opens the approval queue. In the queue, Tab to a session and press Enter to jump to it. Then press Alt+Shift+A to review the prompt and use Tab to reach Approve once or Deny. RelayGrid handles recognized Codex and Claude prompts in tmux or Herdr. Standalone and private sessions use their original terminal for approvals.")
            ],
            example: qsTr("In Terminals, press Alt+Shift+T, Enter, Tab to Approvals First, then Space and Esc. Use Tab to focus Bulk Action and Enter to open it. Filter to Done and select workers you want to hide.")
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
        HelpTab { objectName: "help-controls-tab"; text: qsTr("Controls") }
        HelpTab { objectName: "help-guide-tab"; text: qsTr("Guide") }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 6
        TextField {
            id: helpSearch
            objectName: "help-search"
            Layout.fillWidth: true
            Layout.preferredHeight: 34
            Accessible.name: qsTr("Search Help")
            placeholderText: tabs.currentIndex === 0
                ? qsTr("Search shortcut keys or actions…")
                : qsTr("Search guide topics or examples…")
            placeholderTextColor: help.shell.muted
            color: help.shell.ink
            selectionColor: help.shell.selection
            selectedTextColor: help.shell.ink
            font.family: help.shell.mono
            font.pixelSize: 12
            selectByMouse: true
            padding: 8
            background: Rectangle {
                color: help.shell.workspace
                border.color: helpSearch.activeFocus ? help.shell.accent : help.shell.line
            }
            Keys.onDownPressed: if (tabs.currentIndex === 1) help.focusGuideResult()
            onAccepted: if (tabs.currentIndex === 1) help.focusGuideResult()
            onTextEdited: {
                if (controlScroll.contentItem) {
                    controlScroll.wheel.stopWheelMomentum()
                    controlScroll.contentItem.contentY = controlScroll.contentItem.originY
                }
            }
        }
        HelpText {
            visible: help.searchWords.length > 0
            color: help.shell.muted
            text: tabs.currentIndex === 0
                ? (help.controlResultCount === 1 ? qsTr("1 shortcut") : qsTr("%1 shortcuts").arg(help.controlResultCount))
                : (help.guideResults.length === 1 ? qsTr("1 topic") : qsTr("%1 topics").arg(help.guideResults.length))
        }
        ViewButton {
            shell: help.shell
            visible: helpSearch.text.length > 0
            text: qsTr("Clear")
            onClicked: {
                helpSearch.clear()
                help.focusSearch()
            }
        }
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
            // The dialog sizes the viewport. Wrapped text determines only the scroll extent.
            implicitWidth: 0
            implicitHeight: 0
            contentWidth: availableWidth
            contentHeight: controlsPage.implicitHeight
            ColumnLayout {
                id: controlsPage
                width: controlScroll.availableWidth
                height: implicitHeight
                spacing: 6
                HelpText {
                    objectName: "help-controls-empty"
                    visible: help.controlResultCount === 0
                    Layout.fillWidth: true
                    color: help.shell.muted
                    text: qsTr("No shortcuts match your search.")
                }
                Repeater {
                    model: help.controlResults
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
                                    x: 5
                                    y: 5
                                    width: Math.max(0, parent.width - 10)
                                    height: implicitHeight
                                    spacing: 10
                                    HelpText {
                                        text: help.shortcutLabel(modelData[0])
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
            HelpText {
                objectName: "help-guide-empty"
                visible: help.guideResults.length === 0
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignTop
                color: help.shell.muted
                text: qsTr("No guide topics match your search.")
            }
            ColumnLayout {
                visible: help.guideResults.length > 0
                Layout.alignment: Qt.AlignTop
                Layout.preferredWidth: 160
                spacing: 4
                Repeater {
                    id: guideItems
                    model: help.guideResults
                    ItemDelegate {
                        id: sectionButton
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true
                        implicitHeight: 34
                        highlighted: modelData.index === help.section
                        objectName: "help-section-" + modelData.index
                        Accessible.name: modelData.topic.title
                        focusPolicy: Qt.StrongFocus
                        onClicked: help.showSection(modelData.index)
                        Keys.onReturnPressed: clicked()
                        Keys.onEnterPressed: clicked()
                        Keys.onUpPressed: guideItems.itemAt(index - 1)?.forceActiveFocus()
                        Keys.onDownPressed: guideItems.itemAt(index + 1)?.forceActiveFocus()
                        contentItem: HelpText {
                            text: sectionButton.modelData.topic.navigation || sectionButton.modelData.topic.title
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
                visible: help.guideResults.length > 0
                property WheelMomentum wheel: WheelMomentum {
                    view: guideScroll.contentItem
                    reduceMotion: help.shell.reduceMotion
                }
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                implicitWidth: 0
                implicitHeight: 0
                contentWidth: availableWidth
                contentHeight: guidePage.implicitHeight
                ColumnLayout {
                    id: guidePage
                    width: guideScroll.availableWidth
                    height: implicitHeight
                    spacing: 12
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
                            x: 10
                            y: 10
                            width: Math.max(0, parent.width - 20)
                            height: implicitHeight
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
