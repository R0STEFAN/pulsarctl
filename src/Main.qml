import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 680
    height: 820
    minimumWidth: 540
    minimumHeight: 620
    visible: true
    title: qsTr("Pulsar 3")
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    property bool showHelp: false
    readonly property color cardColor: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, theme.light ? 0.05 : 0.06)
    readonly property color borderColor: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, theme.light ? 0.14 : 0.12)
    readonly property color mutedText: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.65)
    readonly property color gradColor: backend.batteryGradientColor
    readonly property color activeDisplayColor: backend.batterySyncEnabled ? backend.batteryGradientColor : backend.lightColor

    readonly property var lightModes: [
        { id: 0, label: qsTr("Off") },
        { id: 1, label: qsTr("Wave") },
        { id: 2, label: qsTr("Breath") },
        { id: 3, label: qsTr("Solid") },
        { id: 4, label: qsTr("Neon") },
        { id: 5, label: qsTr("Dazzle") },
        { id: 6, label: qsTr("Laser") }
    ]

    readonly property var presetColors: [
        "#ff0000", "#ff7a00", "#ffff00", "#00ff00",
        "#00ffff", "#0088ff", "#aa00ff", "#ffffff"
    ]

    readonly property var pollRates: [125, 250, 500, 1000]
    readonly property var sleepChoices: [
        { sec: 30, label: qsTr("30s") },
        { sec: 60, label: qsTr("1m") },
        { sec: 120, label: qsTr("2m") },
        { sec: 300, label: qsTr("5m") },
        { sec: 600, label: qsTr("10m") }
    ]

    function statusLabel() {
        if (backend.errorCode === "permission_denied")
            return qsTr("No hidraw access (check udev rule)")
        if (backend.errorCode === "device_not_found")
            return qsTr("Receiver not found")
        if (!backend.hasReading)
            return qsTr("Sleeping or disconnected")
        if (!backend.connected)
            return qsTr("Sleeping (last reading)")
        if (backend.charging && backend.level >= 100)
            return qsTr("Fully charged")
        if (backend.charging)
            return qsTr("Charging")
        return qsTr("On battery")
    }

    function formattedVoltage() {
        var lang = translator.language
        void lang
        return backend.voltageV > 0 ? backend.voltageV.toLocaleString(Qt.locale(), 'f', 2) + " V" : ""
    }

    function formattedPercent() {
        var lang = translator.language
        void lang
        return backend.hasReading ? backend.level.toLocaleString(Qt.locale(), 'f', 0) + "%" : "—"
    }

    Shortcut {
        sequence: "R"
        onActivated: backend.refresh()
    }
    Shortcut {
        sequence: "B"
        onActivated: backend.setBatterySyncEnabled(!backend.batterySyncEnabled)
    }
    Shortcut {
        sequence: "?"
        onActivated: win.showHelp = !win.showHelp
    }
    Shortcut {
        sequence: "Escape"
        enabled: win.showHelp
        onActivated: win.showHelp = false
    }
    Shortcut {
        sequence: "Q"
        onActivated: Qt.quit()
    }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: translator.rightToLeft
        LayoutMirroring.childrenInherit: true

        Flickable {
            anchors.fill: parent
            contentWidth: width
            contentHeight: contentColumn.implicitHeight + 36
            clip: true
            boundsBehavior: Flickable.StopAtBounds

            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            ColumnLayout {
                id: contentColumn
                x: 18
                y: 18
                width: parent.width - 36
                spacing: 14

                // ---- Header / Battery Status ----
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: headerCol.implicitHeight + 32
                    radius: theme.radius
                    color: win.cardColor
                    border.color: win.borderColor
                    border.width: 1

                    ColumnLayout {
                        id: headerCol
                        anchors.fill: parent
                        anchors.margins: 16
                        spacing: 12

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12

                            Rectangle {
                                Layout.preferredWidth: 42
                                Layout.preferredHeight: 42
                                radius: Math.min(8, theme.radius)
                                color: Qt.rgba(win.activeDisplayColor.r, win.activeDisplayColor.g, win.activeDisplayColor.b, 0.18)
                                border.color: win.activeDisplayColor
                                border.width: 1

                                Rectangle {
                                    width: 14
                                    height: 20
                                    radius: 7
                                    anchors.centerIn: parent
                                    color: "transparent"
                                    border.color: win.activeDisplayColor
                                    border.width: 2

                                    Rectangle {
                                        width: 2
                                        height: 5
                                        radius: 1
                                        color: win.activeDisplayColor
                                        anchors.horizontalCenter: parent.horizontalCenter
                                        y: 4
                                    }
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2

                                Label {
                                    text: qsTr("Hator Pulsar 3 Wireless")
                                    font.pixelSize: 17
                                    font.bold: true
                                    color: theme.foreground
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }

                                RowLayout {
                                    spacing: 8
                                    Label {
                                        text: win.statusLabel()
                                        font.pixelSize: 12
                                        color: backend.charging ? theme.accent : win.mutedText
                                    }
                                    Label {
                                        visible: backend.connected
                                        text: backend.wired ? qsTr("USB cable") : qsTr("2.4 GHz")
                                        font.pixelSize: 11
                                        color: win.mutedText
                                    }
                                    Label {
                                        visible: backend.firmwareVersion !== ""
                                        text: backend.firmwareVersion
                                        font.pixelSize: 11
                                        color: win.mutedText
                                    }
                                }
                            }

                            Button {
                                text: qsTr("Refresh")
                                enabled: !backend.busy
                                Material.roundedScale: theme.radius
                                onClicked: backend.refresh()
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12

                            Label {
                                text: win.formattedPercent()
                                font.pixelSize: 32
                                font.bold: true
                                color: backend.hasReading ? (theme.light ? Qt.darker(win.gradColor, 1.45) : win.gradColor) : theme.foreground
                            }

                            Label {
                                visible: backend.voltageV > 0
                                text: win.formattedVoltage()
                                font.pixelSize: 14
                                color: win.mutedText
                                Layout.alignment: Qt.AlignBottom
                                Layout.bottomMargin: 6
                            }

                            Item { Layout.fillWidth: true }

                            Label {
                                visible: backend.charging
                                text: qsTr("Charging...")
                                font.pixelSize: 13
                                font.bold: true
                                color: theme.accent
                                Layout.alignment: Qt.AlignBottom
                                Layout.bottomMargin: 6
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 10
                            radius: Math.min(5, theme.radius)
                            color: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.12)
                            clip: true

                            Rectangle {
                                height: parent.height
                                radius: parent.radius
                                width: backend.hasReading ? Math.max(height, parent.width * Math.max(0, Math.min(100, backend.level)) / 100) : 0
                                color: win.gradColor

                                Behavior on width {
                                    NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
                                }
                            }
                        }
                    }
                }

                // ---- RGB Lighting & Battery Color Sync ----
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: rgbCol.implicitHeight + 32
                    radius: theme.radius
                    color: win.cardColor
                    border.color: win.borderColor
                    border.width: 1

                    ColumnLayout {
                        id: rgbCol
                        anchors.fill: parent
                        anchors.margins: 16
                        spacing: 12

                        Label {
                            text: qsTr("Lighting & Battery Color")
                            font.pixelSize: 14
                            font.bold: true
                            color: theme.foreground
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 1
                                Label {
                                    text: qsTr("Color follows battery level")
                                    color: theme.foreground
                                    font.pixelSize: 13
                                }
                                Label {
                                    text: qsTr("Smoothly shifts red → yellow → green based on charge")
                                    color: win.mutedText
                                    font.pixelSize: 11
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }
                            }
                            Switch {
                                checked: backend.batterySyncEnabled
                                onToggled: backend.setBatterySyncEnabled(checked)
                            }
                        }

                        // Gradient preview bar showing current battery position.
                        Item {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 22

                            Rectangle {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                height: 10
                                radius: Math.min(5, theme.radius)
                                gradient: Gradient {
                                    orientation: Gradient.Horizontal
                                    GradientStop { position: 0.0; color: "#ff0000" }
                                    GradientStop { position: 0.5; color: "#ffff00" }
                                    GradientStop { position: 1.0; color: "#00ff00" }
                                }
                            }

                            Rectangle {
                                visible: backend.hasReading
                                width: 6
                                height: 18
                                radius: Math.min(3, theme.radius)
                                anchors.verticalCenter: parent.verticalCenter
                                x: Math.max(0, Math.min(parent.width - width,
                                    (parent.width - width) * (Math.max(0, Math.min(100, backend.level)) / 100.0)))
                                color: theme.foreground
                                border.color: theme.background
                                border.width: 1
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            visible: backend.batterySyncEnabled
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 1
                                Label {
                                    text: qsTr("Breathing effect while charging")
                                    color: theme.foreground
                                    font.pixelSize: 13
                                    Layout.fillWidth: true
                                }
                                Label {
                                    text: qsTr("Pulses the mouse LED when plugged into USB")
                                    color: win.mutedText
                                    font.pixelSize: 11
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }
                            }
                            Switch {
                                checked: backend.chargingBreath
                                onToggled: backend.setChargingBreath(checked)
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            visible: backend.batterySyncEnabled && backend.chargingBreath
                            spacing: 6

                            RowLayout {
                                Layout.fillWidth: true
                                Label {
                                    text: qsTr("Custom charging breath color")
                                    color: theme.foreground
                                    font.pixelSize: 12
                                    Layout.fillWidth: true
                                }
                                Rectangle {
                                    visible: backend.chargingUseCustomColor
                                    Layout.preferredWidth: 14
                                    Layout.preferredHeight: 14
                                    radius: Math.min(4, theme.radius)
                                    color: backend.chargingColor
                                    border.color: win.borderColor
                                    border.width: 1
                                }
                                Switch {
                                    checked: backend.chargingUseCustomColor
                                    onToggled: backend.setChargingUseCustomColor(checked)
                                }
                            }

                            Flow {
                                Layout.fillWidth: true
                                spacing: 8
                                Repeater {
                                    model: win.presetColors
                                    delegate: Rectangle {
                                        required property string modelData
                                        width: 24
                                        height: 24
                                        radius: Math.min(5, theme.radius)
                                        color: modelData
                                        border.width: (backend.chargingUseCustomColor && backend.chargingColor.toString().toLowerCase() === modelData) ? 2 : 1
                                        border.color: (backend.chargingUseCustomColor && backend.chargingColor.toString().toLowerCase() === modelData)
                                                      ? theme.accent : win.borderColor
                                        opacity: backend.chargingUseCustomColor ? 1.0 : 0.45
                                        MouseArea {
                                            anchors.fill: parent
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: backend.setChargingColor(modelData)
                                        }
                                    }
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                text: qsTr("Brightness")
                                color: theme.foreground
                                font.pixelSize: 13
                                Layout.preferredWidth: 110
                            }
                            Slider {
                                id: brightnessSlider
                                Layout.fillWidth: true
                                from: 0
                                to: 9
                                stepSize: 1
                                snapMode: Slider.SnapAlways
                                value: backend.lightBrightness
                                onMoved: backend.setLightBrightness(Math.round(value))
                            }
                            Label {
                                text: Math.round(brightnessSlider.value) + "/9"
                                color: win.mutedText
                                font.pixelSize: 12
                                Layout.preferredWidth: 32
                                horizontalAlignment: Text.AlignRight
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                text: qsTr("Effect speed")
                                color: theme.foreground
                                font.pixelSize: 13
                                Layout.preferredWidth: 110
                            }
                            Slider {
                                id: speedSlider
                                Layout.fillWidth: true
                                from: 0
                                to: 9
                                stepSize: 1
                                snapMode: Slider.SnapAlways
                                value: backend.lightSpeed
                                onMoved: backend.setLightSpeed(Math.round(value))
                            }
                            Label {
                                text: Math.round(speedSlider.value) + "/9"
                                color: win.mutedText
                                font.pixelSize: 12
                                Layout.preferredWidth: 32
                                horizontalAlignment: Text.AlignRight
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                text: qsTr("Turn off LED while moving")
                                color: theme.foreground
                                font.pixelSize: 13
                                Layout.fillWidth: true
                            }
                            Switch {
                                checked: backend.movingOffLight
                                onToggled: backend.setMovingOffLight(checked)
                            }
                        }

                        Label {
                            text: qsTr("Manual mode & color (disables battery sync)")
                            font.pixelSize: 12
                            color: win.mutedText
                            Layout.topMargin: 2
                        }

                        Flow {
                            Layout.fillWidth: true
                            spacing: 6
                            Repeater {
                                model: win.lightModes
                                delegate: Button {
                                    id: modeBtn
                                    required property var modelData
                                    text: modelData.label
                                    highlighted: !backend.batterySyncEnabled && backend.lightMode === modelData.id
                                    Material.roundedScale: theme.radius
                                    contentItem: Text {
                                        text: modeBtn.text
                                        font: modeBtn.font
                                        color: modeBtn.highlighted ? theme.accentForeground : theme.foreground
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onClicked: backend.setLightMode(modelData.id)
                                }
                            }
                        }

                        Flow {
                            Layout.fillWidth: true
                            spacing: 8
                            Repeater {
                                model: win.presetColors
                                delegate: Rectangle {
                                    required property string modelData
                                    width: 28
                                    height: 28
                                    radius: Math.min(6, theme.radius)
                                    color: modelData
                                    border.width: (!backend.batterySyncEnabled && backend.lightColor.toString().toLowerCase() === modelData) ? 2 : 1
                                    border.color: (!backend.batterySyncEnabled && backend.lightColor.toString().toLowerCase() === modelData)
                                                  ? theme.accent : win.borderColor
                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: backend.setLightColor(modelData)
                                    }
                                }
                            }
                        }
                    }
                }

                // ---- Mouse Settings ----
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: cfgCol.implicitHeight + 32
                    radius: theme.radius
                    color: win.cardColor
                    border.color: win.borderColor
                    border.width: 1

                    ColumnLayout {
                        id: cfgCol
                        anchors.fill: parent
                        anchors.margins: 16
                        spacing: 12

                        Label {
                            text: qsTr("Mouse Settings")
                            font.pixelSize: 14
                            font.bold: true
                            color: theme.foreground
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                text: qsTr("Polling rate")
                                color: theme.foreground
                                font.pixelSize: 13
                                Layout.preferredWidth: 110
                            }
                            Flow {
                                Layout.fillWidth: true
                                spacing: 6
                                Repeater {
                                    model: win.pollRates
                                    delegate: Button {
                                        id: rateBtn
                                        required property int modelData
                                        text: modelData + " Hz"
                                        highlighted: backend.reportRate === modelData
                                        Material.roundedScale: theme.radius
                                        contentItem: Text {
                                            text: rateBtn.text
                                            font: rateBtn.font
                                            color: rateBtn.highlighted ? theme.accentForeground : theme.foreground
                                            horizontalAlignment: Text.AlignHCenter
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        onClicked: backend.setReportRate(modelData)
                                    }
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                text: qsTr("Debounce")
                                color: theme.foreground
                                font.pixelSize: 13
                                Layout.preferredWidth: 110
                            }
                            Slider {
                                id: debounceSlider
                                Layout.fillWidth: true
                                from: 0
                                to: 20
                                stepSize: 1
                                snapMode: Slider.SnapAlways
                                value: backend.debounceMs
                                onMoved: backend.setDebounceMs(Math.round(value))
                            }
                            Label {
                                text: Math.round(debounceSlider.value) + " ms"
                                color: win.mutedText
                                font.pixelSize: 12
                                Layout.preferredWidth: 44
                                horizontalAlignment: Text.AlignRight
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                text: qsTr("Sleep timer")
                                color: theme.foreground
                                font.pixelSize: 13
                                Layout.preferredWidth: 110
                            }
                            Flow {
                                Layout.fillWidth: true
                                spacing: 6
                                Repeater {
                                    model: win.sleepChoices
                                    delegate: Button {
                                        id: sleepBtn
                                        required property var modelData
                                        text: modelData.label
                                        highlighted: backend.sleepSeconds === modelData.sec
                                        Material.roundedScale: theme.radius
                                        contentItem: Text {
                                            text: sleepBtn.text
                                            font: sleepBtn.font
                                            color: sleepBtn.highlighted ? theme.accentForeground : theme.foreground
                                            horizontalAlignment: Text.AlignHCenter
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        onClicked: backend.setSleepSeconds(modelData.sec)
                                    }
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                text: qsTr("DPI stage")
                                color: theme.foreground
                                font.pixelSize: 13
                                Layout.preferredWidth: 110
                            }
                            Flow {
                                Layout.fillWidth: true
                                spacing: 6
                                Repeater {
                                    model: Math.max(1, backend.maxDpiStage)
                                    delegate: Button {
                                        id: dpiBtn
                                        required property int index
                                        text: String(index + 1)
                                        implicitWidth: 40
                                        highlighted: backend.currentDpiStage === index
                                        Material.roundedScale: theme.radius
                                        contentItem: Text {
                                            text: dpiBtn.text
                                            font: dpiBtn.font
                                            color: dpiBtn.highlighted ? theme.accentForeground : theme.foreground
                                            horizontalAlignment: Text.AlignHCenter
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        onClicked: backend.setCurrentDpiStage(index)
                                    }
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                text: qsTr("Motion Sync")
                                color: theme.foreground
                                font.pixelSize: 13
                                Layout.fillWidth: true
                            }
                            Switch {
                                checked: backend.motionSync
                                onToggled: backend.setMotionSync(checked)
                            }
                        }
                    }
                }

                // ---- Background Service ----
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: svcRow.implicitHeight + 28
                    radius: theme.radius
                    color: win.cardColor
                    border.color: win.borderColor
                    border.width: 1

                    RowLayout {
                        id: svcRow
                        anchors.fill: parent
                        anchors.margins: 14
                        spacing: 12

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Label {
                                text: qsTr("Background sync service")
                                font.pixelSize: 13
                                font.bold: true
                                color: theme.foreground
                            }
                            Label {
                                text: qsTr("Keeps battery RGB color updated when this window is closed")
                                font.pixelSize: 11
                                color: win.mutedText
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                        }

                        Switch {
                            checked: backend.backgroundServiceEnabled
                            onToggled: backend.setBackgroundServiceEnabled(checked)
                        }
                    }
                }
            }
        }

        // Shortcuts overlay toggled with ?.
        Rectangle {
            objectName: "help"
            visible: win.showHelp
            anchors.fill: parent
            color: Qt.rgba(0, 0, 0, 0.55)

            MouseArea {
                anchors.fill: parent
                onClicked: win.showHelp = false
            }

            Rectangle {
                anchors.centerIn: parent
                width: Math.min(340, parent.width - 40)
                implicitHeight: helpCol.implicitHeight + 32
                radius: theme.radius
                color: theme.background
                border.color: theme.accent
                border.width: 1

                ColumnLayout {
                    id: helpCol
                    anchors.fill: parent
                    anchors.margins: 16
                    spacing: 8

                    Label {
                        text: qsTr("Keyboard shortcuts")
                        font.pixelSize: 15
                        font.bold: true
                        color: theme.foreground
                    }
                    Label { text: qsTr("R — Refresh status"); color: theme.foreground; font.pixelSize: 13 }
                    Label { text: qsTr("B — Toggle battery RGB sync"); color: theme.foreground; font.pixelSize: 13 }
                    Label { text: qsTr("? — Toggle this help"); color: theme.foreground; font.pixelSize: 13 }
                    Label { text: qsTr("Q — Quit"); color: theme.foreground; font.pixelSize: 13 }
                }
            }
        }
    }
}
