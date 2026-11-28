import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Button {
    id: control
    required property var shell
    readonly property bool menuOpen: panel.visible
    function openMenu() {
        forceActiveFocus()
        panel.open()
    }
    readonly property int filterCount: Number(shell.runningOnly) + Number(shell.hideDoneWorkers) + Number(shell.approvalsFirst) + Number(shell.timestampsRequired)

    text: filterCount ? qsTr("Filters · %1").arg(filterCount) : qsTr("Filters")
    Accessible.name: text
    flat: true
    focusPolicy: Qt.StrongFocus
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
    onClicked: openMenu()
    Keys.onReturnPressed: openMenu()
    Keys.onEnterPressed: openMenu()
    ToolTip.visible: hovered && !panel.visible
    ToolTip.text: qsTr("Focus view controls · Alt+Shift+T")

    background: Rectangle {
        radius: control.shell.radius
        color: panel.opened || control.filterCount ? control.shell.selection
             : control.hovered ? control.shell.surface : control.shell.panel
        border.color: panel.opened || control.activeFocus || control.filterCount ? control.shell.accent : control.shell.line
    }

    contentItem: RowLayout {
        spacing: 7
        Item {
            Layout.preferredWidth: 12
            Layout.preferredHeight: 10
            Layout.alignment: Qt.AlignVCenter
            Rectangle { width: 12; height: 2; color: control.shell.accent }
            Rectangle { x: 2; y: 3; width: 8; height: 2; color: control.shell.accent }
            Rectangle { x: 4; y: 6; width: 4; height: 4; color: control.shell.accent }
        }
        Text {
            Layout.alignment: Qt.AlignVCenter
            text: control.text
            color: control.shell.ink
            font: control.font
        }
    }

    Popup {
        id: panel
        objectName: control.objectName + "-popup"
        x: control.width - width
        y: control.height + 6
        width: 240
        padding: 7
        focus: true
        onOpened: (createdTime.enabled ? createdTime : approvalsFirst).forceActiveFocus()
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        background: Rectangle {
            color: control.shell.panel
            radius: control.shell.radius
            border.color: control.shell.line
        }
        contentItem: ColumnLayout {
            spacing: 3
            FilterToggle {
                id: createdTime
                objectName: control.objectName + "-created-time"
                text: qsTr("Created Time")
                checked: control.shell.showCreatedTimes
                enabled: !control.shell.timestampsRequired
                onClicked: control.shell.toggleCreatedTimes()
            }
            FilterToggle {
                id: approvalsFirst
                objectName: control.objectName + "-approvals-first"
                text: qsTr("Approvals First")
                checked: control.shell.approvalsFirst
                onClicked: control.shell.approvalsFirst = !control.shell.approvalsFirst
            }
            FilterToggle {
                objectName: control.objectName + "-newest-first"
                text: qsTr("Newest First")
                checked: control.shell.timestampsRequired
                enabled: checked || (control.shell.workspaceMode === 0 ? control.shell.graphAgents.length > 0
                    : control.shell.liveAgents.length > 0)
                onClicked: control.shell.toggleViewNewest()
            }
            FilterToggle {
                text: qsTr("Hide Done Workers")
                checked: control.shell.hideDoneWorkers
                onClicked: control.shell.hideDoneWorkers = !control.shell.hideDoneWorkers
            }
            FilterToggle {
                text: qsTr("Running Sessions Only")
                checked: control.shell.runningOnly
                onClicked: control.shell.runningOnly = !control.shell.runningOnly
            }
        }
    }

    component FilterToggle: Switch {
        id: toggle
        focusPolicy: Qt.StrongFocus
        Keys.onReturnPressed: clicked()
        Keys.onEnterPressed: clicked()
        Layout.fillWidth: true
        hoverEnabled: true
        padding: 8
        spacing: 10
        font.family: control.shell.mono
        font.pixelSize: 12
        background: Rectangle {
            color: toggle.hovered || toggle.activeFocus ? control.shell.surface : "transparent"
            radius: control.shell.radius
            border.color: toggle.activeFocus ? control.shell.accent : "transparent"
        }
        indicator: Rectangle {
            x: toggle.leftPadding
            y: (toggle.height - height) / 2
            implicitWidth: 26
            implicitHeight: 14
            color: toggle.checked ? control.shell.selection : control.shell.surface
            border.color: toggle.checked ? control.shell.accent : control.shell.line
            Rectangle {
                x: toggle.checked ? 14 : 3
                y: 3
                width: 8
                height: 8
                color: toggle.checked ? control.shell.accent : control.shell.muted
                Behavior on x {
                    enabled: !control.shell.reduceMotion
                    NumberAnimation { duration: 125; easing.type: Easing.OutCubic }
                }
            }
        }
        contentItem: Text {
            leftPadding: toggle.indicator.width + toggle.spacing
            text: toggle.text
            color: control.shell.ink
            font: toggle.font
            verticalAlignment: Text.AlignVCenter
        }
    }
}
