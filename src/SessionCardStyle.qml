import QtQuick

Loader {
    id: style
    required property string appearance
    required property color ink
    required property color rule
    property bool terminalHeader: false
    active: appearance.length > 0 && visible
    sourceComponent: appearance === "circuit" ? circuit
        : appearance === "arcade" ? arcade : notes

    Component {
        id: circuit
        Item {
            Rectangle {
                x: 8
                y: 7
                width: parent.width - 16
                height: parent.height - 14
                color: "transparent"
                border.color: Qt.alpha(style.ink, 0.24)
            }
            Repeater {
                model: 4
                Item {
                    required property int index
                    width: 14
                    height: 10
                    x: index % 2 ? parent.width - width - 5 : 5
                    y: index >= 2 ? parent.height - height - 4 : 4
                    rotation: index === 1 ? 90 : index === 2 ? 270 : index === 3 ? 180 : 0
                    Rectangle { width: 11; height: 2; color: Qt.alpha(style.ink, 0.82) }
                    Rectangle { width: 2; height: 8; color: Qt.alpha(style.ink, 0.82) }
                }
            }
        }
    }

    Component {
        id: arcade
        Item {
            Rectangle {
                x: 7
                y: style.terminalHeader ? 4 : 36
                width: parent.width - 14
                height: style.terminalHeader ? parent.height - 8 : 27
                radius: 5
                color: Qt.alpha(style.ink, style.terminalHeader ? 0.08 : 0.15)
            }
            Row {
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.rightMargin: 10
                anchors.bottomMargin: 5
                spacing: 3
                Repeater {
                    model: 4
                    Rectangle {
                        required property int index
                        width: 6
                        height: 2
                        color: Qt.alpha(style.ink, 0.24 + index * 0.16)
                    }
                }
            }
        }
    }

    Component {
        id: notes
        Item {
            Repeater {
                model: style.terminalHeader ? 2 : 4
                Rectangle {
                    required property int index
                    x: 1
                    y: style.terminalHeader ? parent.height - 6 - index * 12 : 28 + index * 19
                    width: parent.width - 2
                    height: 1
                    color: Qt.alpha(style.rule, 0.38)
                }
            }
            Rectangle {
                x: 11
                y: 1
                width: 1
                height: parent.height - 2
                color: Qt.alpha(style.ink, 0.53)
            }
        }
    }
}
