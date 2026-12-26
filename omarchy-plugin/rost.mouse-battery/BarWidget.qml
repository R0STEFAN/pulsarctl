import QtQuick
import Quickshell.Io
import qs.Commons
import qs.Commons as Commons
import qs.Ui

BarWidget {
  id: root
  moduleName: "rost.mouse-battery"
  implicitWidth: button.implicitWidth
  implicitHeight: button.implicitHeight

  property int level: -1
  property bool charging: false
  property int chargingRaw: 0
  property int voltageMv: 0
  property bool connected: false
  property bool hasReading: false
  property bool wired: false
  property string errorCode: ""
  property bool popupOpen: false
  property bool refreshing: false
  property bool pendingRefresh: false
  property bool alive: true
  property int missCount: 0

  readonly property bool isLow: hasReading && connected && !charging && level <= 15
  readonly property bool isWarning: hasReading && connected && !charging && level > 15 && level <= 25
  readonly property bool isFull: hasReading && connected && (chargingRaw === 2 || (charging && level >= 100))
  readonly property bool isVertical: bar ? bar.vertical : false

  readonly property string scriptPath: {
    var url = String(Qt.resolvedUrl("read_mouse_battery.py"))
    if (url.indexOf("file://") === 0) return decodeURIComponent(url.slice(7))
    return url
  }

  readonly property string mouseGlyph: "\u{F037D}"
  readonly property string boltGlyph: "\u{F140B}"

  readonly property string barLabel: {
    if (!hasReading) return root.isVertical ? (mouseGlyph + "\n—") : (mouseGlyph + " —")
    var pct = Commons.I18n.formatNumber(level) + "%"
    if (root.isVertical) {
      return charging ? (mouseGlyph + "\n" + boltGlyph + "\n" + pct) : (mouseGlyph + "\n" + pct)
    }
    return charging ? (mouseGlyph + " " + boltGlyph + " " + pct) : (mouseGlyph + " " + pct)
  }

  readonly property color labelColor: {
    if (charging && connected) return Commons.Color.accent
    if (isWarning) return Commons.Color.warning
    return bar ? bar.barForeground : Commons.Color.foreground
  }

  readonly property string statusText: {
    if (errorCode === "permission_denied") return strings.t("status.permissionDenied")
    if (errorCode === "device_not_found") return strings.t("status.notFound")
    if (!hasReading) return connected ? strings.t("status.unavailable") : strings.t("status.sleeping")
    if (!connected) return strings.t("status.sleeping")
    if (isFull) return strings.t("status.full")
    if (charging) return strings.t("status.charging")
    return strings.t("status.discharging")
  }

  readonly property string tooltipContent: {
    var dev = sanitizeText(strings.t("device"))
    var st = sanitizeText(statusText)
    if (!hasReading) return sanitizeText(strings.t("tooltip.offline").arg(dev).arg(st))
    var pct = Commons.I18n.formatNumber(level)
    if (!connected) return sanitizeText(strings.t("tooltip.lastKnown").arg(dev).arg(pct).arg(st))
    return sanitizeText(strings.t("tooltip.reading").arg(dev).arg(pct).arg(st))
  }

  function sanitizeText(value) {
    return String(value || "").replace(/[<>]/g, "")
  }

  function close() {
    popupOpen = false
  }

  function refresh() {
    if (!scriptPath) return
    if (pollProc.running) {
      pendingRefresh = true
      return
    }
    pendingRefresh = false
    refreshing = true
    pollProc.command = ["python3", scriptPath]
    pollProc.running = true
  }

  function applyResult(text) {
    var trimmed = String(text || "").trim()
    if (!trimmed) {
      connected = false
      errorCode = "empty"
      return
    }
    var data
    try {
      data = JSON.parse(trimmed)
    } catch (e) {
      connected = false
      errorCode = "parse_error"
      return
    }
    if (!data || typeof data !== "object") return

    if (data.ok === true && data.connected === true) {
      var parsedLevel = Number(data.level)
      if (!isNaN(parsedLevel) && parsedLevel >= 0 && parsedLevel <= 100) {
        level = Math.round(parsedLevel)
        hasReading = true
      }
      charging = Boolean(data.charging)
      var rawCharge = Number(data.chargingRaw)
      chargingRaw = (!isNaN(rawCharge) && rawCharge >= 0 && rawCharge <= 10) ? Math.round(rawCharge) : (charging ? 1 : 0)
      var mv = Number(data.voltageMv)
      voltageMv = (!isNaN(mv) && mv >= 2500 && mv <= 5000) ? Math.round(mv) : 0
      wired = Boolean(data.wired)
      connected = true
      missCount = 0
      errorCode = ""
      return
    }

    var err = (data.ok === true && data.connected === false) ? "" : String(data.error || "no_response")
    if (err === "permission_denied" || err === "device_not_found") {
      missCount = 2
      connected = false
      errorCode = err
      return
    }
    missCount = Math.min(missCount + 1, 10)
    if (missCount >= 2 || !hasReading) {
      connected = false
    }
    errorCode = err === "no_response" ? err : ""
  }

  Translations {
    id: strings
    directory: Qt.resolvedUrl("i18n")
  }

  Process {
    id: pollProc
    stdout: StdioCollector {
      waitForEnd: true
      onStreamFinished: root.applyResult(text)
    }
    onExited: {
      root.refreshing = false
      if (root.pendingRefresh && root.alive) {
        root.pendingRefresh = false
        hotplugDebounce.restart()
      }
    }
  }

  // React immediately when the USB cable (379a:3906) or receiver (379a:3907) is plugged/unplugged.
  Process {
    id: udevMonitorProc
    command: ["/usr/bin/stdbuf", "-oL", "/usr/bin/udevadm", "monitor", "--udev", "--subsystem-match=hidraw"]
    running: root.alive
    stdout: SplitParser {
      splitMarker: "\n"
      onRead: function(line) {
        var text = String(line || "").toUpperCase()
        if (text.indexOf("379A") === -1) return
        if (text.indexOf(" ADD ") !== -1 || text.indexOf(" REMOVE ") !== -1 || text.indexOf("CHANGE") !== -1) {
          hotplugDebounce.restart()
        }
      }
    }
    onRunningChanged: {
      if (!running && root.alive) monitorRestartTimer.restart()
    }
  }

  Timer {
    id: hotplugDebounce
    interval: 700
    repeat: false
    onTriggered: root.refresh()
  }

  Timer {
    id: monitorRestartTimer
    interval: 5000
    repeat: false
    onTriggered: {
      if (root.alive && !udevMonitorProc.running) udevMonitorProc.running = true
    }
  }

  Timer {
    id: pollTimer
    interval: (root.popupOpen || root.charging) ? 10000 : 30000
    running: true
    repeat: true
    onTriggered: root.refresh()
  }

  Component.onCompleted: root.refresh()
  Component.onDestruction: {
    root.alive = false
    udevMonitorProc.running = false
  }

  WidgetButton {
    id: button
    anchors.fill: parent
    bar: root.bar
    text: root.barLabel
    foreground: root.labelColor
    active: root.isLow
    dimmed: !root.connected
    tooltipText: root.tooltipContent
    onPressed: function(mouseButton) {
      if (mouseButton === Qt.RightButton) {
        root.refresh()
      } else if (mouseButton === Qt.MiddleButton) {
        if (root.bar) root.bar.run("pulsarctl")
      } else {
        root.popupOpen = !root.popupOpen
        if (root.popupOpen) root.refresh()
      }
    }
  }

  PopupCard {
    id: popup
    anchorItem: root
    bar: root.bar
    owner: root
    open: root.popupOpen
    contentWidth: popup.fittedContentWidth(Style.space(260))
    contentHeight: popup.fittedContentHeight(column.implicitHeight)

    Column {
      id: column
      width: parent.width
      spacing: Style.space(10)

      Row {
        width: parent.width
        spacing: Style.space(8)

        Text {
          textFormat: Text.PlainText
          text: root.mouseGlyph
          color: root.charging && root.connected ? Commons.Color.accent : (root.isLow ? Commons.Color.urgent : Commons.Color.popups.text)
          font.family: Style.font.family
          font.pixelSize: Style.font.title
          anchors.verticalCenter: parent.verticalCenter
        }

        Column {
          width: parent.width - Style.space(32)
          spacing: Style.space(2)

          Text {
            textFormat: Text.PlainText
            text: strings.t("device")
            color: Commons.Color.popups.text
            font.family: Style.font.family
            font.pixelSize: Style.font.body
            font.bold: true
            elide: Text.ElideRight
            width: parent.width
          }

          Text {
            textFormat: Text.PlainText
            text: root.statusText
            color: Commons.Color.muted
            font.family: Style.font.family
            font.pixelSize: Style.font.caption
            elide: Text.ElideRight
            width: parent.width
          }
        }
      }

      Row {
        width: parent.width
        spacing: Style.space(6)

        Text {
          textFormat: Text.PlainText
          text: root.hasReading ? (Commons.I18n.formatNumber(root.level) + "%") : "—"
          color: root.isLow ? Commons.Color.urgent : (root.charging && root.connected ? Commons.Color.accent : Commons.Color.popups.text)
          font.family: Style.font.family
          font.pixelSize: Style.font.display
          font.bold: true
        }

        Text {
          visible: root.charging && root.connected
          textFormat: Text.PlainText
          text: root.boltGlyph
          color: Commons.Color.accent
          font.family: Style.font.family
          font.pixelSize: Style.font.subtitle
          anchors.verticalCenter: parent.verticalCenter
        }
      }

      Rectangle {
        width: parent.width
        height: Style.space(8)
        radius: height / 2
        color: Qt.rgba(Commons.Color.popups.text.r, Commons.Color.popups.text.g, Commons.Color.popups.text.b, 0.14)
        clip: true

        Rectangle {
          height: parent.height
          radius: parent.radius
          width: root.hasReading ? Math.max(height, parent.width * Math.max(0, Math.min(100, root.level)) / 100) : 0
          color: root.isLow ? Commons.Color.urgent : (root.charging && root.connected ? Commons.Color.accent : (root.isWarning ? Commons.Color.warning : Commons.Color.popups.text))

          Behavior on width {
            NumberAnimation {
              duration: Style.duration(180)
              easing.type: Easing.Bezier
              easing.bezierCurve: Style.easeOut
            }
          }
        }
      }

      Column {
        width: parent.width
        spacing: Style.space(4)

        Row {
          width: parent.width
          visible: root.voltageMv > 0

          Text {
            textFormat: Text.PlainText
            text: strings.t("label.voltage")
            color: Commons.Color.muted
            font.family: Style.font.family
            font.pixelSize: Style.font.caption
            width: parent.width * 0.5
          }

          Text {
            textFormat: Text.PlainText
            text: Commons.I18n.formatNumber(root.voltageMv / 1000.0, 2) + " V"
            color: Commons.Color.popups.text
            font.family: Style.font.family
            font.pixelSize: Style.font.caption
            horizontalAlignment: Text.AlignRight
            width: parent.width * 0.5
          }
        }

        Row {
          width: parent.width
          visible: root.connected

          Text {
            textFormat: Text.PlainText
            text: strings.t("label.connection")
            color: Commons.Color.muted
            font.family: Style.font.family
            font.pixelSize: Style.font.caption
            width: parent.width * 0.5
          }

          Text {
            textFormat: Text.PlainText
            text: root.wired ? strings.t("connection.wired") : strings.t("connection.wireless")
            color: Commons.Color.popups.text
            font.family: Style.font.family
            font.pixelSize: Style.font.caption
            horizontalAlignment: Text.AlignRight
            width: parent.width * 0.5
          }
        }
      }

      Column {
        width: parent.width
        spacing: Style.space(6)

        Button {
          width: parent.width
          text: strings.t("action.openApp")
          onClicked: {
            root.close()
            if (root.bar) root.bar.run("pulsarctl")
          }
        }

        Button {
          width: parent.width
          text: strings.t("action.refresh")
          enabled: !root.refreshing
          onClicked: root.refresh()
        }
      }
    }
  }
}
