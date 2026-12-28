import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 960
    height: 680
    minimumWidth: 680
    minimumHeight: 480
    visible: true
    title: "Omacam"
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    // Defer creating VideoOutput until after the window is shown so Qt Multimedia's
    // hardware decoder probe never blocks startup.
    property bool viewfinderReady: false
    property bool toastVisible: false

    Component.onCompleted: Qt.callLater(function() { win.viewfinderReady = true })

    function statusText() {
        switch (backend.statusKind) {
        case "saved":
            return qsTr("Saved %1").arg(backend.statusDetail)
        case "savedAndCopied":
            return qsTr("Saved and copied %1").arg(backend.statusDetail)
        case "copied":
            return qsTr("Copied to clipboard")
        case "saveError":
            return qsTr("Could not save photo: %1").arg(backend.statusDetail)
        case "captureError":
            return backend.statusDetail !== ""
                ? qsTr("Could not capture photo: %1").arg(backend.statusDetail)
                : qsTr("Camera is not ready yet")
        default:
            return ""
        }
    }

    readonly property bool statusIsError: backend.statusKind === "saveError" || backend.statusKind === "captureError"

    Timer {
        id: toastTimer
        interval: 3500
        onTriggered: win.toastVisible = false
    }

    Connections {
        target: backend
        function onStatusChanged() {
            if (backend.statusKind === "") {
                win.toastVisible = false
                toastTimer.stop()
            } else {
                win.toastVisible = true
                toastTimer.restart()
            }
        }
        function onCaptureRevisionChanged() {
            flashAnimation.restart()
        }
    }

    Shortcut { sequence: "?"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Q"; onActivated: Qt.quit() }
    Shortcut { sequence: "Space"; enabled: !help.opened; onActivated: backend.triggerShutter() }
    Shortcut { sequence: "Return"; enabled: !help.opened; onActivated: backend.triggerShutter() }
    Shortcut { sequence: "Escape"; enabled: !help.opened && backend.countdownRemaining > 0; onActivated: backend.cancelCountdown() }
    Shortcut { sequence: "T"; enabled: !help.opened; onActivated: backend.cycleTimer() }
    Shortcut { sequence: "M"; enabled: !help.opened; onActivated: backend.toggleMirror() }
    Shortcut { sequence: "C"; enabled: !help.opened && backend.cameraCount > 1; onActivated: backend.nextCamera() }
    Shortcut { sequence: "Ctrl+C"; enabled: !help.opened && backend.hasLastPhoto; onActivated: backend.copyLastPhoto() }
    Shortcut { sequence: "A"; enabled: !help.opened; onActivated: backend.toggleAutoCopy() }

    // Right-to-left languages mirror the window; the Translator sets the
    // application's layout direction.
    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // Main camera viewfinder canvas.
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                Rectangle {
                    id: stage
                    anchors.fill: parent
                    anchors.margins: 16
                    anchors.bottomMargin: 8
                    radius: theme.radius
                    clip: true
                    color: (backend.hasCamera && backend.cameraError === "")
                        ? "#0c0e12"
                        : (theme.colors.lighter_background || theme.background)
                    border.width: 1
                    border.color: theme.colors.selection

                    Loader {
                        id: viewfinderLoader
                        objectName: "viewfinderLoader"
                        anchors.fill: parent
                        active: win.viewfinderReady && backend.hasCamera && backend.cameraError === ""
                        source: "qrc:/Viewfinder.qml"
                    }

                    // Empty or error state: explain what is wrong rather than showing a blank pane.
                    ColumnLayout {
                        objectName: "emptyState"
                        anchors.centerIn: parent
                        width: Math.min(parent.width - 48, 420)
                        spacing: 12
                        visible: !backend.hasCamera || backend.cameraError !== ""

                        Label {
                            objectName: "emptyTitle"
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            text: !backend.hasCamera ? qsTr("No camera found") : qsTr("Camera unavailable")
                            font.pixelSize: 22
                            font.bold: true
                        }

                        Label {
                            objectName: "emptyDetail"
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.Wrap
                            color: theme.colors.muted || theme.foreground
                            text: !backend.hasCamera
                                ? qsTr("Connect a webcam and try again.")
                                : backend.cameraError
                        }

                        Button {
                            id: retryButton
                            objectName: "retryButton"
                            Layout.alignment: Qt.AlignHCenter
                            Layout.topMargin: 6
                            text: qsTr("Retry")
                            highlighted: true
                            Material.roundedScale: theme.radius
                            focusPolicy: Qt.NoFocus
                            onClicked: backend.retryCamera()
                            contentItem: Label {
                                text: retryButton.text
                                font: retryButton.font
                                color: theme.accentForeground
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                    }

                    // Countdown overlay centered over the viewfinder.
                    ColumnLayout {
                        objectName: "countdownOverlay"
                        anchors.centerIn: parent
                        spacing: 14
                        visible: backend.countdownRemaining > 0

                        Rectangle {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.preferredWidth: 112
                            Layout.preferredHeight: 112
                            radius: 56
                            color: "#cc000000"
                            border.width: 3
                            border.color: theme.accent

                            Label {
                                objectName: "countdownLabel"
                                anchors.centerIn: parent
                                text: {
                                    void translator.language
                                    return backend.countdownRemaining > 0
                                        ? backend.countdownRemaining.toLocaleString(Qt.locale(), "f", 0)
                                        : ""
                                }
                                color: "#ffffff"
                                font.pixelSize: 52
                                font.bold: true
                            }
                        }

                        Rectangle {
                            Layout.alignment: Qt.AlignHCenter
                            implicitWidth: cancelHint.implicitWidth + 24
                            implicitHeight: cancelHint.implicitHeight + 12
                            radius: theme.radius
                            color: "#cc000000"

                            Label {
                                id: cancelHint
                                anchors.centerIn: parent
                                text: qsTr("Press Esc to cancel")
                                color: "#ffffff"
                                font.pixelSize: 13
                            }
                        }
                    }

                    // Brief shutter flash when a photo is captured.
                    Rectangle {
                        id: flashOverlay
                        anchors.fill: parent
                        color: "#ffffff"
                        opacity: 0
                        visible: opacity > 0

                        SequentialAnimation {
                            id: flashAnimation
                            NumberAnimation {
                                target: flashOverlay
                                property: "opacity"
                                from: 0.85
                                to: 0.0
                                duration: 220
                                easing.type: Easing.OutQuad
                            }
                        }
                    }

                    // Non-intrusive toast showing save/copy feedback and a quick Copy action.
                    Rectangle {
                        id: toast
                        objectName: "statusToast"
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 16
                        visible: win.toastVisible && backend.statusKind !== ""
                        width: Math.min(toastRow.implicitWidth + 28, parent.width - 32)
                        height: toastRow.implicitHeight + 16
                        radius: theme.radius
                        color: theme.background
                        border.width: 1
                        border.color: win.statusIsError ? (theme.colors.red || "#ef4444") : theme.colors.selection

                        RowLayout {
                            id: toastRow
                            anchors.fill: parent
                            anchors.leftMargin: 14
                            anchors.rightMargin: 14
                            anchors.topMargin: 8
                            anchors.bottomMargin: 8
                            spacing: 10

                            Rectangle {
                                Layout.preferredWidth: 8
                                Layout.preferredHeight: 8
                                radius: 4
                                color: win.statusIsError ? (theme.colors.red || "#ef4444") : theme.accent
                            }

                            Label {
                                objectName: "statusLabel"
                                Layout.fillWidth: true
                                text: win.statusText()
                                elide: Text.ElideMiddle
                                font.pixelSize: 13
                            }

                            Button {
                                id: toastCopyButton
                                objectName: "toastCopyButton"
                                visible: backend.statusKind === "saved" && backend.hasLastPhoto
                                flat: true
                                implicitWidth: toastCopyLabel.implicitWidth + 16
                                implicitHeight: 28
                                leftPadding: 8
                                rightPadding: 8
                                topPadding: 0
                                bottomPadding: 0
                                Material.roundedScale: theme.radius
                                focusPolicy: Qt.NoFocus
                                text: qsTr("Copy")
                                onClicked: backend.copyLastPhoto()
                                contentItem: Label {
                                    id: toastCopyLabel
                                    text: toastCopyButton.text
                                    font.pixelSize: 13
                                    font.bold: true
                                    color: theme.accent
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                            }
                        }
                    }
                }
            }

            // Minimalist bottom control bar: camera on left, shutter centered, toggles on right.
            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: 84

                // Left: camera selector.
                RowLayout {
                    anchors.left: parent.left
                    anchors.leftMargin: 16
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.max(0, parent.width / 2 - 48)
                    spacing: 8

                    Button {
                        id: cameraButton
                        objectName: "cameraButton"
                        visible: backend.cameraCount > 1
                        Layout.maximumWidth: parent.width
                        flat: true
                        Material.roundedScale: theme.radius
                        focusPolicy: Qt.NoFocus
                        text: backend.currentCameraName
                        onClicked: backend.nextCamera()
                        background: Rectangle {
                            radius: theme.radius
                            color: cameraButton.down
                                ? theme.colors.selection
                                : (cameraButton.hovered ? theme.colors.lighter_background : "transparent")
                            border.width: 1
                            border.color: theme.colors.selection
                        }
                        contentItem: RowLayout {
                            spacing: 6
                            Label {
                                Layout.fillWidth: true
                                text: backend.currentCameraName
                                elide: Text.ElideRight
                                font.pixelSize: 13
                                color: theme.foreground
                            }
                            Label {
                                text: {
                                    void translator.language
                                    const current = Number(backend.currentCameraIndex + 1)
                                    const total = Number(backend.cameraCount)
                                    return "%1/%2"
                                        .arg(current.toLocaleString(Qt.locale(), "f", 0))
                                        .arg(total.toLocaleString(Qt.locale(), "f", 0))
                                }
                                font.pixelSize: 12
                                color: theme.accent
                                font.bold: true
                            }
                        }
                    }

                    Label {
                        objectName: "singleCameraLabel"
                        visible: backend.cameraCount === 1
                        Layout.fillWidth: true
                        text: backend.currentCameraName
                        elide: Text.ElideRight
                        font.pixelSize: 13
                        color: theme.colors.muted || theme.foreground
                    }

                    Item { Layout.fillWidth: true }
                }

                // Center: circular shutter button.
                AbstractButton {
                    id: shutterButton
                    objectName: "shutterButton"
                    anchors.centerIn: parent
                    width: 58
                    height: 58
                    focusPolicy: Qt.NoFocus
                    enabled: backend.hasCamera && backend.cameraError === "" && !backend.saving
                    onClicked: backend.triggerShutter()

                    contentItem: Item {
                        Rectangle {
                            anchors.fill: parent
                            radius: width / 2
                            color: "transparent"
                            border.width: 3
                            border.color: !shutterButton.enabled
                                ? theme.colors.selection
                                : (backend.countdownRemaining > 0
                                    ? (theme.colors.red || "#ef4444")
                                    : theme.accent)

                            Rectangle {
                                anchors.centerIn: parent
                                width: backend.countdownRemaining > 0 ? 22 : (shutterButton.down ? 40 : 44)
                                height: width
                                radius: backend.countdownRemaining > 0 ? Math.min(4, theme.radius) : width / 2
                                color: !shutterButton.enabled
                                    ? theme.colors.selection
                                    : (backend.countdownRemaining > 0
                                        ? (theme.colors.red || "#ef4444")
                                        : theme.accent)

                                Behavior on width {
                                    NumberAnimation { duration: 100; easing.type: Easing.OutQuad }
                                }
                            }
                        }
                    }
                }

                // Right: timer, mirror, and auto-copy toggles.
                RowLayout {
                    anchors.right: parent.right
                    anchors.rightMargin: 16
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 8

                    Button {
                        id: timerButton
                        objectName: "timerButton"
                        highlighted: backend.timerSeconds > 0
                        Material.roundedScale: theme.radius
                        focusPolicy: Qt.NoFocus
                        leftPadding: 12
                        rightPadding: 12
                        text: {
                            void translator.language
                            return backend.timerSeconds > 0
                                ? qsTr("%1s").arg(backend.timerSeconds.toLocaleString(Qt.locale(), "f", 0))
                                : qsTr("Timer")
                        }
                        onClicked: backend.cycleTimer()
                        background: Rectangle {
                            radius: theme.radius
                            color: timerButton.highlighted
                                ? theme.accent
                                : (timerButton.hovered ? theme.colors.lighter_background : "transparent")
                            border.width: 1
                            border.color: timerButton.highlighted ? theme.accent : theme.colors.selection
                        }
                        contentItem: Label {
                            text: timerButton.text
                            font.pixelSize: 13
                            font.bold: timerButton.highlighted
                            color: timerButton.highlighted ? theme.accentForeground : theme.foreground
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }

                    Button {
                        id: mirrorButton
                        objectName: "mirrorButton"
                        highlighted: backend.mirrored
                        Material.roundedScale: theme.radius
                        focusPolicy: Qt.NoFocus
                        leftPadding: 12
                        rightPadding: 12
                        text: qsTr("Mirror")
                        onClicked: backend.toggleMirror()
                        background: Rectangle {
                            radius: theme.radius
                            color: mirrorButton.highlighted
                                ? theme.accent
                                : (mirrorButton.hovered ? theme.colors.lighter_background : "transparent")
                            border.width: 1
                            border.color: mirrorButton.highlighted ? theme.accent : theme.colors.selection
                        }
                        contentItem: Label {
                            text: mirrorButton.text
                            font.pixelSize: 13
                            font.bold: mirrorButton.highlighted
                            color: mirrorButton.highlighted ? theme.accentForeground : theme.foreground
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }

                    Button {
                        id: autoCopyButton
                        objectName: "autoCopyButton"
                        highlighted: backend.autoCopy
                        Material.roundedScale: theme.radius
                        focusPolicy: Qt.NoFocus
                        leftPadding: 12
                        rightPadding: 12
                        text: qsTr("Auto-copy")
                        onClicked: backend.toggleAutoCopy()
                        background: Rectangle {
                            radius: theme.radius
                            color: autoCopyButton.highlighted
                                ? theme.accent
                                : (autoCopyButton.hovered ? theme.colors.lighter_background : "transparent")
                            border.width: 1
                            border.color: autoCopyButton.highlighted ? theme.accent : theme.colors.selection
                        }
                        contentItem: Label {
                            text: autoCopyButton.text
                            font.pixelSize: 13
                            font.bold: autoCopyButton.highlighted
                            color: autoCopyButton.highlighted ? theme.accentForeground : theme.foreground
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                }
            }
        }
    }

    Popup {
        id: help
        objectName: "help"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        padding: 24
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }

        ColumnLayout {
            spacing: 8
            // A popup is not an Item and doesn't inherit the window's
            // mirroring, so its content opts in.
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Repeater {
                model: [
                    { keys: "Space", action: qsTr("Take photo") },
                    { keys: "Esc", action: qsTr("Cancel timer") },
                    { keys: "T", action: qsTr("Cycle timer") },
                    { keys: "M", action: qsTr("Toggle mirror") },
                    { keys: "C", action: qsTr("Switch camera") },
                    { keys: "Ctrl+C", action: qsTr("Copy last photo") },
                    { keys: "A", action: qsTr("Toggle auto-copy") },
                    { keys: "?", action: qsTr("Show or hide the shortcuts") },
                    { keys: "Q", action: qsTr("Quit") }
                ]
                delegate: RowLayout {
                    required property var modelData
                    spacing: 24

                    Label {
                        Layout.preferredWidth: 72
                        text: modelData.keys
                        color: theme.accent
                        font.bold: true
                    }
                    Label { text: modelData.action }
                }
            }
        }
    }
}
