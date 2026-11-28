import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Button {
    id: control
    required property var shell
    property bool queue: false
    property int count: 1
    readonly property real phase: shell.approvalPhase
    readonly property color approveInk: shell.liveColor
    readonly property color denyInk: shell.danger

    text: queue ? qsTr("%1").arg(count) : ""
    Accessible.name: queue ? qsTr("Pending approvals (%1)").arg(count) : qsTr("Review pending approval")
    flat: true
    focusPolicy: Qt.StrongFocus
    Keys.onReturnPressed: clicked()
    Keys.onEnterPressed: clicked()
    hoverEnabled: true
    implicitHeight: queue ? 32 : 22
    implicitWidth: queue ? 39 + 7 * String(count).length : 28
    leftPadding: 4
    rightPadding: 4
    topPadding: 3
    bottomPadding: 3
    topInset: 0
    bottomInset: 0
    leftInset: 0
    rightInset: 0

    readonly property bool emphasized: hovered || activeFocus
    readonly property color poseInk: shell.reduceMotion || phase < 0.5 ? approveInk : denyInk

    background: Item {}
    contentItem: Item {
        RowLayout {
            anchors.centerIn: parent
            spacing: 5
            Loader {
                Layout.preferredWidth: 18
                Layout.preferredHeight: 18
                active: control.visible
                sourceComponent: Item {
                    Item {
                        anchors.centerIn: parent
                        width: 28
                        height: 28
                        opacity: control.emphasized ? 1 : 0
                        scale: control.emphasized ? 1 : 0.8

                        Behavior on opacity {
                            enabled: !control.shell.reduceMotion
                            NumberAnimation { duration: 140; easing.type: Easing.OutCubic }
                        }
                        Behavior on scale {
                            enabled: !control.shell.reduceMotion
                            NumberAnimation { duration: 170; easing.type: Easing.OutCubic }
                        }

                        Repeater {
                            model: 3
                            Rectangle {
                                required property int index
                                anchors.fill: parent
                                anchors.margins: 2 + index * 3
                                radius: width / 2
                                color: Qt.alpha(control.poseInk, 0.09)
                            }
                        }
                    }
                    DecisionPixel {
                        id: thumbUp
                        ink: control.approveInk
                        opacity: control.shell.reduceMotion ? 1 : control.phase < 0.5 ? 1 - control.phase : 0
                        anchors.centerIn: parent
                        transform: Translate {
                            y: control.shell.reduceMotion ? 0 : -2 * thumbUp.opacity
                        }
                    }
                    DecisionPixel {
                        id: thumbDown
                        ink: control.denyInk
                        opacity: control.shell.reduceMotion ? 0 : control.phase >= 0.5 ? control.phase : 0
                        anchors.centerIn: parent
                        transform: [
                            Scale { origin.y: 9; yScale: -1 },
                            Translate { y: 2 * thumbDown.opacity }
                        ]
                    }
                }
            }
            Text {
                visible: control.queue
                text: control.text
                color: control.emphasized ? control.poseInk : control.shell.ink
                font.family: control.shell.mono
                font.pixelSize: 11
                font.bold: true
            }
        }
    }
    ToolTip.visible: hovered
    ToolTip.text: Accessible.name
    ToolTip.delay: 350

    component DecisionPixel: Item {
        id: glyph
        required property color ink
        width: 18
        height: 18
        readonly property var pixels: [
            "000011000", "000010100", "000010100",
            "110100111", "110100101", "110100101",
            "110100010", "110111110", "000000000"
        ]
        Repeater {
            model: 81
            Rectangle {
                required property int index
                visible: glyph.pixels[Math.floor(index / 9)][index % 9] === "1"
                x: index % 9 * 2
                y: Math.floor(index / 9) * 2
                width: 2
                height: 2
                color: glyph.ink
            }
        }
    }
}
