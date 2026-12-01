import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: badge
    required property var shell
    property string activity: ""
    property bool compact: false
    readonly property bool active: activity === "working" || activity === "cpu-active"
    readonly property color ink: activity === "working" ? shell.accent
        : activity === "cpu-active" ? shell.cyan
        : activity === "done" ? shell.liveColor
        : activity === "stopped" ? shell.danger : shell.muted
    readonly property var labels: ({
        working: qsTr("WORKING"),
        idle: qsTr("IDLE"),
        "cpu-active": qsTr("CPU ACTIVE"),
        quiet: qsTr("QUIET"),
        done: qsTr("DONE"),
        stopped: qsTr("STOPPED")
    })
    readonly property var descriptions: ({
        working: qsTr("Codex recorded a turn that is still in progress."),
        idle: qsTr("The latest recorded Codex turn has ended."),
        "cpu-active": qsTr("Recent CPU work was observed in the agent or its subprocesses."),
        quiet: qsTr("No sustained local CPU work was observed recently. A remote request may still be pending."),
        done: qsTr("Codex recorded that the worker finished."),
        stopped: qsTr("Codex recorded that the worker turn was interrupted.")
    })

    implicitWidth: contents.implicitWidth + 10
    implicitHeight: Math.max(16, contents.implicitHeight + 4)
    radius: 2
    color: Qt.alpha(ink, active ? 0.15 : 0.065)
    border.color: Qt.alpha(ink, active ? 0.56 : 0.26)
    Accessible.name: status.text

    RowLayout {
        id: contents
        anchors.centerIn: parent
        spacing: 4
        Item {
            id: signal
            Layout.preferredWidth: 10
            Layout.preferredHeight: 10
            property int frame: 0
            readonly property var sprites: ({
                working: [
                    [".#...", ".##..", "..##.", ".##..", ".#..."],
                    ["..#..", "..##.", "#..##", "..##.", "..#.."],
                    ["...#.", "...##", "##..#", "...##", "...#."]
                ],
                "cpu-active": [
                    [".....", ".....", "....#", "..#.#", "#.#.#"],
                    [".....", "..#..", "..#.#", "#.#.#", "#.#.#"],
                    ["....#", "....#", "#.#.#", "#.#.#", "#.#.#"]
                ],
                idle: [
                    [".###.", "#...#", "##.##", "#...#", ".###."],
                    [".###.", "#...#", "#...#", "##.##", ".###."]
                ],
                quiet: [[".....", ".....", ".....", ".....", "#####"]],
                done: [[".....", "....#", "...#.", "#.#..", ".#..."]],
                stopped: [[".....", ".###.", ".###.", ".###.", "....."]]
            })
            readonly property var frames: sprites[badge.activity] || [[".....", ".###.", ".#.#.", ".###.", "....."]]

            Timer {
                interval: badge.active ? 140 : 700
                repeat: true
                running: signal.frames.length > 1 && badge.visible && badge.shell.updatingPreviews && !badge.shell.reduceMotion
                onTriggered: signal.frame = (signal.frame + 1) % (badge.activity === "idle" ? 5 : signal.frames.length)
            }

            Repeater {
                model: 25
                Rectangle {
                    required property int index
                    width: 2
                    height: 2
                    x: (index % 5) * 2
                    y: Math.floor(index / 5) * 2
                    color: badge.ink
                    opacity: signal.frames[badge.shell.reduceMotion ? 0 : badge.activity === "idle" ? (signal.frame === 4 ? 1 : 0) : signal.frame % signal.frames.length][Math.floor(index / 5)][index % 5] === "#"
                             ? 1 : badge.active ? 0.16 : 0
                }
            }
        }
        Text {
            id: status
            text: badge.labels[badge.activity] || qsTr("UNKNOWN")
            textFormat: Text.PlainText
            color: badge.ink
            font.family: badge.shell.mono
            font.pixelSize: badge.compact ? 9 : 10
            font.bold: badge.active
        }
    }

    HoverHandler { id: hover }
    ToolTip.visible: hover.hovered
    ToolTip.delay: 450
    ToolTip.text: descriptions[activity] || qsTr("RelayGrid has not observed enough activity to determine this status.")
}
