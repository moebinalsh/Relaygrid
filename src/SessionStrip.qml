import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: strip
    required property var shell

    implicitHeight: 43
    color: shell.workspace
    property int currentPage: 0
    property real wheelTravel: 0
    readonly property int gap: 6
    readonly property string sessionLabels: JSON.stringify(shell.switchAgents.map(node => ({
        id: node.id,
        title: shell.titleFor(node),
        project: node.project || "",
        directory: node.cwd || "",
        provider: node.provider || "",
        avatar: node.avatar,
        privateSession: !!node.privateSession,
        worker: node.kind === "worker"
    })))
    readonly property var tabs: {
        const sessions = JSON.parse(sessionLabels)
        const names = new Map()
        for (const node of sessions)
            names.set(node.title, (names.get(node.title) || 0) + 1)
        return sessions.map((node, index) => {
            const subtitle = names.get(node.title) > 1 ? node.project : ""
            const chrome = 62 + (index < 9 ? 23 : 0) + (node.privateSession ? 13 : 0)
            const labelWidth = Math.max(titleMetrics.advanceWidth(node.title), projectMetrics.advanceWidth(subtitle))
            return { node, index, subtitle, width: Math.max(110, Math.min(220, Math.ceil(labelWidth + chrome))) }
        })
    }
    readonly property bool overflow: tabs.reduce((total, tab) => total + tab.width, 0)
        + Math.max(0, tabs.length - 1) * gap > width - 28
    readonly property var pages: {
        const usable = Math.max(1, viewport.width)
        const result = []
        let page = []
        let used = 0
        for (const tab of tabs) {
            const width = Math.min(usable, tab.width)
            if (page.length && used + gap + width > usable) {
                result.push(page)
                page = []
                used = 0
            }
            used += (page.length ? gap : 0) + width
            page.push({ node: tab.node, index: tab.index, subtitle: tab.subtitle, width })
        }
        if (page.length)
            result.push(page)
        return result
    }
    readonly property string pageIds: pages.map(page => page.map(tab => tab.node.id).join(",")).join("|")
    readonly property var currentTabs: pages[currentPage] || []

    onPageIdsChanged: showSelectedPage()
    Component.onCompleted: showSelectedPage()

    function showSelectedPage() {
        const selectedPage = pages.findIndex(page => page.some(tab => tab.node.id === shell.selected))
        currentPage = selectedPage >= 0 ? selectedPage : Math.max(0, Math.min(currentPage, pages.length - 1))
    }

    function movePage(offset) {
        currentPage = Math.max(0, Math.min(currentPage + offset, pages.length - 1))
    }

    Keys.onLeftPressed: movePage(-1)
    Keys.onRightPressed: movePage(1)

    Connections {
        target: strip.shell
        function onSelectedChanged() { strip.showSelectedPage() }
    }

    FontMetrics { id: titleMetrics; font.family: strip.shell.mono; font.pixelSize: 12 }
    FontMetrics { id: projectMetrics; font.family: strip.shell.mono; font.pixelSize: 9 }

    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: strip.shell.line }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 14
        anchors.rightMargin: 14
        spacing: 8

        ViewButton {
            objectName: "previous-session-tabs"
            shell: strip.shell
            visible: strip.overflow
            enabled: strip.currentPage > 0
            text: "‹"
            Accessible.name: qsTr("Previous session tabs")
            ToolTip.visible: hovered
            ToolTip.text: Accessible.name
            Layout.preferredWidth: 28
            onClicked: strip.movePage(-1)
        }

        Item {
            id: viewport
            objectName: "session-tab-viewport"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            Row {
                id: tabRow
                objectName: "session-tab-row"
                anchors.verticalCenter: parent.verticalCenter
                spacing: strip.gap

                Repeater {
                    model: strip.currentTabs
                    ViewButton {
                        id: tab
                        required property var modelData
                        readonly property var node: modelData.node
                        objectName: "session-tab-" + node.id
                        shell: strip.shell
                        width: modelData.width
                        height: 32
                        leftPadding: 8
                        rightPadding: 8
                        topPadding: 2
                        bottomPadding: 2
                        toggle: true
                        selected: strip.shell.selected === node.id
                        Accessible.name: node.privateSession ? qsTr("Private session, %1").arg(node.title) : node.title
                        ToolTip.visible: hovered && (node.directory.length > 0 || title.truncated)
                        ToolTip.text: [node.title, node.directory].filter(value => value.length > 0).join("\n")
                        onClicked: strip.shell.jumpTo(node.id)

                        contentItem: RowLayout {
                            spacing: 6
                            Rectangle {
                                visible: tab.modelData.index < 9
                                Layout.preferredWidth: 17
                                Layout.preferredHeight: 16
                                Layout.alignment: Qt.AlignVCenter
                                radius: 2
                                color: tab.selected ? Qt.alpha(strip.shell.accent, 0.16) : strip.shell.surface
                                Text {
                                    anchors.centerIn: parent
                                    text: tab.modelData.index + 1
                                    color: tab.selected ? strip.shell.accent : strip.shell.muted
                                    font.family: strip.shell.mono
                                    font.pixelSize: 10
                                }
                            }
                            AgentAvatar {
                                shell: strip.shell
                                visible: tab.node.avatar !== undefined
                                character: tab.node.avatar ?? 0
                                Layout.preferredWidth: 22
                                Layout.preferredHeight: 22
                                Layout.alignment: Qt.AlignVCenter
                            }
                            PixelBadge {
                                visible: tab.node.avatar === undefined
                                provider: tab.node.provider
                                role: tab.node.worker ? "worker" : "session"
                                ink: tab.node.privateSession ? strip.shell.privacyColor : strip.shell.cyan
                                Layout.alignment: Qt.AlignVCenter
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.alignment: Qt.AlignVCenter
                                spacing: 0
                                Text {
                                    id: title
                                    Layout.fillWidth: true
                                    text: (tab.node.privateSession ? "◈ " : "") + tab.node.title
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                    textFormat: Text.PlainText
                                    font.family: strip.shell.mono
                                    font.pixelSize: 12
                                    font.bold: tab.selected
                                    color: tab.node.privateSession ? strip.shell.privacyColor : strip.shell.ink
                                    elide: Text.ElideRight
                                }
                                Text {
                                    visible: !!tab.modelData.subtitle
                                    Layout.fillWidth: true
                                    text: tab.modelData.subtitle
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                    textFormat: Text.PlainText
                                    font.family: strip.shell.mono
                                    font.pixelSize: 9
                                    color: strip.shell.muted
                                    elide: Text.ElideMiddle
                                }
                            }
                        }

                        background: Rectangle {
                            radius: Math.max(2, strip.shell.cardRadius)
                            color: tab.selected ? strip.shell.selection
                                : tab.hovered ? strip.shell.surface : strip.shell.panel
                            border.color: tab.selected || tab.activeFocus ? strip.shell.accent : strip.shell.line
                            Behavior on color {
                                enabled: !strip.shell.reduceMotion
                                ColorAnimation { duration: 120 }
                            }
                            Rectangle {
                                visible: tab.selected
                                anchors.bottom: parent.bottom
                                anchors.horizontalCenter: parent.horizontalCenter
                                width: parent.width - 6
                                height: 2
                                color: tab.node.privateSession ? strip.shell.privacyColor : strip.shell.accent
                            }
                        }
                    }
                }
            }
        }

        ViewButton {
            objectName: "next-session-tabs"
            shell: strip.shell
            visible: strip.overflow
            enabled: strip.currentPage + 1 < strip.pages.length
            text: "›"
            Accessible.name: qsTr("Next session tabs")
            ToolTip.visible: hovered
            ToolTip.text: Accessible.name
            Layout.preferredWidth: 28
            onClicked: strip.movePage(1)
        }
    }

    WheelHandler {
        target: null
        enabled: strip.overflow
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        acceptedModifiers: Qt.NoModifier
        onWheel: event => {
            const pixels = event.pixelDelta.x || event.pixelDelta.y
            const angle = event.angleDelta.x || event.angleDelta.y
            if (pixels) {
                strip.wheelTravel += pixels
                if (Math.abs(strip.wheelTravel) >= 72) {
                    strip.movePage(strip.wheelTravel < 0 ? 1 : -1)
                    strip.wheelTravel = 0
                }
                wheelReset.restart()
            } else if (angle) {
                strip.movePage(angle < 0 ? 1 : -1)
            }
            event.accepted = true
        }
    }
    Timer { id: wheelReset; interval: 160; onTriggered: strip.wheelTravel = 0 }
}
