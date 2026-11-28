import QtQuick

Item {
    id: backdrop
    required property var theme
    property bool animated: false
    readonly property bool aurora: theme.effect === "aurora"
    readonly property bool relayParticles: theme.effect === "relaygrid-particles"
    readonly property bool particles: aurora || relayParticles || theme.effect === "ember"
    readonly property bool flowing: animated && visible
        && (aurora || theme.effect === "blueprint")
    property real phase: 0
    clip: true

    NumberAnimation on phase {
        running: backdrop.flowing
        from: 0
        to: 1
        duration: backdrop.theme.effect === "blueprint" ? 5900 : 7100
        loops: Animation.Infinite
    }

    Rectangle {
        anchors.fill: parent
        color: backdrop.theme.workspace
    }

    // The texture is independent of the camera. Only the graph moves on zoom.
    Canvas {
        id: texture
        anchors.fill: parent
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        Connections {
            target: backdrop
            function onThemeChanged() { texture.requestPaint() }
        }
        onPaint: {
            if (!width || !height)
                return
            const ctx = getContext("2d")
            ctx.reset()
            ctx.clearRect(0, 0, width, height)
            const theme = backdrop.theme
            const small = width < 120

            if (theme.effect === "blueprint") {
                const step = small ? 8 : 24
                ctx.fillStyle = Qt.alpha(theme.accent, 0.12)
                for (let x = step; x < width; x += step)
                    ctx.fillRect(x, 0, 1, height)
                for (let y = step; y < height; y += step)
                    ctx.fillRect(0, y, width, 1)
                ctx.fillStyle = Qt.alpha(theme.accent, 0.2)
                for (let x = step * 4; x < width; x += step * 4)
                    ctx.fillRect(x, 0, 1, height)
                for (let y = step * 4; y < height; y += step * 4)
                    ctx.fillRect(0, y, width, 1)
                return
            }

            if (theme.effect === "arcade") {
                const step = small ? 8 : 32
                for (let y = 4; y < height; y += step) {
                    for (let x = 4; x < width; x += step) {
                        ctx.fillStyle = Qt.alpha(theme.accent, 0.18)
                        ctx.fillRect(x - 2, y, 5, 1)
                        ctx.fillRect(x, y - 2, 1, 5)
                        ctx.fillStyle = Qt.alpha(theme.cyan, 0.16)
                        ctx.fillRect(x + step / 2, y + step / 2, 2, 2)
                    }
                }
                return
            }
            if (theme.effect === "field-notes") {
                const step = small ? 6 : 22
                ctx.fillStyle = Qt.alpha(theme.line, 0.55)
                for (let y = step; y < height; y += step)
                    ctx.fillRect(0, y, width, 1)
                ctx.fillStyle = Qt.alpha(theme.accent, 0.18)
                ctx.fillRect(small ? 9 : 32, 0, 1, height)
                return
            }

            if (backdrop.particles) {
                const cool = backdrop.aurora
                const relay = backdrop.relayParticles
                const glowX = width * (cool ? 0.22 : relay ? 0.67 : 0.76)
                const glowY = height * (cool ? 0.24 : relay ? 0.32 : 1)
                const glow = ctx.createRadialGradient(glowX, glowY, 0,
                    glowX, glowY, Math.max(1, width * 0.85))
                glow.addColorStop(0, Qt.alpha(cool || relay ? theme.cyan : theme.accent, cool ? 0.12 : relay ? 0.09 : 0.19))
                glow.addColorStop(1, Qt.alpha(theme.accent, 0))
                ctx.fillStyle = glow
                ctx.fillRect(0, 0, width, height)

                const count = small ? 20 : cool ? 128 : relay ? 75 : 94
                for (let i = 1; i <= count; i++) {
                    const bright = i % 7 === 0
                    ctx.fillStyle = Qt.alpha(i % 3 ? theme.accent : theme.cyan, bright ? 0.48 : 0.18)
                    const x = Math.round(((i * 79) % 137) / 137 * width)
                    const y = relay ? Math.round((i % 21 + 1) * height / 22)
                        : Math.round(((i * 47) % 127) / 127 * height)
                    ctx.fillRect(x, y, bright ? (relay ? 5 : 2) : 1, bright && !relay ? 2 : 1)
                }
                return
            }

            ctx.fillStyle = Qt.alpha(theme.ink, 0.028)
            for (let y = 3; y < height; y += 4)
                ctx.fillRect(0, y, width, 1)

            const step = small ? 7 : 24
            ctx.fillStyle = Qt.alpha(theme.line, 0.75)
            for (let x = step / 2; x < width; x += step)
                for (let y = step / 2; y < height; y += step)
                    ctx.fillRect(x, y, 1.3, 1.3)
        }
    }

    Item {
        id: blueprintScan
        anchors.fill: parent
        visible: backdrop.flowing && backdrop.theme.effect === "blueprint"
        readonly property real scanX: width * backdrop.phase
        readonly property real scanY: height * (0.5 - 0.38 * Math.cos(backdrop.phase * 2 * Math.PI))
        opacity: 0.38 + Math.sin(backdrop.phase * Math.PI) * 0.62

        Rectangle {
            x: blueprintScan.scanX - width
            width: 54
            height: parent.height
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: "transparent" }
                GradientStop { position: 1; color: Qt.alpha(backdrop.theme.accent, 0.19) }
            }
        }
        Rectangle {
            x: blueprintScan.scanX
            width: 1
            height: parent.height
            color: Qt.alpha(backdrop.theme.accent, 0.58)
        }
        Rectangle {
            y: blueprintScan.scanY
            width: blueprintScan.scanX
            height: 1
            color: Qt.alpha(backdrop.theme.cyan, 0.29)
        }
        Rectangle {
            x: blueprintScan.scanX - width / 2
            y: blueprintScan.scanY - height / 2
            width: 8
            height: width
            color: backdrop.theme.workspace
            border.color: backdrop.theme.cyan
        }
    }

    Rectangle {
        id: sweep
        visible: backdrop.animated && backdrop.theme.effect === "scanline"
        width: parent.width
        height: 82
        y: -height
        gradient: Gradient {
            GradientStop { position: 0; color: "transparent" }
            GradientStop { position: 0.55; color: Qt.alpha(backdrop.theme.accent, 0.055) }
            GradientStop { position: 1; color: "transparent" }
        }

        SequentialAnimation {
            running: sweep.visible && backdrop.visible
            loops: Animation.Infinite
            NumberAnimation {
                target: sweep
                property: "y"
                from: -sweep.height
                to: backdrop.height
                duration: 3600
                easing.type: Easing.InOutSine
            }
            PauseAnimation { duration: 2300 }
        }
    }

    Repeater {
        model: backdrop.animated && backdrop.particles ? (backdrop.aurora ? 30 : backdrop.relayParticles ? 20 : 12) : 0
        Rectangle {
            id: spark
            required property int index
            width: backdrop.relayParticles ? (index % 5 === 0 ? 7 : 3) : index % 3 === 0 ? 3 : 2
            height: backdrop.relayParticles ? 1 : width
            x: backdrop.relayParticles ? backdrop.width * progress
                : backdrop.width * ((index * 31 + 9) % 113) / 113
                    + (backdrop.aurora ? (progress - 0.5) * (38 + index % 5 * 11) : 0)
            color: index % 3 === 0 ? backdrop.theme.cyan : backdrop.theme.accent
            property real drift: (index * 19 % 37) / 37
            readonly property real progress: drift % 1
            y: backdrop.relayParticles ? Math.round(backdrop.height * ((index * 7 % 23) + 1) / 24)
                : backdrop.height * (1 - progress)
            readonly property real brightness: backdrop.aurora
                ? 0.48 + 0.36 * Math.pow(Math.sin((backdrop.phase + index * 0.19) * Math.PI), 2) : 0.48
            opacity: Math.sin(progress * Math.PI) * brightness
            Rectangle {
                visible: (backdrop.aurora || backdrop.relayParticles) && spark.index % 5 === 0
                x: -width
                width: backdrop.relayParticles ? 12 : 4
                height: 1
                color: Qt.alpha(spark.color, 0.35)
            }

            NumberAnimation on drift {
                from: (spark.index * 19 % 37) / 37
                to: (spark.index * 19 % 37) / 37 + 1
                duration: backdrop.relayParticles ? 2500 + (spark.index * 127 % 2400)
                    : 6000 + (spark.index * 131 % 6200)
                loops: Animation.Infinite
            }
        }
    }
}
