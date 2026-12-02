import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import RelayGrid 1.0

Item {
    id: wall

    required property var shell
    property string inputFor: ""
    property var activeWorkerRoster: null
    property bool showShortcutHints: true
    readonly property bool inputActive: !!grid.currentItem?.terminalFocused
    property var frames: ({})
    property var frameOrder: []
    readonly property bool newestFirst: shell.terminalNewestFirst
    property real beforeSortOffset: -1
    onNewestFirstChanged: Qt.callLater(() => {
        synchronize()
        if (!newestFirst && beforeSortOffset >= 0) {
            grid.forceLayout()
            grid.contentY = grid.originY + Math.min(beforeSortOffset, Math.max(0, grid.contentHeight - grid.height))
            beforeSortOffset = -1
        }
    })

    function toggleNewest() {
        grid.stopWheelMomentum()
        if (!newestFirst)
            beforeSortOffset = Math.max(0, grid.contentY - grid.originY)
        shell.toggleTerminalNewest()
    }
    readonly property bool runningOnly: shell.runningOnly
    onRunningOnlyChanged: Qt.callLater(synchronize)
    readonly property bool approvalsFirst: shell.approvalsFirst
    onApprovalsFirstChanged: Qt.callLater(synchronize)
    readonly property int columns: Math.max(1, Math.min(slots.count,
        Math.floor(grid.width / shell.terminalTileSize.minWidth)))
    readonly property int rows: Math.max(1, Math.ceil(slots.count / columns))

    signal selected(string id, bool navigateOnly)
    signal showGraph(string id)
    signal requestAgent()

    readonly property bool toolbarFocused: shell.focusWithin(viewToolbar)
    readonly property bool viewMenuOpen: terminalFilters.menuOpen || layoutMenu.visible

    function focusFilters() {
        terminalFilters.forceActiveFocus(Qt.ShortcutFocusReason)
    }

    function openFilters() {
        terminalFilters.openMenu()
    }

    function openLayoutMenu() {
        layoutButton.forceActiveFocus(Qt.ShortcutFocusReason)
        layoutMenu.open()
    }

    function synchronize() {
        const sessions = shell.visibleSessions.slice()
        if (newestFirst || approvalsFirst) {
            sessions.sort((a, b) => {
                const priority = approvalsFirst ? Number(!!b.approval) - Number(!!a.approval) : 0
                return priority || (newestFirst ? (b.createdAt || 0) - (a.createdAt || 0) : 0)
            })
        }
        const wanted = sessions.map(node => node.id)
        for (let i = slots.count - 1; i >= 0; --i)
            if (!wanted.includes(slots.get(i).nodeKey))
                slots.remove(i)
        for (let i = 0; i < wanted.length; ++i) {
            if (i < slots.count && slots.get(i).nodeKey === wanted[i])
                continue
            let existing = i + 1
            while (existing < slots.count && slots.get(existing).nodeKey !== wanted[i])
                ++existing
            if (existing < slots.count)
                slots.move(existing, i, 1)
            else
                slots.insert(i, {nodeKey: wanted[i]})
        }
        const wantedIds = new Set(shell.liveAgents.map(node => node.id))
        if (frameOrder.some(id => !wantedIds.has(id))) {
            frameOrder = frameOrder.filter(id => wantedIds.has(id))
            const updated = ({})
            for (const id of frameOrder)
                updated[id] = frames[id]
            frames = updated
        }
        if (inputFor && !wanted.includes(inputFor))
            inputFor = ""
        if (visible)
            Qt.callLater(refresh)
    }

    function selectTile(id) {
        inputFor = ""
        for (let i = 0; i < slots.count; ++i) {
            if (slots.get(i).nodeKey === id) {
                grid.currentIndex = i
                grid.stopWheelMomentum()
                grid.positionViewAtIndex(i, GridView.Contain)
                grid.forceActiveFocus()
                return
            }
        }
    }

    function focusAgent(id) {
        for (let i = 0; i < slots.count; ++i) {
            if (slots.get(i).nodeKey === id) {
                grid.currentIndex = i
                grid.stopWheelMomentum()
                grid.positionViewAtIndex(i, GridView.Contain)
                if (inputFor !== id) {
                    inputFor = id
                } else {
                    const tile = grid.itemAtIndex(i)
                    if (tile)
                        tile.activate(true)
                }
                return
            }
        }
    }

    function openAgent(id) {
        if (shell.agent(id)?.pane)
            focusAgent(id)
        else
            backend.focusTerminal(id, frames[id]?.windowAddress || "")
    }

    function refresh() {
        if (!visible || !shell.updatingPreviews || !grid.width || !slots.count)
            return
        const offset = Math.max(0, grid.contentY - grid.originY)
        const first = Math.floor(offset / grid.cellHeight) * columns
        const last = Math.min(slots.count, Math.ceil((offset + grid.height) / grid.cellHeight) * columns)
        const ids = []
        for (let i = first; i < last; ++i) {
            if (!grid.itemAtIndex(i)?.liveInput)
                ids.push(slots.get(i).nodeKey)
        }
        backend.requestTerminalFrames(ids, "wall", ids.filter(id => frames[id] === undefined))
    }

    Component.onCompleted: synchronize()
    onVisibleChanged: {
        if (visible)
            Qt.callLater(refresh)
        else {
            inputFor = ""
            if (activeWorkerRoster)
                activeWorkerRoster.close()
        }
    }

    Connections {
        target: backend
        function onAgentsChanged() { wall.synchronize() }
        function onTerminalFramesReady(result) {
            if (!wall.visible)
                return
            const changed = Object.keys(result)
            const changedIds = new Set(changed)
            const retained = wall.frameOrder.filter(id => !changedIds.has(id)).concat(changed).slice(-32)
            const updated = ({})
            for (const id of retained)
                updated[id] = changedIds.has(id) ? result[id] : wall.frames[id]
            wall.frameOrder = retained
            wall.frames = updated
        }
    }

    Timer {
        interval: 1250
        running: wall.visible && wall.shell.updatingPreviews && slots.count > 0
        repeat: true
        triggeredOnStart: true
        onRunningChanged: if (!running) backend.requestTerminalFrames([], "wall")
        onTriggered: wall.refresh()
    }

    Timer {
        id: viewportRefresh
        interval: 75
        onTriggered: wall.refresh()
    }

    ListModel { id: slots }

    component DeckLabel: Text {
        color: wall.shell.ink
        textFormat: Text.PlainText
        font.family: wall.shell.mono
        font.pixelSize: 12
        elide: Text.ElideRight
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 18
        spacing: 14

        RowLayout {
            id: viewToolbar
            Layout.fillWidth: true
            spacing: 12
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 5
                DeckLabel {
                    text: qsTr("TERMINALS")
                    font.pixelSize: 21
                    font.bold: true
                    font.letterSpacing: 3
                }
                DeckLabel {
                    Layout.fillWidth: true
                    text: wall.showShortcutHints
                        ? qsTr("Ctrl+Tab to select · Return to open · Shift+wheel for terminal history")
                        : qsTr("Select a tile to type. Other panes keep updating.")
                    color: wall.shell.muted
                }
            }
            ApprovalButton {
                objectName: "terminal-approval-queue"
                shell: wall.shell
                queue: true
                visible: count > 0
                count: wall.shell.pendingApprovals.length
                Layout.alignment: Qt.AlignVCenter
                onClicked: wall.shell.openApprovalQueue()
            }
            SessionFilters {
                id: terminalFilters
                objectName: "terminal-session-filters"
                Layout.alignment: Qt.AlignVCenter
                shell: wall.shell
            }
            BulkActionButton {
                objectName: "terminal-bulk-action"
                shell: wall.shell
                Layout.alignment: Qt.AlignVCenter
                enabled: backend.agents.length > 0 || backend.hiddenWorkerCount > 0
            }

            ViewButton {
                id: layoutButton
                objectName: "terminal-layout-menu"
                Layout.alignment: Qt.AlignVCenter
                shell: wall.shell
                text: qsTr("Layout")
                Accessible.name: qsTr("Terminal layout · %1").arg(wall.shell.terminalTileSize.name)
                selected: layoutMenu.opened
                onClicked: wall.openLayoutMenu()
                ToolTip.visible: hovered && !layoutMenu.opened
                ToolTip.text: wall.shell.terminalTileSize.name
                contentItem: RowLayout {
                    spacing: 6
                    Grid {
                        columns: 2
                        spacing: 2
                        Layout.alignment: Qt.AlignVCenter
                        Repeater {
                            model: 4
                            Rectangle {
                                required property int index
                                width: 5
                                height: 4
                                color: index === 0 ? wall.shell.cyan : "transparent"
                                border.color: wall.shell.cyan
                            }
                        }
                    }
                    DeckLabel { text: layoutButton.text; Layout.alignment: Qt.AlignVCenter }
                    DeckLabel { text: "▾"; color: wall.shell.cyan; Layout.alignment: Qt.AlignVCenter }
                }

                Popup {
                    id: layoutMenu
                    objectName: "terminal-layout-popup"
                    x: layoutButton.width - width
                    y: layoutButton.height + 6
                    width: 162
                    padding: 5
                    focus: true
                    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
                    background: Rectangle {
                        color: wall.shell.panel
                        border.color: wall.shell.line
                        radius: wall.shell.radius
                    }
                    onOpened: {
                        const index = wall.shell.terminalDensities.findIndex(size => size.id === wall.shell.terminalDensity)
                        layoutChoices.itemAt(Math.max(0, index))?.forceActiveFocus()
                    }
                    contentItem: ColumnLayout {
                        spacing: 3
                        Repeater {
                            id: layoutChoices
                            model: wall.shell.terminalDensities
                            ViewButton {
                                required property var modelData
                                objectName: "terminal-layout-" + modelData.id
                                shell: wall.shell
                                Layout.fillWidth: true
                                text: modelData.name
                                toggle: true
                                selected: wall.shell.terminalDensity === modelData.id
                                onClicked: {
                                    wall.shell.terminalDensity = modelData.id
                                    layoutMenu.close()
                                    layoutButton.forceActiveFocus()
                                }
                            }
                        }
                    }
                }
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            GridView {
                id: grid
                objectName: "terminal-wall-grid"
                anchors.fill: parent
                anchors.rightMargin: scrollBar.visible ? scrollBar.width + 4 : 0
                cellWidth: Math.max(1, Math.floor(width / wall.columns))
                cellHeight: Math.max(wall.shell.terminalTileSize.minHeight, Math.floor(height / wall.rows))
                model: slots
                clip: true
                keyNavigationEnabled: false
                highlightFollowsCurrentItem: false
                cacheBuffer: cellHeight
                boundsBehavior: Flickable.StopAtBounds
                maximumFlickVelocity: 4600
                flickDeceleration: 1350
                Component.onCompleted: {
                    // Older Qt versions already support mouse dragging and lack this property.
                    if ("acceptedButtons" in grid)
                        grid.acceptedButtons = Qt.LeftButton | Qt.MiddleButton
                }
                WheelMomentum { id: wheel; view: grid; reduceMotion: wall.shell.reduceMotion }
                function stopWheelMomentum() { wheel.stopWheelMomentum() }

                ScrollBar.vertical: ScrollBar {
                    id: scrollBar
                    objectName: "terminal-wall-scrollbar"
                    parent: grid.parent
                    anchors.left: grid.right
                    anchors.leftMargin: 4
                    anchors.top: grid.top
                    anchors.bottom: grid.bottom
                    width: 14
                    // Keep the gutter stable when resizing changes the column count.
                    visible: slots.count > 0
                    policy: ScrollBar.AlwaysOn
                    hoverEnabled: true
                    minimumSize: 0.06
                    padding: 2
                    onPressedChanged: if (pressed) grid.stopWheelMomentum()
                    background: Rectangle {
                        radius: 4
                        color: scrollBar.size < 1 ? wall.shell.panel : "transparent"
                    }
                    contentItem: Rectangle {
                        implicitWidth: 10
                        radius: width / 2
                        visible: scrollBar.size < 1
                        color: scrollBar.pressed ? wall.shell.accent
                            : scrollBar.hovered ? wall.shell.cyan : wall.shell.line
                    }
                    WheelHandler {
                        target: null
                        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                        acceptedModifiers: Qt.NoModifier
                        onWheel: event => wheel.scrollWheel(event)
                    }
                }
                onMovementEnded: wall.refresh()
                onContentYChanged: if (wall.visible) viewportRefresh.restart()
                onWidthChanged: Qt.callLater(wall.refresh)
                onHeightChanged: Qt.callLater(wall.refresh)

                delegate: Rectangle {
                    id: tile
                    required property string nodeKey
                    required property int index
                    objectName: "terminal-tile-" + nodeKey
                    property var node: wall.shell.agent(nodeKey)
                    readonly property bool focused: wall.shell.selected === nodeKey
                    readonly property bool wantsInput: attachable && wall.visible && wall.inputFor === nodeKey
                    readonly property bool attachable: !!node?.pane
                    readonly property bool privateSession: !!node?.privateSession
                    readonly property bool saved: node?.avatar !== undefined && !privateSession
                    readonly property var workers: wall.shell.workersFor(nodeKey)
                    readonly property var frame: wall.frames[nodeKey]
                    readonly property bool hasWindow: frame !== undefined && backend.hasWindowFrame(nodeKey)
                    readonly property bool liveInput: surface.connected
                    readonly property bool terminalFocused: surface.connected && surface.activeFocus
                    property bool attempted: false

                    width: grid.cellWidth - 12
                    height: grid.cellHeight - 12
                    color: wall.shell.terminalBackground
                    border.color: privateSession ? wall.shell.privacyColor
                        : saved ? tileAvatar.bodyColor
                        : focused ? wall.shell.accent : tileHover.hovered ? wall.shell.cyan : wall.shell.line
                    border.width: focused || saved ? 2 : 1
                    radius: wall.shell.cardRadius
                    Behavior on border.color { enabled: !wall.shell.reduceMotion; ColorAnimation { duration: 130 } }
                    ApprovalGlow {
                        objectName: "terminal-approval-glow-" + tile.nodeKey
                        anchors.fill: parent
                        shell: wall.shell
                        pending: !!tile.node?.approval
                        z: 1
                    }
                    HoverHandler { id: tileHover }

                    function focusWindow() {
                        backend.focusTerminal(nodeKey, frame?.windowAddress || "")
                    }

                    function showFrame() {
                        if (!surface.connected && !backend.renderWindowFrame(nodeKey, surface))
                            surface.showSnapshot(typeof frame === "string" ? frame : "")
                    }

                    function activate(retry) {
                        if (!wantsInput || !attachable || backend.demo)
                            return
                        if (!surface.connected && (retry || !attempted)) {
                            attempted = true
                            surface.connectTarget(backend.terminalTarget(nodeKey))
                        }
                        if (surface.connected)
                            surface.forceActiveFocus()
                    }

                    function updateMode() {
                        if (wantsInput)
                            activate(false)
                        else {
                            attempted = false
                            if (surface.connected)
                                surface.detach()
                            showFrame()
                        }
                    }

                    Component.onCompleted: updateMode()
                    onWantsInputChanged: if (surface) updateMode()
                    onFrameChanged: if (surface) showFrame()

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 2
                        spacing: 0

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: wall.shell.showCreatedTimes ? 66 : 54
                            color: tile.privateSession ? wall.shell.privacyPanel
                                : tile.saved ? Qt.tint(tile.focused ? wall.shell.selection : wall.shell.panel,
                                                      Qt.alpha(tileAvatar.bodyColor, tile.focused || tileHover.hovered ? 0.34 : 0.23))
                                : tile.focused ? wall.shell.selection : tileHover.hovered ? wall.shell.surface : wall.shell.panel
                            Behavior on color { enabled: !wall.shell.reduceMotion; ColorAnimation { duration: 130 } }
                            Rectangle {
                                width: 3
                                height: parent.height
                                color: tile.saved ? tileAvatar.bodyColor : tile.focused ? wall.shell.accent : wall.shell.line
                            }
                            SessionCardStyle {
                                anchors.fill: parent
                                appearance: wall.shell.cardStyle
                                ink: tile.privateSession ? wall.shell.privacyColor : wall.shell.cyan
                                rule: wall.shell.line
                                terminalHeader: true
                            }
                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 14
                                anchors.rightMargin: 9
                                spacing: 10
                                Rectangle {
                                    Layout.preferredWidth: 33
                                    Layout.preferredHeight: 25
                                    color: tile.focused ? "#49301f" : "#27222e"
                                    border.color: tile.focused ? "#875634" : wall.shell.line
                                    DeckLabel {
                                        anchors.centerIn: parent
                                        text: String(tile.index + 1).padStart(2, "0")
                                        color: tile.focused ? wall.shell.accent : wall.shell.cyan
                                        font.bold: true
                                    }
                                }
                                AgentAvatar {
                                    id: tileAvatar
                                    shell: wall.shell
                                    visible: tile.saved
                                    character: tile.node?.avatar ?? 0
                                    size: 30
                                }
                                PixelBadge {
                                    provider: tile.node?.provider || ""
                                    visible: tile.node?.avatar === undefined && provider.length > 0
                                    ink: wall.shell.cyan
                                }
                                ColumnLayout {
                                    spacing: 3
                                    Layout.fillWidth: true
                                    DeckLabel {
                                        Layout.fillWidth: true
                                        text: wall.shell.titleFor(tile.node)
                                        font.pixelSize: wall.shell.cardStyle === "arcade" ? 16 : 14
                                        font.bold: true
                                    }
                                    DeckLabel {
                                        Layout.fillWidth: true
                                        text: tile.node ? [tile.node.name, tile.node.project].filter(Boolean).join(" / ") : ""
                                        color: wall.shell.muted
                                        font.pixelSize: 10
                                    }
                                    DeckLabel {
                                        Layout.fillWidth: true
                                        visible: wall.shell.showCreatedTimes
                                        text: wall.shell.createdLabel(tile.node)
                                        color: wall.shell.muted
                                        font.pixelSize: 10
                                    }
                                }
                                ApprovalButton {
                                    objectName: "terminal-approval-" + tile.nodeKey
                                    visible: !!tile.node?.approval
                                    shell: wall.shell
                                    onClicked: wall.shell.reviewApproval(tile.nodeKey)
                                }
                                ActivityBadge {
                                    objectName: "terminal-activity-" + tile.nodeKey
                                    shell: wall.shell
                                    activity: tile.node?.activityState || ""
                                    compact: true
                                }
                                DeckLabel {
                                    visible: tile.privateSession || tile.width >= 430
                                    text: tile.privateSession ? qsTr("◈ PRIVATE") : surface.connected ? qsTr("INPUT")
                                        : tile.attachable ? qsTr("PANE") : tile.hasWindow ? qsTr("WINDOW") : qsTr("EXTERNAL")
                                    color: tile.privateSession ? wall.shell.privacyColor : surface.connected ? wall.shell.accent : wall.shell.muted
                                    font.pixelSize: 10
                                }
                                ToolButton {
                                    id: workersButton
                                    objectName: "terminal-workers-" + tile.nodeKey
                                    visible: tile.workers.length > 0
                                    hoverEnabled: true
                                    leftPadding: 6
                                    rightPadding: 6
                                    Accessible.name: qsTr("%1 workers").arg(tile.workers.length)
                                    ToolTip.visible: hovered && !workerRoster.visible
                                    ToolTip.text: qsTr("View workers")
                                    onClicked: workerRoster.open()
                                    contentItem: RowLayout {
                                        spacing: 4
                                        PixelBadge {
                                            role: "worker"
                                            ink: wall.shell.workerColor
                                            animated: !wall.shell.reduceMotion
                                                && tile.workers.some(worker => worker.workerState === "working")
                                        }
                                        DeckLabel { text: tile.workers.length; color: wall.shell.workerColor }
                                    }
                                    background: Rectangle {
                                        color: workerRoster.visible || workersButton.hovered ? wall.shell.surface : wall.shell.panel
                                        border.color: workerRoster.visible || workersButton.activeFocus
                                            ? wall.shell.workerColor : wall.shell.line
                                    }
                                    Popup {
                                        id: workerRoster
                                        objectName: "terminal-worker-roster-" + tile.nodeKey
                                        x: workersButton.width - width
                                        y: workersButton.height + 5
                                        width: 295
                                        padding: 9
                                        margins: 8
                                        focus: true
                                        function openWorker(id) {
                                            close()
                                            wall.showGraph(id)
                                        }
                                        onOpened: wall.activeWorkerRoster = workerRoster
                                        onClosed: if (wall.activeWorkerRoster === workerRoster) wall.activeWorkerRoster = null
                                        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
                                        background: Rectangle {
                                            color: wall.shell.panel
                                            border.color: wall.shell.line
                                        }
                                        contentItem: ColumnLayout {
                                            spacing: 6
                                            DeckLabel {
                                                Layout.fillWidth: true
                                                text: qsTr("Workers for %1").arg(wall.shell.titleFor(tile.node))
                                                color: wall.shell.workerColor
                                                font.bold: true
                                            }
                                            ListView {
                                                Layout.fillWidth: true
                                                Layout.preferredHeight: Math.min(225, tile.workers.length * 43)
                                                clip: true
                                                spacing: 3
                                                model: workerRoster.visible ? tile.workers : []
                                                ScrollBar.vertical: ScrollBar {}
                                                delegate: ItemDelegate {
                                                    id: workerEntry
                                                    required property var modelData
                                                    objectName: "terminal-worker-item-" + modelData.id
                                                    width: ListView.view.width
                                                    height: 40
                                                    onClicked: workerRoster.openWorker(modelData.id)
                                                    background: Rectangle {
                                                        color: workerEntry.hovered ? wall.shell.surface : wall.shell.workspace
                                                        border.color: workerEntry.hovered || workerEntry.activeFocus
                                                            ? wall.shell.workerColor : wall.shell.line
                                                    }
                                                    contentItem: RowLayout {
                                                        spacing: 7
                                                        PixelBadge {
                                                            role: "worker"
                                                            ink: wall.shell.workerColor
                                                            animated: workerEntry.modelData.workerState === "working" && !wall.shell.reduceMotion
                                                        }
                                                        DeckLabel {
                                                            Layout.fillWidth: true
                                                            text: wall.shell.titleFor(workerEntry.modelData)
                                                        }
                                                        ActivityBadge {
                                                            shell: wall.shell
                                                            activity: workerEntry.modelData.workerState || ""
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                                ToolButton {
                                    id: openButton
                                    text: tile.attachable ? "↗" : qsTr("Open ↗")
                                    hoverEnabled: true
                                    background: Rectangle {
                                        color: openButton.down ? wall.shell.selection
                                            : openButton.hovered ? wall.shell.surface : "transparent"
                                        border.color: openButton.hovered || openButton.activeFocus ? wall.shell.accent : "transparent"
                                        radius: 3
                                        Behavior on color { enabled: !wall.shell.reduceMotion; ColorAnimation { duration: 120 } }
                                    }
                                    Accessible.name: tile.attachable ? qsTr("Open in session graph") : qsTr("Focus original terminal")
                                    onClicked: {
                                        if (tile.attachable)
                                            wall.showGraph(tile.nodeKey)
                                        else
                                            tile.focusWindow()
                                    }
                                }
                            }
                        }

                        Item {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true

                            TerminalSurface {
                                id: surface
                                objectName: "wall-preview-" + tile.nodeKey
                                anchors.fill: parent
                                foreground: wall.shell.ink
                                background: wall.shell.terminalBackground
                                ansiColors: desktopPalette.terminalColors
                                wheelScrollsParent: true
                                enabled: tile.wantsInput && connected
                                onConnectedChanged: if (!connected) Qt.callLater(tile.showFrame)
                            }

                            MouseArea {
                                id: previewClick
                                anchors.fill: parent
                                z: 2
                                hoverEnabled: true
                                visible: !surface.connected
                                cursorShape: tile.attachable && !backend.demo ? Qt.IBeamCursor : Qt.ArrowCursor
                                ToolTip.visible: containsMouse && !!tile.frame?.previewDetail
                                ToolTip.text: tile.frame?.previewDetail || ""
                                onClicked: wall.selected(tile.nodeKey, !tile.attachable)
                            }

                            DeckLabel {
                                anchors.centerIn: parent
                                width: Math.min(implicitWidth, parent.width - 28)
                                horizontalAlignment: Text.AlignHCenter
                                visible: !surface.connected && !tile.hasWindow && (typeof tile.frame !== "string" || !tile.frame.trim())
                                text: tile.privateSession ? qsTr("Private session · use Open")
                                      : !tile.attachable
                                      ? tile.frame === undefined ? qsTr("Finding terminal window…")
                                        : tile.frame?.previewError === "permission"
                                          ? qsTr("Screen Recording needed · Find → Enable window previews")
                                        : tile.frame?.previewError === "capture"
                                          ? qsTr("Window capture failed · use Open")
                                        : tile.frame?.previewError === "match"
                                          ? qsTr("Couldn’t identify the terminal window")
                                        : tile.frame?.previewError === "process"
                                          ? qsTr("Waiting for session discovery…")
                                        : tile.frame?.previewError === "desktop"
                                          ? qsTr("Waiting for Hyprland…")
                                        : qsTr("Window preview unavailable · use Open")
                                      : tile.frame === false ? qsTr("Pane unavailable · click to reconnect")
                                      : typeof tile.frame === "string" ? qsTr("Pane is blank · click to attach") : qsTr("Reading terminal…")
                                color: wall.shell.muted
                            }
                        }
                    }
                }
            }
        }

        DeckLabel {
            Layout.alignment: Qt.AlignHCenter
            visible: slots.count === 0
            text: wall.shell.liveAgents.length ? qsTr("No sessions match the filters.") : qsTr("No agent sessions are running.")
            color: wall.shell.muted
        }
        Button {
            Layout.alignment: Qt.AlignHCenter
            visible: slots.count === 0 && (wall.shell.liveAgents.length > 0 || !backend.demo)
            text: wall.shell.liveAgents.length ? qsTr("Clear Filters") : qsTr("Start an agent")
            onClicked: wall.shell.liveAgents.length ? wall.shell.clearSessionFilters() : wall.requestAgent()
        }
    }
}
