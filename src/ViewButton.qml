import QtQuick
import QtQuick.Controls

Button {
    id: control
    required property var shell
    property bool selected: false
    property bool toggle: false

    Accessible.checkable: toggle
    Accessible.checked: toggle && selected
    flat: true
    focusPolicy: Qt.StrongFocus
    Keys.onReturnPressed: clicked()
    Keys.onEnterPressed: clicked()
    hoverEnabled: true
    font.family: shell.mono
    font.pixelSize: 12
    implicitHeight: 32
    implicitWidth: Math.max(34, contentItem.implicitWidth + leftPadding + rightPadding)
    leftPadding: 10
    rightPadding: 10
    topPadding: 5
    bottomPadding: 5
    topInset: 0
    bottomInset: 0
    leftInset: 0
    rightInset: 0

    contentItem: Text {
        text: control.text
        textFormat: Text.PlainText
        color: !control.enabled ? control.shell.muted
            : control.selected ? control.shell.accent : control.shell.ink
        font: control.font
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    background: Rectangle {
        radius: control.shell.radius
        color: control.selected || control.down ? control.shell.selection
            : control.hovered ? control.shell.surface : control.shell.panel
        border.color: control.selected || control.activeFocus ? control.shell.accent : control.shell.line
    }
}
