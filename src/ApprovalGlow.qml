import QtQuick

Loader {
    id: glow
    required property var shell
    required property bool pending
    active: pending && visible

    sourceComponent: Item {
        id: edge
        readonly property real phase: glow.shell.approvalPhase
        readonly property bool approving: glow.shell.reduceMotion || phase < 0.5
        readonly property color ink: approving ? glow.shell.liveColor : glow.shell.danger
        readonly property real strength: glow.shell.reduceMotion ? 1
            : 0.65 + 0.35 * Math.abs(phase * 2 - 1)

        Rectangle {
            anchors.fill: parent
            radius: glow.shell.cardRadius
            color: "transparent"
            border.width: 3
            border.color: Qt.alpha(edge.ink, edge.strength)
        }
        Rectangle {
            anchors.fill: parent
            anchors.margins: -2
            radius: glow.shell.cardRadius + 2
            color: "transparent"
            border.width: 2
            border.color: Qt.alpha(edge.ink, 0.44 * edge.strength)
        }
        Rectangle {
            anchors.fill: parent
            anchors.margins: -4
            radius: glow.shell.cardRadius + 4
            color: "transparent"
            border.width: 2
            border.color: Qt.alpha(edge.ink, 0.18 * edge.strength)
        }
    }
}
