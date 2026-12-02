import QtQuick

Rectangle {
    id: avatar

    required property var shell
    property int character: 0
    property int size: 28
    property bool animate: false
    property int frame: 0
    readonly property var names: [qsTr("Design Bot"), qsTr("Guardian Bot"), qsTr("Build Bot"),
                                  qsTr("Diagnostic Bot"), qsTr("Scribe Bot"), qsTr("Launch Bot"),
                                  qsTr("Hoodie Hacker"), qsTr("Lab Nerd"), qsTr("Arcade Bot"), qsTr("Space Kitty")]
    readonly property color ink: [shell.workerColor, shell.liveColor, shell.accent,
                                  shell.cyan, shell.danger, shell.ink,
                                  shell.liveColor, shell.cyan, shell.workerColor, shell.accent][character] || shell.accent
    readonly property color bodyColor: [
        "#c996f4", "#7ee3ac", "#ffc76a", "#79dafa", "#f899bb", "#f2a293",
        "#9ce8b4", "#83c8ff", "#ee97fd", "#ffb391"
    ][character] || "#c996f4"
    // Eyes and moving accessories use palette entries 6 and 7.
    readonly property var sprites: [
        [
            "00000011000000", "00000155100000", "00000133100000", "00011334411000",
            "00134444443100", "00144444444100", "00146444464107", "00146444464137",
            "00145456454137", "00014444441310", "00001122111000", "00012333321000",
            "00012355321000", "00001100110000"
        ],
        [
            "00000011000000", "00000155100000", "00011133111000", "00133333333100",
            "01334444443310", "01344444444310", "01346444464310", "01346444464310",
            "01345456454310", "00134444443117", "00011222211377", "00012333321377",
            "00012233221370", "00001100110000"
        ],
        [
            "00001111110000", "00013355331000", "00133355333100", "00133355333100",
            "01111111111110", "01555555555510", "00144444444100", "00146444464100",
            "00146444464107", "00145456454177", "00014444441370", "00012333321370",
            "00012355321100", "00001100110000"
        ],
        [
            "00001111110000", "00012222221000", "00123333332100", "00133444433100",
            "01134444443110", "02134644643120", "02134644643120", "02134546543120",
            "01134444443110", "00111443311000", "00001122110077", "00012333321377",
            "00012355321370", "00001100110000"
        ],
        [
            "00111110000000", "00155510000000", "00154510000000", "00155510000000",
            "00112211111000", "00133333333100", "00144444444100", "00146444464107",
            "00146444464137", "00145456454137", "00014444441310", "00012333321000",
            "00012355321000", "00001100110000"
        ],
        [
            "00000011000000", "00000133100000", "00001333310000", "00013355331000",
            "00013444431000", "00134444443100", "00134644643100", "00134644643100",
            "00134546543100", "01334444443310", "01112333321110", "00012355321000",
            "00011700711000", "00000700700000"
        ],
        [
            "00011111111000", "00133333333100", "01332222233310", "13321111123331",
            "13214444412331", "13214666412331", "13214666412331", "13214545412331",
            "01321444123310", "00133111333100", "00012333321000", "01111111111110",
            "01555555555510", "00111111111100"
        ],
        [
            "00000111100000", "00011333311000", "00134444443100", "00144444444100",
            "00144444444100", "01111111111110", "01644161444610", "01666116666610",
            "00145456454100", "00014444441000", "00011222211000", "07133555331700",
            "07133333331700", "00011001100000"
        ],
        [
            "00011111111000", "00133333333100", "01335555553310", "01344444444310",
            "01346444644310", "01346444644310", "01345464544310", "00133333333100",
            "00011222211000", "00012333321000", "07113555531170", "07133333333170",
            "00012222221000", "00011000011000"
        ],
        [
            "01110000001110", "01341000014310", "01343111134310", "01333333333310",
            "01344444444310", "01346444464310", "01346444464310", "01345456454310",
            "00133444433100", "00011222211000", "07012333321070", "07712355321770",
            "00012333321000", "00001100110000"
        ]
    ]

    Timer {
        interval: 135 + 9 * avatar.character
        repeat: true
        running: avatar.animate && avatar.visible && !avatar.shell.reduceMotion
        onRunningChanged: if (!running) avatar.frame = 0
        onTriggered: avatar.frame = (avatar.frame + 1) % 24
    }

    implicitWidth: size
    implicitHeight: size
    color: Qt.tint(shell.workspace, Qt.alpha(bodyColor, 0.31))
    border.color: Qt.alpha(bodyColor, 0.84)
    radius: Math.floor(width / 6)

    Canvas {
        id: sprite
        anchors.fill: parent
        antialiasing: false
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()

        Connections {
            target: avatar
            function onFrameChanged() { sprite.requestPaint() }
            function onCharacterChanged() { sprite.requestPaint() }
            function onInkChanged() { sprite.requestPaint() }
            function onColorChanged() { sprite.requestPaint() }
        }

        onPaint: {
            const ctx = getContext("2d")
            ctx.clearRect(0, 0, width, height)
            const pixels = avatar.sprites[avatar.character] || avatar.sprites[0]
            const side = pixels.length
            const unit = Math.max(1, Math.floor((Math.min(width, height) - 4) / (side + 2)))
            const left = Math.floor((width - unit * side) / 2)
            const top = Math.max(unit * 2, Math.floor((height - unit * side) / 2))
            const frame = avatar.frame
            const bob = avatar.character === 5 && frame >= 5 && frame < 15 ? -2
                      : frame >= 5 && frame < 11 ? -1 : 0
            const blink = frame === 18
            const accent = avatar.bodyColor
            const palette = [null, "#251e39", Qt.darker(accent, 1.45), accent,
                             Qt.tint(accent, Qt.alpha("#fff6ec", 0.57)), "#fff4e1",
                             "#251e39", avatar.character === 5 ? "#ffcc63" : avatar.ink]
            for (let row = 0; row < side; row++) {
                for (let col = 0; col < side; col++) {
                    const pixel = Number(pixels[row][col])
                    if (pixel === 0)
                        continue
                    const movingAccessory = pixel === 7 && frame >= 9 && frame < 14
                    const accessoryOffset = movingAccessory ? (avatar.character === 5 ? 2 : -2) : 0
                    const closedEye = blink && pixel === 6 && pixels[row + 1]?.[col] === "6"
                    ctx.fillStyle = palette[closedEye ? 4 : pixel]
                    ctx.fillRect(left + col * unit, top + (row + bob + accessoryOffset) * unit, unit, unit)
                }
            }
        }
    }
}
