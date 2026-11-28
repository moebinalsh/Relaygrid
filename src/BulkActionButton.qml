import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Button {
    id: control
    required property var shell
    text: qsTr("Bulk Action")
    flat: true
    focusPolicy: Qt.StrongFocus
    Keys.onReturnPressed: clicked()
    Keys.onEnterPressed: clicked()
    hoverEnabled: true
    font.family: shell.mono
    font.pixelSize: 12
    leftPadding: 10
    rightPadding: 10
    topPadding: 5
    bottomPadding: 5
    topInset: 0
    bottomInset: 0
    leftInset: 0
    rightInset: 0
    implicitHeight: 32
    implicitWidth: contentItem.implicitWidth + leftPadding + rightPadding
    onClicked: shell.openBulkAction()
    ToolTip.visible: hovered
    ToolTip.text: qsTr("Bulk Action · Ctrl+Shift+B")

    background: Rectangle {
        radius: control.shell.radius
        color: control.down ? control.shell.selection : control.hovered ? control.shell.surface : control.shell.panel
        border.color: control.activeFocus || control.hovered ? control.shell.cyan : control.shell.line
    }

    contentItem: RowLayout {
        spacing: 7
        Item {
            id: glyph
            Layout.preferredWidth: 14
            Layout.preferredHeight: 14
            Layout.alignment: Qt.AlignVCenter
            readonly property var rows: ["1110000", "1010111", "1110000", "0000000", "1110000", "1010111", "1110000"]
            Repeater {
                model: 49
                Rectangle {
                    required property int index
                    x: (index % 7) * 2
                    y: Math.floor(index / 7) * 2
                    width: 2
                    height: 2
                    visible: glyph.rows[Math.floor(index / 7)][index % 7] === "1"
                    color: control.enabled ? control.shell.cyan : control.shell.muted
                }
            }
        }
        Text {
            text: control.text
            color: control.enabled ? control.shell.ink : control.shell.muted
            font: control.font
            Layout.alignment: Qt.AlignVCenter
        }
    }
}
