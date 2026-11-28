import QtQuick
import QtCore
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Templates as T
import QtQuick.Layouts
import RelayGrid 1.0

ApplicationWindow {
    id: app
    width: 1360
    height: 810
    minimumWidth: 860
    minimumHeight: 580
    visible: true
    title: "RelayGrid"
    color: app.workspace
    Material.theme: Material.Dark
    Material.accent: app.accent
    Material.foreground: app.ink
    Material.background: app.panel
    Material.roundedScale: app.radius

    readonly property var relayGridTheme: ({
        id: "relaygrid", name: qsTr("RelayGrid"), effect: "scanline",
        accent: "#ffab66", ink: "#f0e9e2", muted: "#b2a6b1", line: "#50434f",
        panel: "#1b171e", workspace: "#100e14", surface: "#28212c", selection: "#35251f",
        cyan: "#baacee", terminal: "#101014", worker: "#c5adff", live: "#9acda9"
    })
    readonly property var themes: [
        relayGridTheme,
        Object.assign({}, relayGridTheme, {
            id: "relaygrid-particles", name: qsTr("RelayGrid Particles"), effect: "relaygrid-particles"
        }),
        { id: "aurora", name: qsTr("Aurora"), effect: "aurora",
          accent: "#68e6d0", ink: "#e2f5f6", muted: "#a0bbc9", line: "#305365",
          panel: "#13252e", workspace: "#0b151d", surface: "#1e3740", selection: "#21443f",
          cyan: "#a1aaff", terminal: "#0b181e", worker: "#c4aeff", live: "#85e4b5" },
        { id: "blueprint", name: qsTr("Blueprint"), effect: "blueprint",
          accent: "#8ecdff", ink: "#e4efff", muted: "#a2b8d7", line: "#37547c",
          panel: "#17273f", workspace: "#0b172b", surface: "#233a57", selection: "#263f64",
          cyan: "#9be4ff", terminal: "#0e1b30", worker: "#d0beff", live: "#8de4c1" },
        { id: "ember", name: qsTr("Ember"), effect: "ember",
          accent: "#ff9266", ink: "#fff0e8", muted: "#d2aba0", line: "#643d42",
          panel: "#291c22", workspace: "#180f15", surface: "#42292e", selection: "#4a2a27",
          cyan: "#f3a3bf", terminal: "#1a1218", worker: "#efa9cf", live: "#bed6a1" }
    ]
    readonly property var activeTheme: themes.find(theme => theme.id === preferences.themeId) || themes[0]
    readonly property color accent: activeTheme.accent
    readonly property color ink: activeTheme.ink
    readonly property color muted: activeTheme.muted
    readonly property color line: activeTheme.line
    readonly property color panel: activeTheme.panel
    readonly property color workspace: activeTheme.workspace
    readonly property color surface: activeTheme.surface
    readonly property color selection: activeTheme.selection
    readonly property color cyan: activeTheme.cyan
    readonly property color terminalBackground: activeTheme.terminal
    readonly property int radius: 0
    readonly property string mono: "monospace"
    property int workspaceMode: 0
    property string actionNode: ""
    property string selected: backend.demo ? "demo-b" : ""
    property string connectFrom: ""
    property string contextFrom: backend.demo ? "demo-a" : ""
    property var positions: ({})
    property var nodeIndex: ({})
    property real signalPhase: 0
    readonly property bool working: backend.agents.some(node => node.workerState === "working")
    readonly property bool reduceMotion: desktopPalette.reduceMotion === true
    property real zoom: 1
    property real panX: 0
    property real panY: 0
    property real terminalFraction: 0.56
    property int view: 0
    property string activity: ""
    property string terminalHistory: ""
    readonly property bool canDelegate: !backend.demo && agent(selected)?.provider === "codex"
                                        && !agent(selected)?.kind && !agent(selected)?.privateSession
    readonly property string workerTestTask: qsTr("Read the project README or list the top-level files if there is no README. Report the repository name and one thing it does. Do not change files.")
    readonly property int workerCount: backend.agents.filter(node => node.kind === "worker").length
    readonly property color workerColor: activeTheme.worker
    readonly property color liveColor: activeTheme.live
    readonly property color privacyColor: activeTheme.id === "aurora" ? "#ffa6e3" : "#83edd6"
    readonly property color danger: "#ff8e9c"
    readonly property color privacyPanel: activeTheme.id === "aurora" ? "#392238" : "#122c2c"
    property bool initialFit: false
    property bool fitOnResize: true
    property int arrangementIndex: -1
    property bool previousCleanRouting: false
    property bool graphNewestFirst: false
    property var beforeNewestCamera: null
    readonly property bool cleanRouting: preferences.cleanRouting && !graphNewestFirst
    onCleanRoutingChanged: cables.requestPaint()
    readonly property var arrangements: [
        { id: "map", label: qsTr("Map") },
        { id: "list", label: qsTr("List") },
        { id: "activity", label: qsTr("Activity") },
        { id: "project", label: qsTr("Projects") }
    ]
    property bool attemptedAttach: false
    property point cursor: Qt.point(0, 0)

    readonly property var liveAgents: backend.agents.filter(node => !node.kind)
    readonly property var pendingApprovals: liveAgents.filter(node => !!node.approval)

    property real approvalPhase: 0.5
    SequentialAnimation on approvalPhase {
        running: app.visible && app.pendingApprovals.length > 0 && !app.reduceMotion
        loops: Animation.Infinite
        NumberAnimation { from: 0.5; to: 0; duration: 240; easing.type: Easing.OutCubic }
        PauseAnimation { duration: 440 }
        NumberAnimation { from: 0; to: 1; duration: 400; easing.type: Easing.InOutCubic }
        PauseAnimation { duration: 440 }
        NumberAnimation { from: 1; to: 0.5; duration: 240; easing.type: Easing.InCubic }
        onStopped: app.approvalPhase = 0.5
    }

    function reviewApproval(id) {
        const request = agent(id)?.approval
        if (!request)
            return
        approvalReview.sessionId = id
        approvalReview.request = request
        approvalReview.open()
    }

    function openApprovalQueue() {
        approvalQueue.open()
    }

    function revealApproval(id) {
        connectFrom = ""
        if (!visibleSessions.some(node => node.id === id))
            runningOnly = false
        Qt.callLater(() => {
            selectAgent(id, true)
            if (workspaceMode === 0)
                revealAgent(id)
        })
    }

    readonly property var visibleSessions: runningOnly ? liveAgents.filter(node =>
        node.activityState === "working" || node.activityState === "cpu-active") : liveAgents
    readonly property var graphAgents: {
        const sessions = new Set(visibleSessions.map(node => node.id))
        return backend.agents.filter(node => {
            if (!node.kind)
                return sessions.has(node.id)
            if (hideDoneWorkers && node.workerState === "done")
                return false
            if (!runningOnly)
                return true
            let parent = agent(node.parent)
            const seen = new Set()
            while (parent?.kind && !seen.has(parent.id)) {
                seen.add(parent.id)
                parent = agent(parent.parent)
            }
            return !!parent && sessions.has(parent.id)
        })
    }
    readonly property var switchAgents: liveAgents.length ? liveAgents : backend.agents
    readonly property var connectedProviders: {
        const providers = new Map()
        for (const node of liveAgents) {
            if (!node.privateSession && node.provider && !providers.has(node.provider))
                providers.set(node.provider, node.name)
        }
        return Array.from(providers, ([id, name]) => ({ id, name }))
    }

    function usageWindow(minutes) {
        if (minutes % 1440 === 0)
            return qsTr("%1d").arg(minutes / 1440)
        if (minutes % 60 === 0)
            return qsTr("%1h").arg(minutes / 60)
        return qsTr("%1m").arg(minutes)
    }

    readonly property bool modalOpen: wall.activeWorkerRoster?.visible === true || themePicker.visible || paletteDialog.visible || renameDialog.visible
                                      || closeDialog.visible || launchDialog.visible || delegateDialog.visible
                                      || controlsDialog.visible || bulkDialog.visible || approvalQueue.visible || approvalReview.visible || cardMenu.visible || trackDialog.visible || privateDialog.visible
    property var standaloneFrame
    property string terminalAgent: ""
    property bool loadingDraft: false
    property var pendingContext: null
    property string recentAgent: ""

    function setWorkspace(mode) {
        if (mode === workspaceMode)
            return
        if (mode === 1) {
            detachTerminal()
        }
        workspaceMode = mode
        if (mode === 0) {
            Qt.callLater(() => {
                if (workspaceMode === 0 && view === 0 && selected && terminalAgent !== selected)
                    showTerminal()
            })
        }
    }

    function fromWall(id) {
        setWorkspace(0)
        selectAgent(id)
        revealAgent(id)
    }

    function openSelected() {
        if (workspaceMode === 1)
            wall.openAgent(selected)
        else if (!agent(selected)?.pane)
            focusSelectedWindow()
        else
            showTerminal()
    }

    function focusSelectedWindow() {
        if (selected)
            backend.focusTerminal(selected, standaloneFrame?.windowAddress || "")
    }

    function displayDraft(text) {
        loadingDraft = true
        draft.text = text
        loadingDraft = false
    }

    function selectContext(source, reload) {
        contextFrom = source
        const saved = backend.contextDraft(source, selected)
        const hasDraft = saved !== undefined && saved !== null
        displayDraft(hasDraft ? saved : "")
        if (source && !backend.busy && (reload || !hasDraft)) {
            pendingContext = { source, target: selected, saved }
            backend.capture(source)
        }
    }

    function revealAgent(id) {
        const node = agent(id)
        if (!node)
            return
        const p = point(id)
        const x = p.x * zoom + panX
        const y = p.y * zoom + panY
        if (x < 18 || x + 222 * zoom > board.width - 18
                || y < 43 || y + 110 * zoom > board.height - 75)
            setCamera(zoom, board.width / 2 - (p.x + 111) * zoom,
                      (board.height - 24) / 2 - (p.y + 55) * zoom, true)
    }

    function jumpTo(id) {
        if (modalOpen || !agent(id))
            return
        selectAgent(id, true)
        if (workspaceMode === 0)
            revealAgent(id)
    }

    function showTerminal() {
        if (!selected || agent(selected)?.kind)
            return
        view = 0
        if (terminalAgent !== selected || (!terminal.connected && !backend.demo))
            attachSelected()
        if (terminal.connected)
            terminal.forceActiveFocus()
    }

    readonly property var agentsById: {
        const index = ({})
        for (const node of backend.agents)
            index[node.id] = node
        return index
    }

    function agent(id) {
        return agentsById[id] || null
    }

    function titleFor(node) {
        return node ? (node.title || node.name || "") : ""
    }

    function canClose(node) {
        return !!node && !node.kind && !backend.busy
    }

    function showRename(id) {
        actionNode = id
        renameDialog.open()
    }

    function confirmClose(id) {
        if (!canClose(agent(id)))
            return
        actionNode = id
        closeDialog.open()
    }

    function workersFor(id) {
        if (!id)
            return []
        return backend.agents.filter(node => node.parent === id && (!hideDoneWorkers || node.workerState !== "done"))
    }

    function showWorkers(id) {
        if (!agent(id))
            return
        connectFrom = ""
        setWorkspace(0)
        if (selected !== id)
            selectAgent(id)
        view = 4
    }

    function syncGraphNodes() {
        const ids = graphAgents.map(node => node.id)
        for (let index = graphNodes.count - 1; index >= 0; --index) {
            if (!ids.includes(graphNodes.get(index).nodeKey))
                graphNodes.remove(index)
        }
        const indices = ({})
        for (let index = 0; index < graphNodes.count; ++index)
            indices[graphNodes.get(index).nodeKey] = index
        for (const id of ids) {
            if (indices[id] === undefined) {
                indices[id] = graphNodes.count
                graphNodes.append({nodeKey: id})
            }
        }
        nodeIndex = indices
    }

    function port(id, outgoing) {
        const index = nodeIndex[id]
        const card = index === undefined ? null : cards.itemAt(index)
        if (card)
            return card.mapToItem(graphLayer, outgoing ? 222 : 0, 55)
        const p = point(id)
        return Qt.point(p.x + (outgoing ? 222 : 0), p.y + 55)
    }

    function point(id) {
        const node = agent(id)
        return positions[id] || (node ? Qt.point(node.x, node.y) : Qt.point(0, 0))
    }

    function finishDrag(id, x, y) {
        const update = Object.assign({}, positions)
        delete update[id]
        backend.place(id, x, y)
        positions = update
    }

    function detachTerminal() {
        terminalAgent = ""
        attemptedAttach = false
        terminal.detach()
    }

    function attachSelected() {
        detachTerminal()
        if (backend.demo) {
            terminalAgent = selected
            terminal.preview()
        } else if (selected && agent(selected)?.pane) {
            attemptedAttach = terminal.connectTarget(backend.terminalTarget(selected))
            if (attemptedAttach)
                terminalAgent = selected
        }
    }

    function selectAgent(id, navigateOnly) {
        const node = agent(id)
        if (!node)
            return
        const source = connectFrom && connectFrom !== id ? connectFrom : ""
        if (selected !== id) {
            if (selected && !agent(selected)?.kind)
                recentAgent = selected
            contextFrom = ""
            app.displayDraft("")
            terminalHistory = ""
            standaloneFrame = undefined
            activity = ""
            selected = id
        }
        if (workspaceMode === 1 && (source || node.kind))
            setWorkspace(0)
        if (workspaceMode === 1) {
            if (navigateOnly)
                wall.selectTile(id)
            else
                wall.focusAgent(id)
            return
        }
        if (source && node.privateSession)
            connectFrom = ""
        if (source && !node.privateSession) {
            if (terminalAgent !== id)
                detachTerminal()
            connectFrom = ""
            backend.link(source, id)
            selectContext(source, false)
            view = 1
            return
        }
        if (node.kind) {
            detachTerminal()
            view = 2
            backend.inspectThread(id)
        } else if (navigateOnly) {
            detachTerminal()
            attemptedAttach = true
            view = 0
            board.forceActiveFocus()
        } else {
            showTerminal()
        }
    }

    function cycleAgent(delta) {
        const nodes = switchAgents
        if (modalOpen || !nodes.length)
            return
        const index = nodes.findIndex(node => node.id === selected)
        jumpTo(nodes[(index < 0 ? (delta < 0 ? nodes.length - 1 : 0) : index + delta + nodes.length) % nodes.length].id)
    }

    function switchIndex(index) {
        if (index < switchAgents.length)
            jumpTo(switchAgents[index].id)
    }

    function armLink() {
        if (agent(selected)?.privateSession)
            return
        if (!selected) {
            paletteDialog.open()
            return
        }
        connectFrom = connectFrom === selected ? "" : selected
        board.forceActiveFocus()
    }

    function showHistory() {
        if (!agent(selected)?.pane || agent(selected)?.privateSession || backend.demo || backend.busy)
            return
        terminalHistory = ""
        view = 3
        backend.paneHistory(selected)
    }

    function useConsole() {
        if (!backend.demo && terminal.openCodexAgents()) {
            terminalAgent = ""
            view = 0
            attemptedAttach = true
            terminal.forceActiveFocus()
        }
    }

    readonly property bool timestampsRequired: workspaceMode === 0 ? graphNewestFirst : terminalNewestFirst
    readonly property bool showCreatedTimes: timestampsRequired || preferences.showCreatedTimes
    property alias runningOnly: preferences.runningOnly
    property alias hideDoneWorkers: preferences.hideDoneWorkers
    onRunningOnlyChanged: Qt.callLater(app.refreshGraphFilters)
    onHideDoneWorkersChanged: Qt.callLater(app.refreshGraphFilters)

    function refreshGraphFilters() {
        syncGraphNodes()
        frameGraph()
        cables.requestPaint()
    }

    function clearSessionFilters() {
        runningOnly = false
        hideDoneWorkers = false
    }

    property alias terminalNewestFirst: preferences.terminalNewestFirst

    function toggleCreatedTimes() {
        if (!timestampsRequired)
            preferences.showCreatedTimes = !preferences.showCreatedTimes
    }

    function toggleTerminalNewest() {
        terminalNewestFirst = !terminalNewestFirst
        if (!terminalNewestFirst)
            preferences.showCreatedTimes = false
    }

    function createdLabel(node) {
        return node?.createdAt > 0
            ? qsTr("Created %1").arg(new Date(node.createdAt * 1000).toLocaleString(Qt.locale(), Locale.ShortFormat))
            : qsTr("Creation time unknown")
    }

    Settings {
        id: preferences
        category: "Interface"
        property bool shortcutHints: true
        property string themeId: "relaygrid"
        property bool backgroundMotion: true
        property bool showCreatedTimes: false
        property bool terminalNewestFirst: false
        property bool runningOnly: false
        property bool hideDoneWorkers: false
        property bool cleanRouting: false
    }

    function paletteEntries(query) {
        const commands = [
            { name: qsTr("Change theme"), hint: "", run: () => themePicker.open(), enabled: true },
            { name: qsTr("Show terminal wall"), hint: "Alt+2", run: () => setWorkspace(1), enabled: true },
            { name: qsTr("Show session graph"), hint: "Alt+1", run: () => setWorkspace(0), enabled: true },
            { name: qsTr("Track running process"), hint: "Alt+I", run: () => trackDialog.open(), enabled: !backend.demo },
            { name: qsTr("Start an agent"), hint: "Alt+N", run: () => launchDialog.open(), enabled: !backend.demo },
            { name: qsTr("Start Private Codex"), hint: "Alt+P", run: () => privateDialog.open(), enabled: !backend.demo },
            { name: qsTr("Link selected agent"), hint: "Alt+L", run: armLink, enabled: !!selected && !agent(selected)?.privateSession },
            { name: qsTr("View workers"), hint: "Alt+W", run: () => showWorkers(selected), enabled: !!selected },
            { name: qsTr("Edit agent title"), hint: "Alt+E", run: () => showRename(selected), enabled: !!selected },
            { name: qsTr("Close agent"), hint: "Ctrl+Shift+W", run: () => confirmClose(selected), enabled: canClose(agent(selected)) },
            { name: qsTr("Fit the graph"), hint: "Alt+F", run: frameGraph, enabled: true },
            { name: qsTr("Bulk actions"), hint: "Ctrl+Shift+B", run: () => bulkDialog.open(), enabled: backend.agents.length > 0 },
            { name: qsTr("Clean Arrange"), hint: "", run: () => cleanArrange(), enabled: backend.agents.length > 0 },
            { name: qsTr("Cycle graph layout"), hint: "Alt+R", run: () => arrangeGraph(false), enabled: backend.agents.length > 0 },
            { name: qsTr("Reset graph layout"), hint: "", run: resetGraphLayout, enabled: backend.agents.length > 0 },
            { name: qsTr("Arrange by AI type"), hint: "Alt+G", run: () => arrangeGraph(true), enabled: backend.agents.length > 0 },
            { name: qsTr("Undo arrangement"), hint: "Alt+Shift+R", run: () => undoGraphLayout(), enabled: backend.canUndoArrange },
            { name: qsTr("Run a demo worker"), hint: "", run: () => backend.runDemoWorker(), enabled: backend.demo && !backend.demoWorkerRunning },
            { name: qsTr("Draft a worker test"), hint: "", run: () => { delegateDialog.open(); delegationTask.text = app.workerTestTask }, enabled: app.canDelegate },
            { name: qsTr("Delegate to a Codex worker"), hint: "Alt+D", run: () => delegateDialog.open(), enabled: app.canDelegate },
            { name: qsTr("Open Codex Agents"), hint: "", run: useConsole, enabled: !backend.demo },
            { name: preferences.shortcutHints ? qsTr("Hide shortcut hints") : qsTr("Show shortcut hints"),
                hint: "", run: () => { preferences.shortcutHints = !preferences.shortcutHints }, enabled: true },
            { name: qsTr("Refresh sessions"), hint: "", run: () => backend.refresh(), enabled: !backend.demo }
        ].filter(item => item.enabled)
        const nodes = backend.agents.map(node => ({
            name: titleFor(node),
            role: node.kind === "worker" ? "worker" : "session",
            provider: node.provider,
            hint: node.kind === "worker" ? qsTr("Worker · %1").arg(node.workerState) : [node.name, node.project].filter(Boolean).join(" / "),
            run: () => { selectAgent(node.id); revealAgent(node.id) }
        }))
        const terms = query.toLowerCase().trim()
        if (!terms)
            return [...nodes, ...commands]
        const words = terms.split(/\s+/)
        const score = item => {
            const name = item.name.toLowerCase()
            const text = name + " " + item.hint.toLowerCase()
            const tokens = text.split(/[^\p{L}\p{N}]+/u)
            if (!words.every(word => text.includes(word)))
                return -1
            return (name.startsWith(terms) ? 5 : 0)
                + words.reduce((total, word) => total + (tokens.some(token => token.startsWith(word)) ? 2 : 0), 0)
        }
        return [...nodes, ...commands].map(item => ({ item, rank: score(item) }))
            .filter(match => match.rank >= 0).sort((a, b) => b.rank - a.rank)
            .map(match => match.item)
    }

    function setCamera(scale, x, y, animated) {
        wheelCamera.stop()
        cameraMotion.stop()
        if (animated && !reduceMotion) {
            cameraZoom.to = scale
            cameraX.to = x
            cameraY.to = y
            cameraMotion.start()
        } else {
            zoom = scale
            panX = x
            panY = y
        }
    }

    function zoomAt(scale, x, y, animated) {
        fitOnResize = false
        const next = Math.max(0.035, Math.min(3, scale))
        setCamera(next, x - (x - panX) * next / zoom, y - (y - panY) * next / zoom, animated)
    }

    function queueWheelZoom(multiplier, x, y) {
        const base = wheelCamera.running ? wheelCamera.goal : zoom
        const next = Math.max(0.035, Math.min(3, base * multiplier))
        if (reduceMotion) {
            zoomAt(next, x, y, false)
            return
        }
        cameraMotion.stop()
        fitOnResize = false
        wheelCamera.anchor = Qt.point(x, y)
        wheelCamera.goal = next
        if (!wheelCamera.running)
            wheelCamera.start()
    }

    FrameAnimation {
        id: wheelCamera
        property real goal: 1
        property point anchor: Qt.point(0, 0)
        onTriggered: {
            const ratio = goal / app.zoom
            const complete = Math.abs(Math.log(ratio)) < 0.001
            const blend = 1 - Math.exp(-16 * Math.min(frameTime, 0.05))
            const scale = complete ? ratio : Math.pow(ratio, blend)
            app.panX = anchor.x - (anchor.x - app.panX) * scale
            app.panY = anchor.y - (anchor.y - app.panY) * scale
            app.zoom *= scale
            if (complete)
                stop()
        }
    }

    function zoomStep(multiplier) {
        const base = cameraMotion.running ? cameraZoom.to : zoom
        zoomAt(base * multiplier, board.width / 2, board.height / 2, true)
    }

    function toggleGraphNewest() {
        if (!graphNewestFirst) {
            beforeNewestCamera = { scale: zoom, x: panX, y: panY, fit: fitOnResize }
            graphNewestFirst = true
            backend.setNewestLayout(true)
            frameGraph()
            return
        }
        preferences.showCreatedTimes = false
        graphNewestFirst = false
        backend.setNewestLayout(false)
        const previous = beforeNewestCamera
        beforeNewestCamera = null
        fitOnResize = previous.fit
        setCamera(previous.scale, previous.x, previous.y, true)
    }

    function cleanArrange() {
        if (graphNewestFirst)
            toggleGraphNewest()
        if (!preferences.cleanRouting)
            previousCleanRouting = false
        preferences.cleanRouting = true
        arrangementIndex = -1
        backend.arrange(false, "clean")
        frameGraph()
    }

    function undoGraphLayout() {
        if (graphNewestFirst)
            toggleGraphNewest()
        backend.undoArrange()
        preferences.cleanRouting = previousCleanRouting
        frameGraph()
    }

    function arrangeGraph(byProvider) {
        if (graphNewestFirst)
            toggleGraphNewest()
        previousCleanRouting = preferences.cleanRouting
        preferences.cleanRouting = false
        if (byProvider) {
            backend.arrange(true)
        } else {
            arrangementIndex = (arrangementIndex + 1) % arrangements.length
            backend.arrange(false, arrangements[arrangementIndex].id)
        }
        frameGraph()
    }

    function resetGraphLayout() {
        if (graphNewestFirst)
            toggleGraphNewest()
        previousCleanRouting = preferences.cleanRouting
        preferences.cleanRouting = false
        backend.resetArrange()
        arrangementIndex = -1
        frameGraph()
    }

    ParallelAnimation {
        id: cameraMotion
        NumberAnimation { id: cameraZoom; target: app; property: "zoom"; duration: 230; easing.type: Easing.OutCubic }
        NumberAnimation { id: cameraX; target: app; property: "panX"; duration: 230; easing.type: Easing.OutCubic }
        NumberAnimation { id: cameraY; target: app; property: "panY"; duration: 230; easing.type: Easing.OutCubic }
    }

    NumberAnimation on signalPhase {
        running: board.visible && app.working && !app.reduceMotion
        loops: Animation.Infinite
        from: 0
        to: 1
        duration: 1650
    }
    onSignalPhaseChanged: cables.requestPaint()

    ListModel { id: graphNodes }

    function frameGraph(animated) {
        if (!board.visible || board.width <= 0 || board.height <= 0)
            return
        fitOnResize = true
        if (!graphAgents.length) {
            setCamera(1, 0, 0, animated !== false)
            return
        }
        let left = Infinity, top = Infinity, right = -Infinity, bottom = -Infinity
        for (const node of graphAgents) {
            const p = point(node.id)
            left = Math.min(left, p.x)
            top = Math.min(top, p.y)
            right = Math.max(right, p.x + (cleanRouting ? 324 : 222))
            bottom = Math.max(bottom, p.y + 110)
        }
        const topClearance = Math.min(50, board.height / 5)
        const bottomClearance = Math.min(77, board.height / 4)
        const scale = Math.max(0.035, Math.min(2, (board.width - Math.min(56, board.width / 4)) / (right - left),
                                             (board.height - topClearance - bottomClearance) / (bottom - top)))
        setCamera(scale, (board.width - (right + left) * scale) / 2,
                  (board.height + topClearance - bottomClearance - (bottom + top) * scale) / 2, initialFit && animated !== false)
        initialFit = true
    }

    component Label: Text {
        color: app.ink
        textFormat: Text.PlainText
        font.family: app.mono
        font.pixelSize: 12
    }

    component UsageMeter: Item {
        id: meter
        required property real percent
        property color fillColor: percent >= 90 ? app.danger : percent >= 70 ? app.accent : app.liveColor
        property color remainderColor: app.surface
        property int segments: 12
        implicitWidth: 68
        implicitHeight: 7

        Row {
            id: blocks
            anchors.fill: parent
            spacing: 2
            Repeater {
                model: meter.segments
                Rectangle {
                    id: segment
                    required property int index
                    width: Math.max(0, (blocks.width - (meter.segments - 1) * blocks.spacing) / meter.segments)
                    height: blocks.height
                    color: meter.remainderColor
                    Rectangle {
                        width: segment.width * Math.max(0, Math.min(1, meter.percent * meter.segments / 100 - segment.index))
                        height: segment.height
                        color: meter.fillColor
                    }
                }
            }
        }
    }

    component PixelGlyph: Item {
        id: glyph
        required property string kind
        property color ink: app.cyan
        implicitWidth: 14
        implicitHeight: 14
        readonly property var pixels: glyph.kind === "lock"
            ? ["0011100", "0100010", "0100010", "1111111", "1110111", "1110111", "1111111"]
            : glyph.kind === "usage"
              ? ["0000011", "0000011", "0000011", "0011011", "0011011", "1011011", "1011011"]
            : glyph.kind === "find"
              ? ["0111000", "1000100", "1000100", "1000100", "0111100", "0000110", "0000011"]
            : glyph.kind === "theme"
              ? ["0111100", "1122110", "1011031", "1111101", "1031011", "1111000", "0110000"]
            : glyph.kind === "help"
              ? ["0111100", "1100110", "0000110", "0001100", "0011000", "0000000", "0011000"]
            : glyph.kind === "close"
              ? ["1000001", "1100011", "0110110", "0011100", "0110110", "1100011", "1000001"]
            : glyph.kind === "edit"
              ? ["0000011", "0000111", "0001110", "0011100", "0111000", "1110000", "1100000"]
              : ["0111110", "1000001", "1010101", "1010101", "1000001", "0111110", "0010100"]
        Repeater {
            model: 49
            Rectangle {
                required property int index
                readonly property string pixel: glyph.pixels[Math.floor(index / 7)][index % 7]
                visible: pixel !== "0"
                x: index % 7 * 2
                y: Math.floor(index / 7) * 2
                width: 2
                height: 2
                color: pixel === "2" ? app.accent : pixel === "3" ? app.workerColor : glyph.ink
            }
        }
    }

    component Action: Button {
        id: control
        flat: true
        property bool current: false
        property color accentTint: app.accent
        property color baseFill: app.panel
        property color hoverFill: app.surface
        property color activeFill: app.selection
        property color edge: app.line
        property bool highlightedAction: false
        property bool prominent: false
        property string pixelIcon: ""
        property string shortcutHint: ""
        hoverEnabled: true
        implicitHeight: 32
        implicitWidth: Math.max(34, contentItem.implicitWidth + leftPadding + rightPadding)
        topInset: 0
        bottomInset: 0
        leftInset: 0
        rightInset: 0
        leftPadding: 11
        rightPadding: 11
        topPadding: 5
        bottomPadding: 5
        font.family: app.mono
        font.pixelSize: 12
        font.capitalization: Font.MixedCase
        font.bold: highlightedAction
        contentItem: RowLayout {
            spacing: 7
            PixelGlyph {
                visible: control.pixelIcon.length > 0
                kind: control.pixelIcon
                ink: control.accentTint
                opacity: control.enabled ? 1 : 0.55
            }
            Label {
                Layout.fillWidth: true
                text: control.text
                color: !control.enabled ? app.muted : control.current || control.highlightedAction ? control.accentTint : app.ink
                opacity: control.enabled ? 1 : 0.65
                font: control.font
                elide: Text.ElideRight
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            Label {
                visible: preferences.shortcutHints && control.shortcutHint.length > 0
                         && (app.width >= 960 || ["Alt+1", "Alt+2", "F1"].includes(control.shortcutHint))
                text: control.shortcutHint
                color: control.current ? control.accentTint : app.muted
                font.pixelSize: 10
                opacity: control.enabled ? 1 : 0.6
            }
        }
        background: Rectangle {
            color: control.prominent
                ? Qt.tint(control.baseFill, Qt.alpha(control.accentTint, control.down ? 0.33 : control.hovered ? 0.27 : 0.19))
                : control.highlightedAction
                ? Qt.tint(control.baseFill, Qt.alpha(control.accentTint, control.down ? 0.22 : control.hovered ? 0.17 : 0.08))
                : control.current || control.down ? control.activeFill : control.hovered ? control.hoverFill : control.baseFill
            border.color: control.prominent || control.activeFocus || control.current || control.hovered ? control.accentTint
                : control.highlightedAction ? Qt.tint(control.edge, Qt.alpha(control.accentTint, 0.48)) : control.edge
            Behavior on color { enabled: !app.reduceMotion; ColorAnimation { duration: 130 } }
            Behavior on border.color { enabled: !app.reduceMotion; ColorAnimation { duration: 130 } }
            Rectangle {
                x: 1
                y: parent.height - 3
                width: parent.width - 2
                height: 2
                color: control.prominent || control.current || (control.highlightedAction && control.hovered)
                    ? control.accentTint : "transparent"
            }
        }
    }

    component PanelPopup: Popup {
        id: floatingPanel
        padding: 8
        margins: 8
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        background: Rectangle {
            color: app.panel
            border.color: app.line
        }
        enter: Transition {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: app.reduceMotion ? 0 : 110 }
        }
        exit: Transition {
            NumberAnimation { property: "opacity"; from: 1; to: 0; duration: app.reduceMotion ? 0 : 75 }
        }
    }

    component PanelMenu: Menu {
        padding: 4
        Material.roundedScale: Material.NotRounded
        background: Rectangle { color: app.panel; border.color: app.line }
    }

    component PanelMenuItem: MenuItem {
        id: menuRow
        property bool destructive: false
        hoverEnabled: true
        leftPadding: 11
        rightPadding: 11
        implicitHeight: 33
        contentItem: Label {
            text: menuRow.text
            color: !menuRow.enabled ? app.muted : menuRow.destructive ? app.danger : app.ink
            elide: Text.ElideRight
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            color: menuRow.highlighted ? app.surface : app.panel
            border.color: menuRow.highlighted ? (menuRow.destructive ? app.danger : app.line) : "transparent"
        }
    }

    component PanelDialog: Dialog {
        id: popup
        property string pixelIcon: ""
        property color dialogAccent: app.accent
        property color dialogFill: app.panel
        property color dialogHeader: app.surface
        property color dialogEdge: app.line
        modal: true
        padding: 15
        spacing: 0
        Material.accent: popup.dialogAccent
        Material.background: popup.dialogFill
        Material.elevation: 0
        Material.roundedScale: Material.NotRounded
        Overlay.modal: Rectangle { color: Qt.alpha(app.workspace, 0.8) }

        enter: Transition {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: app.reduceMotion ? 0 : 130 }
        }
        exit: Transition {
            NumberAnimation { property: "opacity"; from: 1; to: 0; duration: app.reduceMotion ? 0 : 95 }
        }
        background: Rectangle {
            color: popup.dialogFill
            border.color: popup.dialogEdge
        }
        header: Rectangle {
            implicitHeight: 53
            color: popup.dialogHeader
            border.color: popup.dialogEdge
            Rectangle { x: 1; y: 1; width: 3; height: parent.height - 2; color: popup.dialogAccent }
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 15
                spacing: 10
                PixelGlyph { kind: popup.pixelIcon; visible: popup.pixelIcon.length > 0; ink: popup.dialogAccent }
                Label {
                    Layout.fillWidth: true
                    text: popup.title
                    font.pixelSize: 17
                    font.bold: true
                    elide: Text.ElideRight
                }
            }
        }
        footer: DialogButtonBox {
            id: buttons
            objectName: "styled-dialog-footer"
            visible: count > 0
            alignment: Qt.AlignRight
            padding: 10
            spacing: 8
            delegate: Action {
                objectName: current ? "dialog-primary-button"
                    : DialogButtonBox.buttonRole === DialogButtonBox.RejectRole ? "dialog-cancel-button" : ""
                current: DialogButtonBox.buttonRole === DialogButtonBox.AcceptRole
                accentTint: popup.dialogAccent
                baseFill: popup.dialogFill
                hoverFill: popup.dialogHeader
                activeFill: popup.dialogHeader
                edge: popup.dialogEdge
            }
            background: Rectangle {
                color: popup.dialogFill
                border.color: popup.dialogEdge
            }
        }
    }

    component PanelField: T.TextField {
        id: field
        property color fieldFill: app.workspace
        property color fieldAccent: app.accent
        property color fieldEdge: app.line
        implicitWidth: 120
        implicitHeight: Math.max(36, contentHeight + topPadding + bottomPadding)
        font.family: app.mono
        font.pixelSize: 13
        color: app.ink
        selectionColor: field.fieldAccent
        selectedTextColor: app.workspace
        verticalAlignment: TextInput.AlignVCenter
        selectByMouse: true
        leftPadding: 10
        rightPadding: 10
        topPadding: 8
        bottomPadding: 8
        background: Rectangle {
            implicitHeight: 36
            color: field.fieldFill
            border.color: field.activeFocus ? field.fieldAccent : field.fieldEdge
            Label {
                visible: field.length === 0 && field.preeditText.length === 0
                anchors.left: parent.left
                anchors.leftMargin: field.leftPadding
                anchors.right: parent.right
                anchors.rightMargin: field.rightPadding
                anchors.verticalCenter: parent.verticalCenter
                text: field.placeholderText
                color: app.muted
                font.pixelSize: field.font.pixelSize
                elide: Text.ElideRight
            }
        }
        TapHandler {
            acceptedButtons: Qt.RightButton
            onTapped: fieldMenu.popup()
        }
        PanelMenu {
            id: fieldMenu
            width: 142
            PanelMenuItem { text: qsTr("Cut"); enabled: field.selectedText.length > 0; onTriggered: field.cut() }
            PanelMenuItem { text: qsTr("Copy"); enabled: field.selectedText.length > 0; onTriggered: field.copy() }
            PanelMenuItem { text: qsTr("Paste"); enabled: field.canPaste; onTriggered: field.paste() }
            PanelMenuItem { text: qsTr("Select all"); enabled: field.length > 0; onTriggered: field.selectAll() }
        }
    }

    Shortcut {
        sequence: "Ctrl+N"
        enabled: !backend.demo && !terminal.activeFocus && !app.modalOpen
        onActivated: launchDialog.open()
    }
    Shortcut { sequence: "F"; enabled: !app.modalOpen && board.activeFocus; onActivated: frameGraph() }
    Shortcut { sequence: "Escape"; enabled: !!connectFrom && !app.modalOpen; onActivated: { connectFrom = ""; board.forceActiveFocus() } }
    Shortcut { sequence: "F1"; enabled: !app.modalOpen; onActivated: controlsDialog.open() }
    Shortcut {
        sequence: "Ctrl+Shift+T"
        enabled: !!app.selected && !app.agent(app.selected)?.kind && !app.modalOpen
        onActivated: app.openSelected()
    }
    Shortcut {
        sequences: ["Return", "Enter"]
        enabled: !!app.selected && !app.agent(app.selected)?.kind && !app.modalOpen
                 && (app.workspaceMode === 1 ? !wall.inputActive : app.view === 0 && !(terminal.connected && terminal.activeFocus))
        onActivated: app.openSelected()
    }

    Shortcut { sequence: "Ctrl+Shift+B"; enabled: !app.modalOpen; onActivated: bulkDialog.open() }
    Shortcut { sequence: "Ctrl+Shift+P"; enabled: !app.modalOpen; onActivated: paletteDialog.open() }
    Shortcut { sequence: "Alt+M"; enabled: !app.modalOpen; onActivated: paletteDialog.open() }
    Shortcut { sequence: "F2"; enabled: !!selected && !terminal.activeFocus && !app.modalOpen; onActivated: showRename(selected) }
    Shortcut { sequence: "Alt+E"; enabled: !!selected && !app.modalOpen; onActivated: showRename(selected) }
    Shortcut { sequence: "Alt+W"; enabled: !!selected && !app.modalOpen; onActivated: showWorkers(selected) }
    Shortcut { sequence: "Ctrl+Shift+W"; enabled: canClose(agent(selected)) && !app.modalOpen; onActivated: confirmClose(selected) }
    Shortcut { sequence: "Alt+N"; enabled: !backend.demo && !app.modalOpen; onActivated: launchDialog.open() }
    Shortcut { sequence: "Alt+L"; enabled: !app.modalOpen; onActivated: armLink() }
    Shortcut { sequence: "Alt+F"; onActivated: frameGraph() }
    Shortcut { sequence: "Alt+R"; enabled: !app.modalOpen; onActivated: arrangeGraph(false) }
    Shortcut { sequence: "Alt+G"; enabled: !app.modalOpen; onActivated: arrangeGraph(true) }
    Shortcut { sequence: "Alt+P"; enabled: !backend.demo && !app.modalOpen; onActivated: privateDialog.open() }
    Shortcut { sequence: "Alt+Shift+R"; enabled: backend.canUndoArrange && !app.modalOpen; onActivated: undoGraphLayout() }
    Shortcut { sequence: "Ctrl+="; onActivated: zoomStep(1.22) }
    Shortcut { sequence: "Ctrl++"; onActivated: zoomStep(1.22) }
    Shortcut { sequence: "Ctrl+-"; onActivated: zoomStep(1 / 1.22) }
    Shortcut { sequence: "Ctrl+0"; onActivated: frameGraph() }
    Shortcut { sequence: "Alt+D"; enabled: app.canDelegate && !app.modalOpen; onActivated: delegateDialog.open() }
    Shortcut { sequence: "Alt+I"; enabled: !backend.demo && !app.modalOpen; onActivated: trackDialog.open() }
    Shortcut { sequence: "Alt+T"; enabled: !app.modalOpen; onActivated: setWorkspace(app.workspaceMode === 0 ? 1 : 0) }
    Shortcut { sequence: "Alt+1"; enabled: !app.modalOpen; onActivated: setWorkspace(0) }
    Shortcut { sequence: "Alt+2"; enabled: !app.modalOpen; onActivated: setWorkspace(1) }
    Shortcut { sequences: ["Alt+Right", "Alt+Down", "Alt+J"]; enabled: !app.modalOpen; onActivated: cycleAgent(1) }
    Shortcut { sequences: ["Alt+Left", "Alt+Up", "Alt+K"]; enabled: !app.modalOpen; onActivated: cycleAgent(-1) }
    Shortcut { sequence: "Ctrl+Tab"; enabled: !app.modalOpen; onActivated: cycleAgent(1) }
    Shortcut { sequences: ["Ctrl+Shift+Tab", "Ctrl+Backtab"]; enabled: !app.modalOpen; onActivated: cycleAgent(-1) }
    Shortcut { sequence: "F6"; enabled: !app.modalOpen; onActivated: paletteDialog.open() }
    Shortcut {
        sequence: "Ctrl+`"
        enabled: !app.modalOpen && !!app.recentAgent
        onActivated: app.jumpTo(app.recentAgent)
    }
    Repeater {
        model: Math.min(9, app.switchAgents.length)
        delegate: Item {
            id: numberedShortcut
            required property int index
            Shortcut {
                sequence: "Ctrl+" + (numberedShortcut.index + 1)
                enabled: !app.modalOpen
                onActivated: app.switchIndex(numberedShortcut.index)
            }
        }
    }

    Timer {
        interval: 3500
        repeat: true
        running: app.view === 2 && !!app.agent(app.selected)?.kind && !backend.demo
        onTriggered: if (!backend.busy) backend.inspectThread(app.selected)
    }

    Timer {
        interval: 1400
        repeat: true
        triggeredOnStart: true
        running: app.workspaceMode === 0 && app.view === 0 && !!app.selected
                 && !backend.demo && !app.agent(app.selected)?.kind && !app.agent(app.selected)?.pane
        onTriggered: backend.requestTerminalFrames([app.selected], "graph", app.standaloneFrame === undefined ? [app.selected] : [])
    }

    Component.onCompleted: {
        syncGraphNodes()
        graphResize.start()
        if (backend.demo)
            attachSelected()
    }

    Connections {
        target: backend
        function onAgentsChanged() {
            const wasEmpty = graphNodes.count === 0
            app.syncGraphNodes()
            if (wasEmpty && graphNodes.count)
                graphResize.start()
            if (app.selected && !app.agent(app.selected)) {
                app.selected = ""
                app.contextFrom = ""
                app.displayDraft("")
                app.detachTerminal()
                app.view = 0
            } else if (app.workspaceMode === 0 && app.selected && app.view === 0 && !terminal.connected && !app.attemptedAttach
                       && app.agent(app.selected)?.pane && !backend.demo) {
                app.attachSelected()
            }
            if (!app.initialFit && backend.agents.length)
                graphResize.start()
            if (!app.agent(app.connectFrom))
                app.connectFrom = ""
            if (app.contextFrom && !app.agent(app.contextFrom)) {
                app.contextFrom = ""
                app.displayDraft("")
            }
            if (app.pendingContext && !backend.busy)
                app.pendingContext = null
            cables.requestPaint()
        }
        function onSessionStarted(id) {
            app.connectFrom = ""
            app.selectAgent(id)
            if (app.workspaceMode === 0)
                app.frameGraph()
        }
        function onWiresChanged() { cables.requestPaint() }
        function onTerminalFramesReady(frames) {
            if (app.workspaceMode !== 0 || app.view !== 0 || app.agent(app.selected)?.pane
                    || frames[app.selected] === undefined)
                return
            app.standaloneFrame = frames[app.selected]
            if (!backend.renderWindowFrame(app.selected, terminal))
                terminal.showSnapshot("")
        }
        function onPaneHistoryLoaded(id, text) {
            if (id === app.selected) {
                app.terminalHistory = text
                Qt.callLater(() => {
                    historyScroll.contentItem.contentY = Math.max(0, historyScroll.contentHeight - historyScroll.height - 65)
                })
            }
        }
        function onThreadInspected(id, text) {
            if (id === app.selected)
                app.activity = text
        }
        function onCaptured(id, text) {
            const request = app.pendingContext
            if (!request || request.source !== id)
                return
            app.pendingContext = null
            if (backend.contextDraft(request.source, request.target) !== request.saved)
                return
            backend.saveContextDraft(request.source, request.target, text)
            if (request.source === app.contextFrom && request.target === app.selected)
                app.displayDraft(text)
        }
    }
    onPositionsChanged: cables.requestPaint()
    onPanXChanged: cables.requestPaint()
    onPanYChanged: cables.requestPaint()
    onZoomChanged: cables.requestPaint()
    onConnectFromChanged: cables.requestPaint()
    onCursorChanged: if (connectFrom) cables.requestPaint()
    onAccentChanged: cables.requestPaint()
    onLineChanged: cables.requestPaint()

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: headerFlow.implicitHeight + 24
            color: app.panel
            Flow {
                id: headerFlow
                objectName: "header-flow"
                anchors.top: parent.top
                anchors.topMargin: 12
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: app.width < 1050 ? 14 : 22
                anchors.rightMargin: anchors.leftMargin
                spacing: app.width < 1050 ? 9 : 12
                readonly property real spare: width - brandGroup.width - navigationGroup.width
                                                    - metricsGroup.width - actionGroup.width
                RowLayout {
                    id: brandGroup
                    height: 44
                    spacing: 8
                    Image {
                        Layout.preferredWidth: 42
                        Layout.preferredHeight: 42
                        source: "qrc:/relaygrid.svg"
                        sourceSize: Qt.size(42, 42)
                        smooth: false
                        Accessible.name: "RelayGrid"
                    }
                    ColumnLayout {
                        spacing: 5
                        Image {
                            objectName: "header-wordmark"
                            source: "qrc:/wordmark.svg"
                            Layout.preferredWidth: 159
                            Layout.preferredHeight: 21
                            sourceSize: Qt.size(159, 21)
                            smooth: false
                        }
                        Label { text: "By: MoeBin"; color: app.cyan; font.pixelSize: 11 }
                    }
                    Item { Layout.preferredWidth: app.width < 1050 ? 4 : 12 }
                }
                Item {
                    id: brandSpacing
                    width: {
                        if (headerFlow.spare >= headerFlow.spacing * 3)
                            return Math.max(0, Math.min(84, headerFlow.spare - headerFlow.spacing * 5))
                        const firstRowSpace = headerFlow.spare + actionGroup.width
                        return Math.max(0, Math.min(60, firstRowSpace - headerFlow.spacing * 4))
                    }
                    height: 44
                    visible: width > 0
                }
                RowLayout {
                    id: navigationGroup
                    height: 44
                    spacing: 8
                    Action {
                        objectName: "graph-mode"
                        text: qsTr("GRAPH")
                        shortcutHint: "Alt+1"
                        current: app.workspaceMode === 0
                        onClicked: app.setWorkspace(0)
                    }
                    Action {
                        objectName: "terminal-wall-mode"
                        text: qsTr("TERMINALS")
                        shortcutHint: "Alt+2"
                        current: app.workspaceMode === 1
                        onClicked: app.setWorkspace(1)
                    }
                }
                RowLayout {
                    id: metricsGroup
                    height: 44
                    spacing: 8
                    ColumnLayout {
                        objectName: "header-session-counts"
                        spacing: 3
                        RowLayout {
                            objectName: "header-sessions"
                            spacing: 5
                            PixelBadge { role: "session"; ink: app.liveColor; animated: !app.reduceMotion && app.liveAgents.length > 0 }
                            Label {
                                text: app.liveAgents.length === 1 ? qsTr("1 session") : qsTr("%1 sessions").arg(app.liveAgents.length)
                                color: app.liveColor
                            }
                        }
                        RowLayout {
                            objectName: "header-workers"
                            spacing: 5
                            PixelBadge { role: "worker"; ink: app.workerColor; animated: !app.reduceMotion && app.workerCount > 0 }
                            Label {
                                text: app.workerCount === 1 ? qsTr("1 worker") : qsTr("%1 workers").arg(app.workerCount)
                                color: app.workerColor
                            }
                        }
                    }
                    Action {
                        id: usageButton
                        objectName: "usage-button"
                        visible: app.connectedProviders.length > 0
                        implicitHeight: 38
                        baseFill: app.workspace
                        Accessible.name: qsTr("Provider usage")
                        onClicked: providerUsage.open()

                        contentItem: RowLayout {
                            spacing: 8
                            PixelGlyph { kind: "usage"; ink: app.cyan }
                            ColumnLayout {
                                spacing: 2
                                Label {
                                    text: qsTr("USAGE")
                                    font.pixelSize: 10
                                    font.bold: true
                                    color: app.cyan
                                    font.letterSpacing: 1
                                }
                                Label {
                                    visible: backend.codexUsage.length > 0
                                    text: qsTr("Codex")
                                    font.pixelSize: 9
                                    color: app.muted
                                }
                            }
                            Repeater {
                                model: backend.codexUsage
                                ColumnLayout {
                                    required property var modelData
                                    required property int index
                                    visible: index === 0 || app.width >= 1450
                                    Layout.preferredWidth: 64
                                    spacing: 4
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 3
                                        Label {
                                            text: app.usageWindow(modelData.minutes)
                                            font.pixelSize: 9
                                            color: app.muted
                                        }
                                        Item { Layout.fillWidth: true }
                                        Label {
                                            text: qsTr("%1%").arg(modelData.percent)
                                            font.pixelSize: 10
                                            font.bold: true
                                            color: headerMeter.fillColor
                                        }
                                    }
                                    UsageMeter {
                                        id: headerMeter
                                        Layout.fillWidth: true
                                        segments: 8
                                        percent: modelData.percent
                                    }
                                }
                            }
                        }

                        PanelPopup {
                            id: providerUsage
                            objectName: "usage-popup"
                            y: usageButton.height + 6
                            x: usageButton.width - width
                            width: 282
                            padding: 14
                            contentItem: ScrollView {
                                id: usageScroll
                                clip: true
                                contentWidth: availableWidth
                                implicitHeight: Math.min(330, usageRows.implicitHeight)
                                ColumnLayout {
                                    id: usageRows
                                    width: usageScroll.availableWidth
                                    spacing: 12
                                    Label { text: qsTr("Provider usage"); font.bold: true; color: app.accent }
                                    Label { text: qsTr("Account limits"); color: app.muted; font.pixelSize: 10 }
                                    Repeater {
                                        model: app.connectedProviders
                                        ColumnLayout {
                                            id: provider
                                            required property var modelData
                                            readonly property var limits: modelData.id === "codex" ? backend.codexUsage : []
                                            Layout.fillWidth: true
                                            spacing: 6
                                            RowLayout {
                                                spacing: 6
                                                PixelBadge { provider: provider.modelData.id; ink: app.cyan }
                                                Label { text: provider.modelData.name; font.bold: true }
                                            }
                                            Label {
                                                visible: provider.limits.length === 0
                                                text: qsTr("Usage unavailable")
                                                color: app.muted
                                            }
                                            Repeater {
                                                model: provider.limits
                                                ColumnLayout {
                                                    required property var modelData
                                                    Layout.fillWidth: true
                                                    spacing: 4
                                                    RowLayout {
                                                        Layout.fillWidth: true
                                                        Label { text: app.usageWindow(modelData.minutes); color: app.muted }
                                                        Item { Layout.fillWidth: true }
                                                        Label { text: qsTr("%1% used").arg(modelData.percent) }
                                                    }
                                                    UsageMeter {
                                                        Layout.fillWidth: true
                                                        percent: modelData.percent
                                                    }
                                                    Label {
                                                        visible: modelData.resetsAt > 0
                                                        color: app.muted
                                                        font.pixelSize: 10
                                                        text: qsTr("Resets %1").arg(new Date(modelData.resetsAt * 1000)
                                                            .toLocaleString(Qt.locale(), Locale.ShortFormat))
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                }
                Item {
                    width: Math.max(0, headerFlow.spare - brandSpacing.width
                                    - headerFlow.spacing * (brandSpacing.visible ? 5 : 4))
                    height: 44
                    visible: width > 0
                }
                RowLayout {
                    id: actionGroup
                    height: 44
                    spacing: 8
                    Action {
                        text: qsTr("FIND")
                        pixelIcon: "find"
                        accentTint: app.cyan
                        shortcutHint: "F6"
                        onClicked: paletteDialog.open()
                    }
                    Action {
                        text: qsTr("BULK")
                        Accessible.name: qsTr("Bulk actions")
                        enabled: backend.agents.length > 0 || backend.hiddenWorkerCount > 0
                        onClicked: bulkDialog.open()
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Bulk actions · Ctrl+Shift+B")
                    }
                    Action { text: qsTr("Link"); visible: app.workspaceMode === 0; enabled: !!app.selected && !app.agent(app.selected)?.privateSession; onClicked: app.armLink() }
                    Action {
                        text: backend.demoWorkerRunning ? qsTr("Worker running…") : qsTr("Run demo worker")
                        visible: backend.demo && app.workspaceMode === 0 && app.width >= 1170
                        enabled: !backend.demoWorkerRunning
                        onClicked: backend.runDemoWorker()
                    }
                    Action {
                        id: themeButton
                        objectName: "theme-button"
                        text: qsTr("THEME")
                        pixelIcon: "theme"
                        highlightedAction: true
                        accentTint: app.cyan
                        ToolTip.visible: hovered && !themePicker.visible
                        ToolTip.text: app.activeTheme.name
                        onClicked: themePicker.open()
                        PanelPopup {
                            id: themePicker
                            objectName: "theme-picker"
                            x: themeButton.width - width
                            y: themeButton.height + 6
                            width: 265
                            contentItem: ColumnLayout {
                                spacing: 4
                                Repeater {
                                    model: app.themes
                                    ItemDelegate {
                                        id: themeChoice
                                        required property var modelData
                                        objectName: "theme-choice-" + modelData.id
                                        Layout.fillWidth: true
                                        implicitHeight: 48
                                        highlighted: modelData.id === preferences.themeId
                                        Accessible.name: modelData.name
                                        onClicked: {
                                            preferences.themeId = modelData.id
                                            themePicker.close()
                                        }
                                        background: Rectangle {
                                            color: themeChoice.highlighted ? app.selection
                                                : themeChoice.hovered ? app.surface : app.panel
                                            border.color: themeChoice.highlighted ? app.accent : "transparent"
                                        }
                                        contentItem: RowLayout {
                                            spacing: 10
                                            GraphBackdrop {
                                                theme: themeChoice.modelData
                                                Layout.preferredWidth: 54
                                                Layout.preferredHeight: 27
                                            }
                                            Label {
                                                text: themeChoice.modelData.name
                                                Layout.fillWidth: true
                                                font.bold: themeChoice.highlighted
                                            }
                                            Rectangle {
                                                Layout.preferredWidth: 9
                                                Layout.preferredHeight: 9
                                                color: themeChoice.modelData.accent
                                            }
                                        }
                                    }
                                }
                                Switch {
                                    Layout.fillWidth: true
                                    text: qsTr("Background motion")
                                    font.family: app.mono
                                    checked: preferences.backgroundMotion
                                    onToggled: preferences.backgroundMotion = checked
                                }
                            }
                        }
                    }
                    Action {
                        objectName: "help-button"
                        pixelIcon: "help"
                        shortcutHint: "F1"
                        accentTint: app.cyan
                        Accessible.name: qsTr("Help")
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Controls and guide · F1")
                        onClicked: controlsDialog.open()
                    }
                    Action {
                        objectName: "private-agent-button"
                        text: qsTr("PRIVATE")
                        shortcutHint: "Alt+P"
                        pixelIcon: "lock"
                        highlightedAction: true
                        accentTint: app.privacyColor
                        prominent: app.activeTheme.id === "aurora"
                        visible: !backend.demo
                        current: !!app.agent(app.selected)?.privateSession
                        enabled: !backend.busy
                        onClicked: privateDialog.open()
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Start Private Codex · Alt+P")
                    }
                    Action {
                        objectName: "new-agent-button"
                        text: qsTr("NEW AGENT")
                        shortcutHint: "Alt+N"
                        pixelIcon: "agent"
                        highlightedAction: true
                        enabled: !backend.demo
                        onClicked: launchDialog.open()
                    }
                }
            }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: app.line }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 44
            visible: app.switchAgents.length > 0
            color: app.workspace
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: app.line }
            ListView {
                id: sessionStrip
                anchors.fill: parent
                anchors.leftMargin: 15
                anchors.rightMargin: 15
                orientation: ListView.Horizontal
                spacing: 6
                clip: true
                keyNavigationEnabled: false
                model: app.switchAgents
                currentIndex: app.switchAgents.findIndex(node => node.id === app.selected)
                onCurrentIndexChanged: if (currentIndex >= 0) positionViewAtIndex(currentIndex, ListView.Contain)
                delegate: Action {
                    id: slot
                    required property int index
                    required property var modelData
                    width: Math.max(105, Math.min(195, implicitWidth))
                    height: 32
                    y: 6
                    text: (index < 9 ? (index + 1) + "  " : "") + (modelData.privateSession ? "◈ " : "") + app.titleFor(modelData)
                    current: app.selected === modelData.id
                    onClicked: app.jumpTo(modelData.id)
                }
            }
        }

        TerminalWall {
            id: wall
            objectName: "terminal-wall"
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: app.workspaceMode === 1
            shell: app
            onSelected: (id, navigateOnly) => app.selectAgent(id, navigateOnly)
            showShortcutHints: preferences.shortcutHints
            onShowGraph: id => app.fromWall(id)
            onRequestAgent: launchDialog.open()
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: app.workspaceMode === 0
            spacing: 0

            Item {
                id: board
                objectName: "graph-board"
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                onWidthChanged: graphResize.restart()
                onHeightChanged: graphResize.restart()
                onVisibleChanged: {
                    if (visible)
                        graphResize.restart()
                    else
                        wheelCamera.stop()
                }

                Timer {
                    id: graphResize
                    interval: 80
                    onTriggered: {
                        if (!app.initialFit || app.fitOnResize)
                            app.frameGraph(false)
                    }
                }

                GraphBackdrop {
                    objectName: "graph-backdrop"
                    anchors.fill: parent
                    theme: app.activeTheme
                    animated: app.visible && board.visible && preferences.backgroundMotion
                }

                Canvas {
                    id: cables
                    anchors.fill: parent
                    visible: app.initialFit
                    onWidthChanged: requestPaint()
                    onHeightChanged: requestPaint()
                    onPaint: {
                        const ctx = getContext("2d")
                        ctx.reset()
                        ctx.clearRect(0, 0, width, height)
                        ctx.translate(app.panX, app.panY)
                        ctx.scale(app.zoom, app.zoom)
                        const ancestry = backend.agents.filter(node => node.parent)
                            .map(node => ({source: node.parent, target: node.id, worker: true, working: node.workerState === "working"}))
                        const lanes = new Map()
                        for (const edge of [...ancestry, ...backend.wires]) {
                            if (app.nodeIndex[edge.source] === undefined || app.nodeIndex[edge.target] === undefined)
                                continue
                            const clean = app.cleanRouting && app.point(edge.source).x === app.point(edge.target).x
                            const a = app.port(edge.source, true), target = app.port(edge.target, clean)
                            const b = clean ? Qt.point(target.x, target.y + 10) : target
                            const low = Math.min(a.y, b.y)
                            const high = Math.max(a.y, b.y)
                            let rail = 0
                            if (clean) {
                                const column = app.point(edge.source).x
                                const intervals = lanes.get(column) || []
                                let lane = intervals.findIndex(items => items.every(item => item.high < low || item.low > high))
                                if (lane === -1) {
                                    lane = intervals.length
                                    intervals.push([])
                                }
                                intervals[lane].push({ low, high })
                                lanes.set(column, intervals)
                                rail = Math.max(a.x, b.x) + 18 + 80 * lane / (lane + 8)
                            }
                            const outX = a.x, outY = a.y, inX = b.x, inY = b.y
                            const bend = Math.max(54, Math.abs(inX - outX) * 0.45)
                            ctx.beginPath()
                            ctx.moveTo(outX, outY)
                            if (clean) {
                                ctx.lineTo(rail, outY)
                                ctx.lineTo(rail, inY)
                                ctx.lineTo(inX, inY)
                            } else {
                                ctx.bezierCurveTo(outX + bend, outY, inX - bend, inY, inX, inY)
                            }
                            ctx.strokeStyle = edge.worker ? app.workerColor : app.accent
                            ctx.setLineDash(edge.worker ? [4, 4] : [])
                            ctx.lineWidth = 2
                            ctx.globalAlpha = edge.target === app.selected ? 0.95 : 0.64
                            ctx.stroke()
                            ctx.beginPath()
                            ctx.moveTo(inX + (clean ? 9 : -9), inY - 4)
                            ctx.lineTo(inX, inY)
                            ctx.lineTo(inX + (clean ? 9 : -9), inY + 4)
                            ctx.stroke()
                            if (edge.working) {
                                const t = app.reduceMotion ? 0.55 : app.signalPhase
                                const q = 1 - t
                                const x = clean ? rail : q*q*q*outX + 3*q*q*t*(outX+bend) + 3*q*t*t*(inX-bend) + t*t*t*inX
                                const y = clean ? outY + t * (inY - outY) : (1 - t*t*(3 - 2*t))*outY + t*t*(3 - 2*t)*inY
                                ctx.globalAlpha = 0.24
                                ctx.fillStyle = app.workerColor
                                ctx.beginPath()
                                ctx.arc(x, y, 7, 0, Math.PI * 2)
                                ctx.fill()
                                ctx.globalAlpha = 1
                                ctx.beginPath()
                                ctx.arc(x, y, 3, 0, Math.PI * 2)
                                ctx.fill()
                            }
                        }
                        ctx.setLineDash([])
                        ctx.globalAlpha = 1
                        if (app.connectFrom && app.agent(app.connectFrom)) {
                            const node = app.port(app.connectFrom, true)
                            const x = (app.cursor.x - app.panX) / app.zoom
                            const y = (app.cursor.y - app.panY) / app.zoom
                            const out = node.x
                            const bend = Math.max(45, Math.abs(x - out) * 0.4)
                            ctx.beginPath()
                            ctx.moveTo(out, node.y)
                            ctx.bezierCurveTo(out + bend, node.y, x - bend, y, x, y)
                            ctx.strokeStyle = app.accent
                            ctx.lineWidth = 2
                            ctx.setLineDash([5, 4])
                            ctx.stroke()
                        }
                    }
                    Connections {
                        target: app
                        function onSelectedChanged() { cables.requestPaint() }
                        function onActiveThemeChanged() { cables.requestPaint() }
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton | Qt.MiddleButton
                    cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                    property real startX
                    property real startY
                    onPressed: mouse => {
                        wheelCamera.stop()
                        cameraMotion.stop()
                        startX = mouse.x
                        startY = mouse.y
                        board.forceActiveFocus()
                    }
                    onPositionChanged: mouse => {
                        if (!pressed) return
                        app.fitOnResize = false
                        app.panX += mouse.x - startX
                        app.panY += mouse.y - startY
                        startX = mouse.x
                        startY = mouse.y
                    }
                }

                HoverHandler {
                    id: cursorTracker
                    onPointChanged: app.cursor = point.position
                }

                PinchHandler {
                    target: null
                    rotationAxis.enabled: false
                    onScaleChanged: delta => {
                        if (active && delta > 0)
                            app.zoomAt(app.zoom * delta, centroid.position.x, centroid.position.y, false)
                    }
                }

                WheelHandler {
                    target: null
                    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                    onWheel: event => {
                        const delta = event.pixelDelta.y || event.angleDelta.y / 4
                        if (!delta)
                            return
                        app.queueWheelZoom(Math.exp(delta * 0.0045), event.x, event.y)
                        event.accepted = true
                    }
                }

                Item {
                    id: graphLayer
                    visible: app.initialFit
                    x: app.panX
                    y: app.panY
                    scale: app.zoom
                    transformOrigin: Item.TopLeft

                    Repeater {
                        id: cards
                        model: graphNodes
                        delegate: Rectangle {
                            id: card
                            required property string nodeKey
                            readonly property var modelData: app.agent(nodeKey) || ({})
                            objectName: "agent-" + nodeKey
                            readonly property string nodeId: nodeKey
                            readonly property int childCount: app.workersFor(nodeKey).length
                            readonly property bool selected: app.selected === nodeId
                            readonly property bool linking: app.connectFrom === nodeId
                            readonly property bool worker: modelData.kind === "worker"
                            readonly property color nodeColor: modelData.privateSession ? app.privacyColor : worker ? app.workerColor : app.accent
                            readonly property var position: app.point(nodeId)
                            x: position.x
                            y: position.y
                            z: mover.pressed ? 3 : selected ? 1 : 0
                            scale: mover.pressed && mover.moved ? 1.035 : 1
                            opacity: 0
                            property real entrySlide: worker && !app.reduceMotion ? -22 : 0
                            transform: Translate { x: card.entrySlide }
                            Component.onCompleted: {
                                opacity = 1
                                entrySlide = 0
                            }
                            onEntrySlideChanged: cables.requestPaint()
                            onXChanged: cables.requestPaint()
                            onYChanged: cables.requestPaint()
                            onScaleChanged: cables.requestPaint()
                            Behavior on x { enabled: !mover.pressed && !app.reduceMotion; NumberAnimation { duration: 250; easing.type: Easing.OutCubic } }
                            Behavior on y { enabled: !mover.pressed && !app.reduceMotion; NumberAnimation { duration: 250; easing.type: Easing.OutCubic } }
                            Behavior on scale { enabled: !app.reduceMotion; NumberAnimation { duration: 155; easing.type: Easing.OutCubic } }
                            Behavior on opacity { enabled: !app.reduceMotion; NumberAnimation { duration: 245; easing.type: Easing.OutCubic } }
                            Behavior on entrySlide { enabled: !app.reduceMotion; NumberAnimation { duration: 245; easing.type: Easing.OutCubic } }
                            width: 222
                            height: 110
                            radius: app.radius
                            color: modelData.privateSession ? app.privacyPanel
                                   : selected ? app.selection : mover.containsMouse ? app.surface : app.panel
                            border.color: selected || linking ? nodeColor : mover.containsMouse || worker ? Qt.alpha(nodeColor, 0.65) : app.line
                            border.width: selected || linking ? 2 : 1
                            Behavior on color { enabled: !app.reduceMotion; ColorAnimation { duration: 165 } }
                            Behavior on border.color { enabled: !app.reduceMotion; ColorAnimation { duration: 165 } }

                            Rectangle {
                                x: 2
                                y: 2
                                width: parent.width - 4
                                height: 3
                                color: card.nodeColor
                                opacity: card.selected || card.linking ? 0.9 : mover.containsMouse ? 0.64 : card.worker ? 0.38 : 0.23
                                Behavior on opacity { enabled: !app.reduceMotion; NumberAnimation { duration: 145 } }
                            }

                            MouseArea {
                                id: mover
                                anchors.fill: parent
                                acceptedButtons: Qt.LeftButton | Qt.RightButton
                                hoverEnabled: true
                                cursorShape: pressedButtons & Qt.LeftButton ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                                property point mouseStart
                                property point cardStart
                                property bool moved: false
                                onPressed: mouse => {
                                    if (mouse.button !== Qt.LeftButton)
                                        return
                                    moved = false
                                    wheelCamera.stop()
                                    cameraMotion.stop()
                                    board.forceActiveFocus()
                                    mouseStart = mapToItem(board, mouse.x, mouse.y)
                                    cardStart = Qt.point(card.x, card.y)
                                }
                                onPositionChanged: mouse => {
                                    if (!(pressedButtons & Qt.LeftButton) || app.connectFrom) return
                                    const point = mapToItem(board, mouse.x, mouse.y)
                                    const dx = point.x - mouseStart.x, dy = point.y - mouseStart.y
                                    if (!moved && Math.abs(dx) + Math.abs(dy) < 5) return
                                    moved = true
                                    const update = Object.assign({}, app.positions)
                                    update[card.nodeId] = Qt.point(cardStart.x + dx / app.zoom, cardStart.y + dy / app.zoom)
                                    app.positions = update
                                }
                                onCanceled: {
                                    const update = Object.assign({}, app.positions)
                                    delete update[card.nodeId]
                                    app.positions = update
                                }
                                onReleased: mouse => {
                                    if (mouse.button === Qt.RightButton) {
                                        cardMenu.node = card.nodeId
                                        cardMenu.popup()
                                        return
                                    }
                                    if (!moved) {
                                        app.selectAgent(card.nodeId)
                                        return
                                    }
                                    app.finishDrag(card.nodeId, card.x, card.y)
                                }
                            }

                            Column {
                                x: 17
                                y: 14
                                spacing: 7
                                width: card.width - 40
                                Row {
                                    spacing: 7
                                    PixelBadge {
                                        role: card.worker ? "worker" : "session"
                                        ink: card.worker || card.modelData.privateSession ? card.nodeColor : app.liveColor
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                    Label {
                                        text: card.modelData.privateSession ? qsTr("PRIVATE")
                                            : card.worker ? qsTr("WORKER") : qsTr("SESSION")
                                        color: card.worker || card.modelData.privateSession ? card.nodeColor : app.liveColor
                                        font.pixelSize: 9
                                        font.letterSpacing: 1
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                    ActivityBadge {
                                        objectName: "graph-activity-" + card.nodeKey
                                        shell: app
                                        compact: true
                                        activity: card.worker ? card.modelData.workerState || "" : card.modelData.activityState || ""
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                }
                                RowLayout {
                                    width: parent.width
                                    spacing: 7
                                    PixelBadge { provider: card.modelData.provider || ""; visible: provider.length > 0; ink: card.nodeColor }
                                    Label {
                                        Layout.fillWidth: true
                                        text: app.titleFor(card.modelData)
                                        font.pixelSize: 17
                                        font.bold: true
                                        elide: Text.ElideRight
                                    }
                                }
                                Label {
                                    width: parent.width
                                    text: card.modelData.project || qsTr("Unknown directory")
                                    color: app.muted
                                    elide: Text.ElideMiddle
                                }
                                Label {
                                    text: app.showCreatedTimes && !card.worker ? app.createdLabel(card.modelData)
                                          : card.modelData.pid
                                          ? (card.modelData.title ? qsTr("%1 · PID %2").arg(card.modelData.name).arg(card.modelData.pid)
                                                                  : qsTr("PID %1").arg(card.modelData.pid))
                                          : card.modelData.codexThread ? card.modelData.codexThread.slice(0, 8) : qsTr("Codex")
                                    color: app.muted
                                    font.pixelSize: 9
                                }
                            }

                            ApprovalGlow {
                                objectName: "graph-approval-glow-" + card.nodeId
                                anchors.fill: parent
                                shell: app
                                pending: !!card.modelData.approval
                                z: 1
                            }

                            ApprovalButton {
                                objectName: "graph-approval-" + card.nodeId
                                visible: !!card.modelData.approval
                                shell: app
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                anchors.margins: 7
                                onClicked: app.reviewApproval(card.nodeId)
                            }

                            ToolButton {
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 7
                                topPadding: 2
                                bottomPadding: 2
                                leftPadding: 8
                                rightPadding: 8
                                implicitHeight: 24
                                visible: card.childCount > 0
                                text: "↳ " + card.childCount
                                font.family: app.mono
                                font.pixelSize: 10
                                Material.foreground: app.workerColor
                                Accessible.name: qsTr("View workers for %1").arg(app.titleFor(card.modelData))
                                onClicked: app.showWorkers(card.nodeId)
                            }

                            Rectangle {
                                x: -4
                                y: 51
                                width: 8
                                height: 8
                                radius: 4
                                color: card.linking ? app.panel : app.accent
                                border.color: app.accent
                            }

                            Rectangle {
                                x: card.width - 7
                                y: 48
                                visible: !card.modelData.privateSession
                                width: 14
                                height: 14
                                radius: 7
                                color: card.linking || connector.containsMouse ? app.accent : app.panel
                                border.color: app.accent
                                MouseArea {
                                    id: connector
                                    anchors.fill: parent
                                    anchors.margins: -4
                                    hoverEnabled: true
                                    cursorShape: Qt.CrossCursor
                                    onClicked: {
                                        board.forceActiveFocus()
                                        app.connectFrom = card.linking ? "" : card.nodeId
                                    }
                                }
                                ToolTip.visible: connector.containsMouse
                                ToolTip.text: qsTr("Link to another agent")
                            }
                        }
                    }
                }

                Rectangle {
                    anchors.left: parent.left
                    anchors.bottom: parent.bottom
                    anchors.margins: 14
                    width: zoomControls.implicitWidth + 14
                    height: zoomControls.implicitHeight + 12
                    color: app.panel
                    border.color: app.line
                    radius: app.radius
                    RowLayout {
                        id: zoomControls
                        anchors.centerIn: parent
                        spacing: 6
                        Action {
                            text: "−"
                            Accessible.name: qsTr("Zoom out")
                            onClicked: app.zoomStep(1 / 1.22)
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Zoom out · Ctrl+−")
                        }
                        Action {
                            text: qsTr("%1%").arg(Math.round(app.zoom * 100))
                            Accessible.name: qsTr("Fit graph")
                            onClicked: app.frameGraph()
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Fit graph · Ctrl+0")
                        }
                        Action {
                            text: "+"
                            Accessible.name: qsTr("Zoom in")
                            onClicked: app.zoomStep(1.22)
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Zoom in · Ctrl++")
                        }
                        Action {
                            text: app.arrangementIndex < 0 ? qsTr("Arrange")
                                  : qsTr("Arrange · %1").arg(app.arrangements[app.arrangementIndex].label)
                            enabled: backend.agents.length > 0
                            onClicked: app.arrangeGraph(false)
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Cycle graph layouts · Alt+R")
                        }
                        Action {
                            text: qsTr("Clean Arrange")
                            current: app.cleanRouting
                            enabled: backend.agents.length > 0
                            onClicked: app.cleanArrange()
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Group linked sessions and workers with connections in the side gutters")
                        }
                        Action {
                            text: qsTr("Reset")
                            enabled: backend.agents.length > 0
                            onClicked: app.resetGraphLayout()
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Restore the default card positions")
                        }
                        Action {
                            text: qsTr("By AI")
                            enabled: backend.agents.length > 0
                            onClicked: app.arrangeGraph(true)
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Arrange by AI type · Alt+G")
                        }
                        Action {
                            text: qsTr("Undo")
                            visible: backend.canUndoArrange
                            onClicked: app.undoGraphLayout()
                        }
                    }
                }

                Column {
                    anchors.centerIn: parent
                    spacing: 12
                    visible: app.graphAgents.length === 0
                    Label {
                        text: backend.agents.length ? qsTr("No agents match the filters") : qsTr("No running agents")
                        font.pixelSize: 21
                        font.bold: true
                    }
                    Label { visible: !backend.agents.length; text: qsTr("Start an agent here or in your terminal."); color: app.muted }
                    Action { visible: !!backend.agents.length; text: qsTr("Clear Filters"); onClicked: app.clearSessionFilters() }
                    Action { visible: !backend.agents.length; text: qsTr("Start an agent"); onClicked: launchDialog.open() }
                }

                Rectangle {
                    anchors.left: parent.left
                    anchors.top: parent.top
                    anchors.margins: 17
                    height: 30
                    width: boardStatus.implicitWidth + 22
                    radius: Math.min(4, app.radius)
                    color: app.panel
                    border.color: app.line
                    Label {
                        id: boardStatus
                        anchors.centerIn: parent
                        color: app.connectFrom ? app.accent : app.muted
                        text: app.connectFrom ? qsTr("Select the destination agent · Esc to cancel")
                                              : qsTr("SESSION MAP")
                    }
                }

                Row {
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 17
                    spacing: 6
                    visible: !app.connectFrom
                    ApprovalButton {
                        objectName: "graph-approval-queue"
                        shell: app
                        queue: true
                        visible: count > 0
                        count: app.pendingApprovals.length
                        onClicked: app.openApprovalQueue()
                    }
                    SessionFilters { objectName: "graph-session-filters"; shell: app }
                    Action {
                        objectName: "graph-newest-first"
                        text: qsTr("Newest First")
                        enabled: backend.agents.length > 0 || app.graphNewestFirst
                        current: app.graphNewestFirst
                        onClicked: app.toggleGraphNewest()
                    }
                }
            }

            Rectangle {
                Layout.fillHeight: true
                Layout.preferredWidth: 5
                color: divider.containsMouse || divider.pressed ? app.accent : app.panel
                MouseArea {
                    id: divider
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.SplitHCursor
                    onPositionChanged: mouse => {
                        if (!pressed) return
                        const x = mapToItem(app.contentItem, mouse.x, mouse.y).x
                        app.terminalFraction = Math.max(0.35, Math.min(0.75, 1 - x / app.width))
                    }
                }
            }

            Rectangle {
                id: sidebar
                readonly property var node: app.agent(app.selected)
                readonly property var workers: app.workersFor(app.selected)
                readonly property string nodeRole: node?.kind === "worker" ? "worker" : "session"
                readonly property color roleInk: nodeRole === "worker" ? app.workerColor
                    : node?.privateSession ? app.privacyColor : app.liveColor
                Layout.preferredWidth: Math.round(app.width * app.terminalFraction)
                Layout.minimumWidth: 380
                Layout.fillHeight: true
                color: app.panel
                Rectangle { width: 1; height: parent.height; color: app.line }
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 4
                            Label {
                                Layout.fillWidth: true
                                text: sidebar.node ? app.titleFor(sidebar.node) : qsTr("Select an agent")
                                font.pixelSize: 20
                                font.bold: true
                                elide: Text.ElideRight
                            }
                            RowLayout {
                                visible: !!sidebar.node
                                spacing: 7
                                PixelBadge {
                                    role: sidebar.nodeRole
                                    ink: sidebar.roleInk
                                }
                                Label {
                                    objectName: "selected-agent-role"
                                    text: sidebar.nodeRole === "worker" ? qsTr("Worker") : qsTr("Session")
                                    color: sidebar.roleInk
                                    font.bold: true
                                }
                                ActivityBadge {
                                    shell: app
                                    activity: sidebar.node?.workerState || sidebar.node?.activityState || ""
                                }
                                Rectangle {
                                    visible: !!sidebar.node?.provider
                                    Layout.preferredWidth: 1
                                    Layout.preferredHeight: 12
                                    Layout.leftMargin: 3
                                    Layout.rightMargin: 3
                                    color: app.line
                                }
                                PixelBadge {
                                    id: selectedProvider
                                    objectName: "selected-agent-provider"
                                    provider: sidebar.node?.provider || ""
                                    visible: selectedProvider.provider.length > 0
                                    ink: app.cyan
                                }
                                Label {
                                    visible: !!sidebar.node?.provider
                                    text: sidebar.node?.provider === "codex" ? "Codex" : sidebar.node?.name || ""
                                    color: app.muted
                                }
                            }
                            Label {
                                Layout.fillWidth: true
                                text: sidebar.node ? sidebar.node.cwd || "" : qsTr("Click a node to attach its terminal.")
                                color: app.muted
                                elide: Text.ElideMiddle
                            }
                            Label {
                                Layout.fillWidth: true
                                visible: app.showCreatedTimes && !!sidebar.node && !sidebar.node.kind
                                text: app.createdLabel(sidebar.node)
                                color: app.muted
                                elide: Text.ElideRight
                            }
                        }
                        Action {
                            text: qsTr("Title")
                            visible: !!sidebar.node
                            onClicked: app.showRename(app.selected)
                        }
                        Action {
                            text: qsTr("Close")
                            visible: !!sidebar.node && !sidebar.node.kind
                            enabled: app.canClose(sidebar.node)
                            onClicked: app.confirmClose(app.selected)
                        }
                        Action {
                            text: qsTr("Delegate")
                            visible: app.canDelegate
                            enabled: !backend.busy
                            onClicked: delegateDialog.open()
                        }
                        Action {
                            text: sidebar.node?.pane ? qsTr("Pop out") : qsTr("Focus terminal")
                            visible: !!sidebar.node && !sidebar.node.kind && !sidebar.node.privateSession && !backend.demo
                            enabled: !sidebar.node?.pane || !backend.busy
                            onClicked: {
                                if (sidebar.node?.pane)
                                    backend.openPane(app.selected)
                                else
                                    app.focusSelectedWindow()
                            }
                        }
                    }
                    Rectangle {
                        id: sessionUsage
                        objectName: "selected-session-usage"
                        readonly property var totals: sidebar.node?.tokenUsage
                        visible: !!sidebar.node && !sidebar.node.kind && !sidebar.node.privateSession
                        Layout.fillWidth: true
                        implicitHeight: sessionUsageContent.implicitHeight + 16
                        color: app.workspace
                        border.color: app.line
                        radius: app.radius

                        ColumnLayout {
                            id: sessionUsageContent
                            anchors.fill: parent
                            anchors.margins: 8
                            spacing: 6
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6
                                PixelGlyph { kind: "usage"; ink: app.cyan }
                                Label { text: qsTr("SESSION USAGE"); color: app.cyan; font.bold: true; font.pixelSize: 10 }
                                Item { Layout.fillWidth: true }
                                Label {
                                    objectName: "selected-session-token-total"
                                    visible: !!sessionUsage.totals
                                    text: qsTr("%1 tokens").arg(Number(sessionUsage.totals?.total || 0)
                                        .toLocaleString(Qt.locale(), "f", 0))
                                    color: app.ink
                                    font.bold: true
                                }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                visible: !!sessionUsage.totals
                                spacing: 12
                                Label {
                                    text: qsTr("%1 input").arg(Number(sessionUsage.totals?.input || 0)
                                        .toLocaleString(Qt.locale(), "f", 0))
                                    color: app.cyan
                                    font.pixelSize: 10
                                }
                                UsageMeter {
                                    Layout.fillWidth: true
                                    fillColor: app.cyan
                                    remainderColor: app.workerColor
                                    percent: {
                                        const input = sessionUsage.totals?.input || 0
                                        const output = sessionUsage.totals?.output || 0
                                        return input + output ? 100 * input / (input + output) : 0
                                    }
                                    opacity: 0.85
                                }
                                Label {
                                    text: qsTr("%1 output").arg(Number(sessionUsage.totals?.output || 0)
                                        .toLocaleString(Qt.locale(), "f", 0))
                                    color: app.workerColor
                                    font.pixelSize: 10
                                }
                            }
                            Label {
                                visible: !sessionUsage.totals
                                text: qsTr("Session token totals unavailable")
                                color: app.muted
                                font.pixelSize: 10
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Action {
                            text: qsTr("Terminal")
                            visible: !sidebar.node?.kind || (app.view === 0 && terminal.connected)
                            current: app.view === 0
                            onClicked: app.showTerminal()
                        }
                        Action {
                            text: qsTr("History")
                            visible: !!sidebar.node?.pane && !sidebar.node?.privateSession && !backend.demo
                            enabled: !backend.busy
                            current: app.view === 3
                            onClicked: app.showHistory()
                        }
                        Action {
                            visible: !!sidebar.node?.kind
                            text: qsTr("Activity")
                            current: app.view === 2
                            onClicked: { app.view = 2; backend.inspectThread(app.selected) }
                        }
                        Action {
                            visible: !!sidebar.node && !sidebar.node.privateSession
                            text: qsTr("Workers %1").arg(sidebar.workers.length)
                            current: app.view === 4
                            onClicked: app.showWorkers(app.selected)
                        }
                        Action {
                            text: qsTr("Context")
                            visible: !sidebar.node?.privateSession
                            current: app.view === 1
                            onClicked: app.view = 1
                        }
                        Item { Layout.fillWidth: true }
                        Label {
                            text: backend.demo ? qsTr("PREVIEW") : terminal.connected ? qsTr("ATTACHED") : ""
                            color: app.accent
                            font.pixelSize: 10
                            font.letterSpacing: 1
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 34
                        visible: !!sidebar.node?.privateSession
                        color: app.privacyPanel
                        border.color: app.privacyColor
                        Label {
                            anchors.centerIn: parent
                            text: qsTr("◈ PRIVATE  /  LOCAL HISTORY OFF  /  MEMORY OFF")
                            color: app.privacyColor
                            font.bold: true
                        }
                    }

                    StackLayout {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        currentIndex: app.view

                        Rectangle {
                            color: app.workspace
                            border.color: terminal.activeFocus ? app.accent : app.line
                            radius: app.radius

                            TerminalSurface {
                                id: terminal
                                objectName: "agent-terminal"
                                anchors.fill: parent
                                anchors.margins: 1
                                clip: true
                                ansiColors: desktopPalette.terminalColors
                                foreground: app.muted
                                background: app.terminalBackground
                                visible: backend.demo || terminal.connected || app.attemptedAttach || (app.standaloneFrame !== undefined && backend.hasWindowFrame(app.selected))
                                onHistoryRequested: app.showHistory()
                            }

                            MouseArea {
                                anchors.fill: parent
                                visible: (app.standaloneFrame !== undefined && backend.hasWindowFrame(app.selected)) && !terminal.connected
                                z: 2
                                cursorShape: Qt.PointingHandCursor
                                onClicked: app.focusSelectedWindow()
                            }

                            Column {
                                anchors.centerIn: parent
                                width: parent.width - 48
                                spacing: 11
                                visible: !backend.demo && !terminal.connected && !(app.standaloneFrame !== undefined && backend.hasWindowFrame(app.selected))
                                Rectangle {
                                    width: parent.width
                                    color: app.panel
                                    border.color: app.line
                                    height: message.implicitHeight + 28
                                    radius: app.radius
                                    Label {
                                        id: message
                                        width: parent.width - 28
                                        anchors.centerIn: parent
                                        wrapMode: Text.Wrap
                                        horizontalAlignment: Text.AlignHCenter
                                        color: app.muted
                                        text: !sidebar.node ? qsTr("Select an agent on the graph.")
                                             : !sidebar.node.pane ? qsTr("No window preview available. Use Focus terminal to open its original window.")
                                             : qsTr("Terminal detached. Reconnect to this session.")
                                    }
                                }
                                Action {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    visible: !!sidebar.node?.pane
                                    text: qsTr("Reconnect")
                                    onClicked: {
                                        app.attachSelected()
                                        if (terminal.connected)
                                            terminal.forceActiveFocus()
                                    }
                                }
                            }
                        }

                        ColumnLayout {
                            spacing: 10
                            Rectangle { Layout.fillWidth: true; height: 1; color: app.line }
                            Label { text: qsTr("Incoming links"); color: app.muted }
                            ListView {
                                id: sources
                                clip: true
                                spacing: 4
                                Layout.fillWidth: true
                                Layout.preferredHeight: Math.min(contentHeight, 111)
                                model: backend.wires.filter(wire => wire.target === app.selected && app.agent(wire.source))
                                delegate: RowLayout {
                                    id: sourceRow
                                    required property var modelData
                                    width: sources.width
                                    Action {
                                        Layout.fillWidth: true
                                        text: (app.contextFrom === sourceRow.modelData.source ? "●  " : "○  ")
                                              + app.titleFor(app.agent(sourceRow.modelData.source))
                                        enabled: !backend.busy
                                        onClicked: app.selectContext(sourceRow.modelData.source, false)
                                    }
                                    Action {
                                        text: "×"
                                        Accessible.name: qsTr("Remove link")
                                        onClicked: {
                                            if (app.contextFrom === sourceRow.modelData.source) {
                                                app.contextFrom = ""
                                                app.displayDraft("")
                                            }
                                            backend.unlink(sourceRow.modelData.source, app.selected)
                                        }
                                    }
                                }
                            }
                            Label {
                                Layout.fillWidth: true
                                color: app.muted
                                text: app.contextFrom ? qsTr("Review and edit the context below.") : qsTr("Select a link to preview its context.")
                                wrapMode: Text.Wrap
                            }
                            Action {
                                visible: !!app.contextFrom
                                text: qsTr("Refresh context")
                                enabled: !backend.busy
                                onClicked: app.selectContext(app.contextFrom, true)
                            }
                            ScrollView {
                                Layout.fillHeight: true
                                Layout.fillWidth: true
                                clip: true
                                background: Rectangle { color: app.workspace; border.color: app.line; radius: app.radius }
                                TextArea {
                                    id: draft
                                    objectName: "context-draft"
                                    onTextChanged: {
                                        if (!app.loadingDraft && app.contextFrom && app.selected)
                                            backend.saveContextDraft(app.contextFrom, app.selected, text)
                                    }
                                    text: backend.demo ? qsTr("The API migration is complete. All 24 integration checks passed.\n\nReview the timeout policy before merging.") : ""
                                    placeholderText: qsTr("Terminal output or your own notes")
                                    textFormat: TextEdit.PlainText
                                    wrapMode: TextEdit.Wrap
                                    font.family: app.mono
                                    font.pixelSize: 12
                                    selectByMouse: true
                                }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                Action {
                                    Layout.fillWidth: true
                                    text: qsTr("Copy context")
                                    enabled: !!app.contextFrom && draft.text.trim().length > 0
                                    onClicked: backend.copyContext(app.contextFrom, draft.text)
                                }
                                Action {
                                    Layout.fillWidth: true
                                    text: qsTr("Paste into agent")
                                    visible: sidebar.node && !!sidebar.node.pane
                                    enabled: !!app.contextFrom && draft.text.trim().length > 0 && !backend.busy && !backend.demo
                                    onClicked: {
                                        backend.pasteContext(app.contextFrom, app.selected, draft.text)
                                        app.showTerminal()
                                    }
                                    ToolTip.visible: hovered
                                    ToolTip.text: qsTr("Places the draft in the terminal input. Press Enter there when ready.")
                                }
                            }
                        }

                        ColumnLayout {
                            spacing: 10
                            RowLayout {
                                Layout.fillWidth: true
                                Label {
                                    Layout.fillWidth: true
                                    text: sidebar.node?.parent && app.agent(sidebar.node.parent)
                                          ? qsTr("Spawned by %1").arg(app.titleFor(app.agent(sidebar.node.parent)))
                                          : sidebar.node?.kind === "worker" ? qsTr("Parent session unavailable")
                                          : qsTr("Codex thread activity")
                                    color: app.workerColor
                                    elide: Text.ElideRight
                                }
                                Action {
                                    text: qsTr("Parent")
                                    visible: !!sidebar.node?.parent
                                    onClicked: app.selectAgent(sidebar.node.parent)
                                }
                                Action {
                                    text: qsTr("Codex Agents")
                                    enabled: !backend.demo
                                    onClicked: app.useConsole()
                                }
                            }
                            ScrollView {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                clip: true
                                background: Rectangle { color: app.workspace; border.color: app.line }
                                TextArea {
                                    readOnly: true
                                    selectByMouse: true
                                    text: app.activity || qsTr("No assistant output recorded for this thread yet.")
                                    textFormat: TextEdit.PlainText
                                    font.family: app.mono
                                    font.pixelSize: 13
                                    wrapMode: TextEdit.Wrap
                                }
                            }
                        }

                        ScrollView {
                            id: historyScroll
                            clip: true
                            background: Rectangle { color: app.workspace; border.color: app.line }
                            TextArea {
                                readOnly: true
                                selectByMouse: true
                                textFormat: TextEdit.PlainText
                                text: app.terminalHistory
                                placeholderText: backend.busy ? qsTr("Loading terminal history…") : qsTr("No terminal output to display.")
                                font.family: app.mono
                                font.pixelSize: 13
                                wrapMode: TextEdit.Wrap
                            }
                        }

                        ColumnLayout {
                            objectName: "worker-roster"
                            spacing: 12
                            RowLayout {
                                Layout.fillWidth: true
                                Label {
                                    Layout.fillWidth: true
                                    text: qsTr("Workers for %1").arg(app.titleFor(sidebar.node))
                                    color: app.workerColor
                                    font.bold: true
                                    elide: Text.ElideRight
                                }
                                Action {
                                    visible: app.canDelegate
                                    text: qsTr("Delegate")
                                    enabled: !backend.busy
                                    onClicked: delegateDialog.open()
                                }
                            }
                            Label {
                                visible: sidebar.workers.length === 0
                                Layout.fillWidth: true
                                wrapMode: Text.Wrap
                                color: app.muted
                                text: qsTr("No workers are visible for this session. RelayGrid reads local Codex worker records as they appear.")
                            }
                            ListView {
                                clip: true
                                spacing: 7
                                Layout.fillHeight: true
                                Layout.fillWidth: true
                                model: sidebar.workers
                                delegate: ItemDelegate {
                                    id: workerRow
                                    required property var modelData
                                    width: ListView.view.width
                                    leftPadding: 13
                                    rightPadding: 13
                                    topPadding: 10
                                    bottomPadding: 10
                                    onClicked: app.selectAgent(workerRow.modelData.id)
                                    background: Rectangle {
                                        color: workerRow.hovered ? app.surface : app.workspace
                                        border.color: workerRow.hovered ? app.workerColor : app.line
                                        Behavior on color { enabled: !app.reduceMotion; ColorAnimation { duration: 145 } }
                                    }
                                    contentItem: RowLayout {
                                        spacing: 12
                                        PixelBadge {
                                            role: "worker"
                                            ink: app.workerColor
                                            animated: workerRow.modelData.workerState === "working" && !app.reduceMotion
                                        }
                                        Label {
                                            Layout.fillWidth: true
                                            text: app.titleFor(workerRow.modelData)
                                            elide: Text.ElideRight
                                        }
                                        ActivityBadge {
                                            shell: app
                                            activity: workerRow.modelData.workerState || ""
                                        }
                                    }
                                }
                            }
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: app.view === 0 && (backend.demo || terminal.connected)
                        text: qsTr("Wheel / Shift+PgUp  Scroll     Ctrl+Shift+C / V  Copy / paste")
                        color: app.muted
                        font.pixelSize: 10
                        elide: Text.ElideRight
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 33
            color: app.panel
            Rectangle { width: parent.width; height: 1; color: app.line }
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 17
                anchors.rightMargin: 17
                Label {
                    Layout.fillWidth: true
                    text: backend.busy ? qsTr("Working…") : backend.message || qsTr("Ready")
                    color: app.muted
                    elide: Text.ElideRight
                    font.pixelSize: 11
                }
                Label {
                    text: qsTr("ALT+T VIEW  /  F6 FIND  /  ALT+← / → AGENT")
                    color: app.cyan
                    font.pixelSize: 10
                }
            }
        }
    }

    PanelDialog {
        id: bulkDialog
        objectName: "bulk-actions"
        anchors.centerIn: parent
        width: Math.min(app.width - 48, 590)
        title: qsTr("Bulk actions")
        property var checkedIds: ({})
        property bool confirming: false
        readonly property var chosen: backend.agents.filter(node => checkedIds[node.id])
        readonly property int sessions: chosen.filter(node => !node.kind).length
        readonly property int workers: chosen.length - sessions
        readonly property var matches: {
            const query = bulkSearch.text.trim().toLowerCase()
            return backend.agents.filter(node => [app.titleFor(node), node.project, node.name, node.kind || qsTr("Session")]
                .some(value => (value || "").toLowerCase().includes(query)))
        }
        onOpened: {
            checkedIds = ({})
            confirming = false
            bulkSearch.clear()
            bulkList.currentIndex = 0
            bulkSearch.forceActiveFocus()
        }

        function toggle(id) {
            const update = Object.assign({}, checkedIds)
            if (update[id])
                delete update[id]
            else
                update[id] = true
            checkedIds = update
            confirming = false
        }

        function selectMatches() {
            const update = Object.assign({}, checkedIds)
            for (const node of matches)
                update[node.id] = true
            checkedIds = update
            confirming = false
        }

        function removeChosen() {
            if (!chosen.length || backend.busy)
                return
            if (sessions && !confirming) {
                confirming = true
                bulkRemove.forceActiveFocus()
                return
            }
            backend.removeAgents(chosen.map(node => node.id))
            close()
        }

        contentItem: ColumnLayout {
            spacing: 8
            PanelField {
                id: bulkSearch
                objectName: "bulk-search"
                Layout.fillWidth: true
                placeholderText: qsTr("Filter sessions and workers…")
                onTextChanged: bulkList.currentIndex = 0
                Keys.onDownPressed: bulkList.forceActiveFocus()
                onAccepted: bulkList.forceActiveFocus()
            }
            ListView {
                id: bulkList
                objectName: "bulk-list"
                WheelMomentum { view: bulkList; reduceMotion: app.reduceMotion }
                Layout.fillWidth: true
                Layout.preferredHeight: Math.max(45, Math.min(308, count * 38))
                clip: true
                model: bulkDialog.matches
                keyNavigationEnabled: true
                onCurrentIndexChanged: if (currentIndex >= 0) positionViewAtIndex(currentIndex, ListView.Contain)
                Keys.onSpacePressed: if (currentIndex >= 0) bulkDialog.toggle(model[currentIndex].id)
                Keys.onReturnPressed: if (currentIndex >= 0) bulkDialog.toggle(model[currentIndex].id)
                Keys.onPressed: event => {
                    if (event.matches(StandardKey.SelectAll)) {
                        bulkDialog.selectMatches()
                        event.accepted = true
                    }
                }
                delegate: ItemDelegate {
                    id: bulkRow
                    required property var modelData
                    required property int index
                    width: bulkList.width
                    height: 38
                    highlighted: bulkList.currentIndex === index
                    Accessible.checkable: true
                    Accessible.checked: !!bulkDialog.checkedIds[modelData.id]
                    Accessible.name: app.titleFor(modelData)
                    onClicked: {
                        bulkList.currentIndex = index
                        bulkList.forceActiveFocus()
                        bulkDialog.toggle(modelData.id)
                    }
                    background: Rectangle {
                        color: bulkDialog.checkedIds[bulkRow.modelData.id] ? app.selection
                             : bulkRow.highlighted || bulkRow.hovered ? app.surface : app.workspace
                        border.color: bulkRow.highlighted && bulkList.activeFocus ? app.accent : app.line
                    }
                    contentItem: RowLayout {
                        spacing: 8
                        Label {
                            text: bulkDialog.checkedIds[bulkRow.modelData.id] ? "■" : "□"
                            color: app.accent
                        }
                        PixelBadge { role: bulkRow.modelData.kind ? "worker" : "session"; ink: bulkRow.modelData.kind ? app.workerColor : app.liveColor }
                        Label { Layout.fillWidth: true; text: app.titleFor(bulkRow.modelData); elide: Text.ElideRight }
                        Label {
                            text: bulkRow.modelData.project || bulkRow.modelData.name
                            color: app.muted
                            Layout.maximumWidth: 145
                            elide: Text.ElideRight
                        }
                    }
                }
            }
            Label {
                visible: bulkList.count === 0
                text: qsTr("No matching sessions or workers")
                color: app.muted
            }
            RowLayout {
                Layout.fillWidth: true
                Action { text: qsTr("Select matches"); enabled: bulkList.count > 0; onClicked: bulkDialog.selectMatches() }
                Action { text: qsTr("Clear"); enabled: bulkDialog.chosen.length > 0; onClicked: { bulkDialog.checkedIds = ({}); bulkDialog.confirming = false } }
                Item { Layout.fillWidth: true }
                Action {
                    visible: backend.hiddenWorkerCount > 0
                    text: qsTr("Restore hidden workers (%1)").arg(backend.hiddenWorkerCount)
                    onClicked: backend.restoreHiddenWorkers()
                }
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: bulkDialog.confirming ? app.danger : app.muted
                text: bulkDialog.confirming
                    ? qsTr("Close %1 live session(s) and hide %2 worker card(s)? Active session tasks will stop.").arg(bulkDialog.sessions).arg(bulkDialog.workers)
                    : qsTr("%1 selected · Arrow keys to move · Space to select · Ctrl+A for matches").arg(bulkDialog.chosen.length)
            }
        }
        footer: Rectangle {
            color: app.panel
            border.color: app.line
            implicitHeight: 52
            RowLayout {
                anchors.fill: parent
                anchors.margins: 9
                spacing: 8
                Item { Layout.fillWidth: true }
                Action {
                    text: bulkDialog.confirming ? qsTr("Back") : qsTr("Cancel")
                    onClicked: bulkDialog.confirming ? (bulkDialog.confirming = false) : bulkDialog.close()
                }
                Action {
                    id: bulkRemove
                    objectName: "bulk-remove"
                    text: bulkDialog.confirming ? qsTr("Confirm removal")
                        : bulkDialog.sessions && bulkDialog.workers ? qsTr("Close sessions and hide workers")
                        : bulkDialog.workers ? qsTr("Hide workers") : qsTr("Close sessions")
                    accentTint: app.danger
                    current: true
                    enabled: !!bulkDialog.chosen.length && !backend.busy
                    onClicked: bulkDialog.removeChosen()
                }
            }
        }
    }

    PanelDialog {
        id: approvalQueue
        objectName: "approval-queue"
        anchors.centerIn: parent
        title: qsTr("Pending approvals")
        pixelIcon: "help"
        standardButtons: Dialog.Close
        width: Math.min(app.width - 40, 420)
        contentItem: ScrollView {
            id: approvalScroll
            clip: true
            contentWidth: availableWidth
            implicitHeight: Math.min(315, approvalSessions.implicitHeight)
            ColumnLayout {
                id: approvalSessions
                width: approvalScroll.availableWidth
                spacing: 6
                Label {
                    visible: !app.pendingApprovals.length
                    text: qsTr("No sessions need approval.")
                    color: app.muted
                }
                Repeater {
                    model: app.pendingApprovals
                    Action {
                        required property var modelData
                        Layout.fillWidth: true
                        objectName: "queued-approval-" + modelData.id
                        text: qsTr("%1  ↗").arg(app.titleFor(modelData))
                        onClicked: {
                            approvalQueue.close()
                            app.revealApproval(modelData.id)
                        }
                        ToolTip.visible: hovered
                        ToolTip.text: modelData.project || modelData.name
                    }
                }
            }
        }
    }

    PanelDialog {
        id: approvalReview
        objectName: "approval-review"
        anchors.centerIn: parent
        property string sessionId: ""
        property var request: null
        readonly property bool currentRequest: !!request
            && app.agent(sessionId)?.approval?.fingerprint === request.fingerprint
        title: qsTr("Approval needed")
        pixelIcon: "help"
        width: Math.min(app.width - 40, 620)
        onClosed: request = null

        contentItem: ColumnLayout {
            spacing: 10
            Label {
                Layout.fillWidth: true
                text: app.titleFor(app.agent(approvalReview.sessionId))
                font.bold: true
                elide: Text.ElideRight
            }
            ScrollView {
                id: approvalBody
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(270, approvalText.implicitHeight + 12)
                contentWidth: availableWidth
                clip: true
                Label {
                    id: approvalText
                    width: approvalBody.availableWidth
                    text: approvalReview.request?.prompt || ""
                    wrapMode: Text.Wrap
                    padding: 6
                }
            }
            Label {
                visible: !approvalReview.currentRequest
                text: qsTr("This request is no longer pending.")
                color: app.muted
            }
        }
        footer: Rectangle {
            color: app.panel
            border.color: app.line
            implicitHeight: 52
            RowLayout {
                anchors.fill: parent
                anchors.margins: 9
                spacing: 8
                Item { Layout.fillWidth: true }
                Action { text: qsTr("Close"); onClicked: approvalReview.close() }
                Action {
                    objectName: "deny-approval"
                    text: qsTr("Deny")
                    accentTint: app.danger
                    enabled: approvalReview.currentRequest && !backend.busy
                    onClicked: {
                        backend.resolveApproval(approvalReview.sessionId, approvalReview.request.fingerprint, false)
                        approvalReview.close()
                    }
                }
                Action {
                    objectName: "allow-approval"
                    text: qsTr("Approve once")
                    current: true
                    enabled: approvalReview.currentRequest && !backend.busy
                    onClicked: {
                        backend.resolveApproval(approvalReview.sessionId, approvalReview.request.fingerprint, true)
                        approvalReview.close()
                    }
                }
            }
        }
    }

    PanelMenu {
        id: cardMenu
        objectName: "card-menu"
        property string node: ""
        width: 182
        PanelMenuItem {
            text: qsTr("View workers")
            onTriggered: app.showWorkers(cardMenu.node)
        }
        PanelMenuItem {
            text: qsTr("Edit title…")
            onTriggered: app.showRename(cardMenu.node)
        }
        PanelMenuItem {
            text: qsTr("Untrack process")
            visible: app.agent(cardMenu.node)?.tracked === true
            height: visible ? implicitHeight : 0
            onTriggered: backend.untrackProcess(cardMenu.node)
        }
        PanelMenuItem {
            text: qsTr("Close agent…")
            destructive: true
            enabled: app.canClose(app.agent(cardMenu.node))
            onTriggered: app.confirmClose(cardMenu.node)
        }
    }

    PanelDialog {
        id: renameDialog
        objectName: "rename-agent"
        anchors.centerIn: parent
        width: Math.min(app.width - 48, 440)
        title: qsTr("Edit session title")
        pixelIcon: "edit"
        standardButtons: Dialog.Save | Dialog.Cancel
        onOpened: {
            agentTitle.text = app.agent(app.actionNode)?.title || ""
            agentTitle.forceActiveFocus()
            agentTitle.selectAll()
        }
        onAccepted: backend.renameAgent(app.actionNode, agentTitle.text)
        contentItem: PanelField {
            id: agentTitle
            objectName: "agent-title-input"
            maximumLength: 80
            placeholderText: app.agent(app.actionNode)?.name || qsTr("Agent title")
            selectByMouse: true
            onAccepted: renameDialog.accept()
        }
    }

    PanelDialog {
        id: closeDialog
        objectName: "close-agent"
        anchors.centerIn: parent
        width: Math.min(app.width - 48, 450)
        title: qsTr("Close session?")
        pixelIcon: "close"
        dialogAccent: app.danger
        dialogHeader: Qt.tint(app.panel, Qt.alpha(app.danger, 0.12))
        dialogEdge: Qt.tint(app.line, Qt.alpha(app.danger, 0.28))
        readonly property var target: app.agent(app.actionNode)
        standardButtons: Dialog.Ok | Dialog.Cancel
        onOpened: {
            standardButton(Dialog.Ok).text = qsTr("Stop session")
            standardButton(Dialog.Cancel).forceActiveFocus()
        }
        onAccepted: backend.closeAgent(app.actionNode)
        contentItem: ColumnLayout {
            spacing: 10
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                PixelBadge { role: "session"; ink: app.liveColor }
                PixelBadge { provider: closeDialog.target?.provider || ""; visible: !!closeDialog.target?.provider }
                Label {
                    Layout.fillWidth: true
                    text: app.titleFor(closeDialog.target)
                    font.bold: true
                    elide: Text.ElideRight
                }
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: app.muted
                text: qsTr("Stopping this session interrupts the agent’s current task.")
            }
        }
    }

    PanelDialog {
        id: paletteDialog
        objectName: "command-palette"
        anchors.centerIn: parent
        width: Math.min(app.width - 48, 570)
        title: qsTr("Find")
        pixelIcon: "find"
        property var pendingAction: null
        onClosed: {
            const action = pendingAction
            pendingAction = null
            if (action)
                Qt.callLater(action)
        }
        onOpened: {
            search.clear()
            entries.currentIndex = 0
            search.forceActiveFocus()
        }

        function execute(index) {
            const command = entries.model[index]
            if (!command) return
            pendingAction = command.run
            close()
        }

        contentItem: ColumnLayout {
            PanelField {
                id: search
                objectName: "find-query"
                Layout.fillWidth: true
                placeholderText: qsTr("Find an agent or command…")
                font.family: app.mono
                onTextChanged: entries.currentIndex = 0
                onAccepted: paletteDialog.execute(entries.currentIndex)
                Keys.onDownPressed: entries.currentIndex = Math.min(entries.count - 1, entries.currentIndex + 1)
                Keys.onUpPressed: entries.currentIndex = Math.max(0, entries.currentIndex - 1)
            }
            Label {
                Layout.fillWidth: true
                visible: entries.count === 0
                text: qsTr("No matching sessions or actions")
                color: app.muted
                topPadding: 8
                bottomPadding: 8
            }
            ListView {
                id: entries
                objectName: "find-results"
                WheelMomentum { view: entries; reduceMotion: app.reduceMotion }
                Layout.fillWidth: true
                Layout.preferredHeight: Math.max(45, Math.min(350, count * 37))
                clip: true
                model: app.paletteEntries(search.text)
                visible: count > 0
                onCurrentIndexChanged: if (currentIndex >= 0) positionViewAtIndex(currentIndex, ListView.Contain)
                delegate: ItemDelegate {
                    id: item
                    required property var modelData
                    required property int index
                    width: entries.width
                    height: 37
                    highlighted: entries.currentIndex === index
                    onClicked: paletteDialog.execute(index)
                    hoverEnabled: true
                    background: Rectangle {
                        color: item.highlighted ? app.selection : item.hovered ? app.surface : app.workspace
                        border.color: item.highlighted ? app.accent : app.line
                    }
                    contentItem: RowLayout {
                        PixelBadge {
                            visible: !!item.modelData.role
                            role: item.modelData.role || "session"
                            ink: role === "worker" ? app.workerColor : app.liveColor
                        }
                        PixelBadge {
                            visible: provider.length > 0
                            provider: item.modelData.provider || ""
                            ink: app.cyan
                        }
                        Label { Layout.fillWidth: true; text: item.modelData.name; elide: Text.ElideRight }
                        Label { text: item.modelData.hint; color: app.accent; elide: Text.ElideRight; Layout.maximumWidth: 180 }
                    }
                }
            }
        }
    }

    PanelDialog {
        id: delegateDialog
        objectName: "delegate-agent"
        title: qsTr("Delegate to a Codex worker")
        pixelIcon: "agent"
        anchors.centerIn: parent
        width: Math.min(app.width - 48, 485)
        modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        onOpened: {
            standardButton(Dialog.Ok).text = qsTr("Prepare draft")
            delegationTask.clear()
            delegationTask.forceActiveFocus()
        }
        onAccepted: {
            backend.prepareDelegation(app.selected, delegationTask.text.trim())
            app.showTerminal()
        }
        contentItem: ColumnLayout {
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: app.muted
                text: qsTr("Describe the task. Review the prompt in Codex and press Enter to send it.")
            }
            PanelField {
                id: delegationTask
                Layout.fillWidth: true
                placeholderText: qsTr("Task for the worker")
                onAccepted: if (text.trim()) delegateDialog.accept()
            }
            Action {
                text: qsTr("Use worker test task")
                onClicked: {
                    delegationTask.text = app.workerTestTask
                    delegationTask.forceActiveFocus()
                }
            }
        }
    }

    PanelDialog {
        id: trackDialog
        objectName: "track-process"
        anchors.centerIn: parent
        width: Math.min(app.width - 48, 465)
        title: qsTr("Track a running process")
        pixelIcon: "find"
        standardButtons: Dialog.Ok | Dialog.Cancel
        onOpened: {
            standardButton(Dialog.Ok).text = qsTr("Track process")
            trackPid.clear()
            trackTitle.clear()
            trackPid.forceActiveFocus()
        }
        onAccepted: backend.trackProcess(Number(trackPid.text), trackTitle.text)
        contentItem: ColumnLayout {
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: app.muted
                text: qsTr("Add a process owned by your user. Tracking leaves it running in its original terminal.")
            }
            PanelField {
                id: trackPid
                Layout.fillWidth: true
                placeholderText: qsTr("Process ID (PID)")
                validator: IntValidator { bottom: 2 }
                inputMethodHints: Qt.ImhDigitsOnly
                onAccepted: if (acceptableInput) trackTitle.forceActiveFocus()
            }
            PanelField {
                id: trackTitle
                Layout.fillWidth: true
                placeholderText: qsTr("Agent title (optional)")
                maximumLength: 80
                onAccepted: if (trackPid.acceptableInput) trackDialog.accept()
            }
        }
    }

    PanelDialog {
        id: privateDialog
        objectName: "private-agent"
        anchors.centerIn: parent
        width: Math.min(app.width - 48, 490)
        title: qsTr("Private Codex")
        pixelIcon: "lock"
        dialogAccent: app.privacyColor
        dialogFill: Qt.tint(app.workspace, Qt.alpha(app.privacyColor, 0.07))
        dialogHeader: app.privacyPanel
        dialogEdge: Qt.tint(app.line, Qt.alpha(app.privacyColor, 0.4))
        standardButtons: Dialog.Ok | Dialog.Cancel
        onOpened: {
            standardButton(Dialog.Ok).text = qsTr("Start private")
            privateTitle.clear()
            privateTitle.forceActiveFocus()
        }
        onAccepted: backend.launchPrivate(privateDirectory.text.trim(), privateTitle.text)
        contentItem: ColumnLayout {
            spacing: 10
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 44
                color: app.privacyPanel
                border.color: app.privacyColor
                Label {
                    anchors.centerIn: parent
                    text: qsTr("Temporary session · memory off")
                    color: app.privacyColor
                    font.bold: true
                }
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: app.muted
                text: qsTr("Private Codex keeps recent turns in RAM. It sends prompts to the model, and files it changes stay on disk.")
            }
            Label { text: qsTr("Session title"); color: app.muted }
            PanelField {
                id: privateTitle
                objectName: "private-title-field"
                Layout.fillWidth: true
                fieldFill: privateDialog.dialogFill
                fieldAccent: privateDialog.dialogAccent
                fieldEdge: privateDialog.dialogEdge
                maximumLength: 80
                placeholderText: qsTr("Optional")
                onAccepted: privateDirectory.forceActiveFocus()
            }
            Label { text: qsTr("Project directory"); color: app.muted }
            PanelField {
                id: privateDirectory
                Layout.fillWidth: true
                fieldFill: privateDialog.dialogFill
                fieldAccent: privateDialog.dialogAccent
                fieldEdge: privateDialog.dialogEdge
                placeholderText: qsTr("Absolute path, optional")
                onAccepted: privateDialog.accept()
            }
        }
    }

    PanelDialog {
        id: launchDialog
        objectName: "launch-agent"
        anchors.centerIn: parent
        width: Math.min(app.width - 48, 470)
        title: qsTr("New agent")
        pixelIcon: "agent"
        standardButtons: Dialog.Ok | Dialog.Cancel
        onAccepted: backend.launch(providerPicker.currentValue, directory.text.trim(), launchTitle.text)
        onOpened: {
            standardButton(Dialog.Ok).text = qsTr("Start agent")
            launchTitle.clear()
            providerPicker.forceActiveFocus()
        }
        contentItem: ColumnLayout {
            spacing: 8
            Label { text: qsTr("Provider"); color: app.muted }
            ComboBox {
                id: providerPicker
                objectName: "launch-provider"
                Layout.fillWidth: true
                textRole: "name"
                valueRole: "id"
                font.family: app.mono
                leftPadding: 10
                rightPadding: 30
                indicator: Label {
                    x: providerPicker.width - width - 11
                    anchors.verticalCenter: parent.verticalCenter
                    color: app.cyan
                    text: "▾"
                }
                contentItem: RowLayout {
                    spacing: 8
                    PixelBadge { provider: String(providerPicker.currentValue || ""); ink: app.cyan }
                    Label { Layout.fillWidth: true; text: providerPicker.displayText; elide: Text.ElideRight }
                }
                delegate: ItemDelegate {
                    id: providerOption
                    required property var modelData
                    required property int index
                    width: ListView.view.width
                    implicitHeight: 34
                    highlighted: providerPicker.highlightedIndex === index
                    Accessible.name: modelData.name
                    contentItem: RowLayout {
                        spacing: 8
                        PixelBadge { provider: providerOption.modelData.id; ink: app.cyan }
                        Label { Layout.fillWidth: true; text: providerOption.modelData.name; elide: Text.ElideRight }
                    }
                    background: Rectangle {
                        color: providerOption.highlighted ? app.selection
                            : providerOption.hovered ? app.surface : app.workspace
                        border.color: providerOption.highlighted ? app.accent : "transparent"
                    }
                }
                popup: PanelPopup {
                    objectName: "provider-picker"
                    focus: false
                    y: providerPicker.height + 4
                    width: providerPicker.width
                    padding: 4
                    topMargin: 8
                    bottomMargin: 8
                    background: Rectangle { color: app.workspace; border.color: app.line }
                    contentItem: ListView {
                        clip: true
                        implicitHeight: Math.min(210, contentHeight)
                        model: providerPicker.delegateModel
                        currentIndex: providerPicker.highlightedIndex
                        highlightMoveDuration: 0
                    }
                }
                background: Rectangle {
                    implicitHeight: 36
                    color: app.workspace
                    border.color: providerPicker.activeFocus ? app.accent : app.line
                }
                model: [
                    { name: "Codex", id: "codex" }, { name: "Claude Code", id: "claude" },
                    { name: "OpenCode", id: "opencode" }, { name: "Gemini CLI", id: "gemini" },
                    { name: "Copilot CLI", id: "copilot" }, { name: "Pi", id: "pi" }
                ]
            }
            Label { text: qsTr("Session title"); color: app.muted }
            PanelField {
                id: launchTitle
                objectName: "launch-title-field"
                Layout.fillWidth: true
                maximumLength: 80
                placeholderText: qsTr("Optional")
                selectByMouse: true
            }
            Label { text: qsTr("Project directory"); color: app.muted }
            PanelField {
                id: directory
                Layout.fillWidth: true
                placeholderText: qsTr("Absolute path, optional")
                selectByMouse: true
            }
        }
    }

    PanelDialog {
        id: controlsDialog
        objectName: "keyboard-controls"
        anchors.centerIn: parent
        width: Math.min(app.width - 48, 758)
        height: Math.min(app.height - 54, 620)
        title: qsTr("RelayGrid help")
        pixelIcon: "help"
        standardButtons: Dialog.Close
        contentItem: HelpContent { shell: app }
    }
}
