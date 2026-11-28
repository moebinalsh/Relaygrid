import QtQuick

Item {
    id: motion
    required property Flickable view
    required property bool reduceMotion
    property real wheelVelocity: 0
    property real lastPixelTime: 0
    property real pixelVelocity: 0
    property bool nativeMomentum: false

    function scrollToBounded(position) {
        const bottom = view.originY + Math.max(0, view.contentHeight - view.height)
        view.contentY = Math.max(view.originY, Math.min(bottom, position))
    }

    function stopWheelMomentum() {
        wheelVelocity = 0
        lastPixelTime = 0
        pixelVelocity = 0
        nativeMomentum = false
        pixelCoast.stop()
    }

    function coastFromPixels() {
        wheelVelocity = Math.max(-3600, Math.min(3600, pixelVelocity * 0.65))
        lastPixelTime = 0
        pixelVelocity = 0
    }

    function scrollWheel(event) {
        const pixels = event.pixelDelta.y
        const steps = event.angleDelta.y / 120
        const phase = event.phase
        if (phase === Qt.ScrollBegin)
            stopWheelMomentum()
        if (phase === Qt.ScrollEnd) {
            if (!motion.reduceMotion && !nativeMomentum && Date.now() - lastPixelTime < 100)
                coastFromPixels()
            nativeMomentum = false
            return
        }
        if (!pixels && !steps)
            return
        if (motion.reduceMotion) {
            stopWheelMomentum()
            scrollToBounded(view.contentY - (pixels || steps * 92))
        } else if (pixels) {
            wheelVelocity = 0
            scrollToBounded(view.contentY - pixels)
            if (phase === Qt.ScrollMomentum) {
                nativeMomentum = true
                pixelCoast.stop()
            } else {
                const now = Date.now()
                const interval = now - lastPixelTime
                const measured = -pixels * 1000 / Math.max(14, Math.min(55, interval))
                pixelVelocity = interval < 90 ? pixelVelocity * 0.3 + measured * 0.7 : measured
                lastPixelTime = now
                if (phase === Qt.NoScrollPhase)
                    pixelCoast.restart()
            }
        } else {
            pixelCoast.stop()
            const impulse = -steps * 940
            const carry = wheelVelocity * impulse > 0 ? wheelVelocity : 0
            wheelVelocity = Math.max(-4600, Math.min(4600, carry + impulse))
        }
        event.accepted = true
    }

    Connections {
        target: motion.view
        function onDragStarted() { motion.stopWheelMomentum() }
        function onFlickStarted() { motion.stopWheelMomentum() }
        function onVisibleChanged() { if (!motion.view.visible) motion.stopWheelMomentum() }
    }
    Timer {
        id: pixelCoast
        interval: 42
        onTriggered: motion.coastFromPixels()
    }
    FrameAnimation {
        running: Math.abs(motion.wheelVelocity) >= 14
        onTriggered: {
            const step = Math.min(frameTime, 0.05)
            const previous = motion.view.contentY
            const decay = Math.exp(-6.2 * step)
            motion.scrollToBounded(previous + motion.wheelVelocity * (1 - decay) / 6.2)
            if (step > 0 && motion.view.contentY === previous)
                motion.stopWheelMomentum()
            else
                motion.wheelVelocity *= decay
        }
    }
    WheelHandler {
        parent: motion.view
        target: null
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        acceptedModifiers: Qt.NoModifier
        onWheel: event => motion.scrollWheel(event)
    }
}
