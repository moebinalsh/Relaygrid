import QtQuick

Item {
    id: badge
    property string role: "session"
    property string provider: ""
    property color ink: "#9acda9"
    property bool animated: false
    property int phase: 0
    readonly property var logos: ["codex", "claude", "opencode", "copilot", "cursor", "grok", "hermes", "qwen"]
    readonly property string logo: provider === "cursor-agent" || provider === "agent" ? "cursor" : provider
    readonly property bool hasLogo: logos.includes(logo)
    implicitWidth: hasLogo ? 20 : 16
    implicitHeight: implicitWidth

    Timer {
        interval: 210
        running: badge.animated && badge.visible && !badge.hasLogo && badge.provider === ""
        repeat: true
        onTriggered: badge.phase = (badge.phase + 1) % 6
    }

    Image {
        visible: badge.hasLogo
        anchors.fill: parent
        source: visible ? "provider-icons/" + badge.logo + ".png" : ""
        fillMode: Image.PreserveAspectFit
        smooth: false
    }

    Canvas {
        id: sprite
        anchors.fill: parent
        visible: !badge.hasLogo
        antialiasing: false
        readonly property var pixels: badge.provider === "gemini"
            ? ["00011000", "00011000", "00111100", "11111111", "11111111", "00111100", "00011000", "00011000"]
            : badge.provider !== ""
            ? ["00111100", "01000010", "10011001", "10100101", "10100101", "10011001", "01000010", "00111100"]
            : badge.role === "worker"
            ? ["00020000", "00111000", "01111110", "01211210", "01111110", "00111100", "01100110", "00100100"]
            : ["11111111", "10000001", "11000001", "10102001", "11000001", "10000001", "11111111", "00111100"]
        onPixelsChanged: requestPaint()
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()

        Connections {
            target: badge
            function onInkChanged() { sprite.requestPaint() }
            function onPhaseChanged() { sprite.requestPaint() }
            function onAnimatedChanged() { sprite.requestPaint() }
        }

        onPaint: {
            const ctx = getContext("2d")
            ctx.clearRect(0, 0, width, height)
            const unit = Math.max(1, Math.floor(Math.min(width, height) / 8))
            const left = Math.floor((width - unit * 8) / 2)
            const top = Math.floor((height - unit * 8) / 2)
            for (let row = 0; row < 8; row++) {
                for (let col = 0; col < 8; col++) {
                    const pixel = pixels[row][col]
                    if (pixel === "0")
                        continue
                    ctx.fillStyle = pixel === "2" && badge.animated
                        ? badge.phase < 2 ? "#f5f0ff" : Qt.alpha(badge.ink, 0.46)
                        : badge.ink
                    ctx.fillRect(left + col * unit, top + row * unit, unit, unit)
                }
            }
        }
    }
}
