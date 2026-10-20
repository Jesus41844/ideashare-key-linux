import QtQuick
import Quickshell
import Quickshell.Io
import qs.Commons
import qs.Ui

// Widget de la barra para la Huawei IdeaShare Key. Todo el estado sale de
// `ideashare status --json`; el panel solo lo dibuja y lanza comandos.
Panel {
  id: root
  moduleName: "ideashare.key"
  ipcTarget: "ideashare.key"

  // Estado (lo rellena refresh())
  property bool keyConnected: false
  property string keyMode: ""
  property bool appRunning: false
  property bool projecting: false
  property string output: ""
  property int frameWidth: 0
  property int frameHeight: 0
  property int fps: 0
  property double since: 0
  property string forcedOutput: ""
  property string backend: ""
  property var outputs: []
  property double nowSec: Date.now() / 1000

  readonly property bool alwaysShow: setting("alwaysShow", false) === true
  readonly property bool shown: alwaysShow || keyConnected || appRunning
  readonly property int refreshSec: Math.max(1, Number(setting("refreshIntervalSec", 2)) || 2)

  readonly property color foreground: bar ? bar.foreground : Color.foreground
  readonly property color urgent: bar ? bar.urgent : Color.urgent
  readonly property color dim: Qt.darker(foreground, 1.55)
  readonly property string fontFamily: bar ? bar.fontFamily : Style.font.family

  // Nerd Font (Material Design): cast, cast-connected, cast-off
  readonly property string glyphIdle: String.fromCodePoint(0xf0118)
  readonly property string glyphProjecting: String.fromCodePoint(0xf0119)
  readonly property string glyphOff: String.fromCodePoint(0xf078a)
  readonly property string barGlyph: projecting ? glyphProjecting : (keyConnected ? glyphIdle : glyphOff)

  readonly property string stateText: {
    if (projecting) return "Proyectando"
    if (keyMode === "installer") return "Llave arrancando…"
    if (keyConnected && appRunning) return "Lista: pulsa el botón de la llave"
    if (keyConnected) return "Llave conectada, app cerrada"
    if (appRunning) return "App abierta, sin llave"
    return "Llave desconectada"
  }

  readonly property string tooltip: {
    if (projecting) return "IdeaShare: proyectando " + output + " · " + fps + " fps"
    return "IdeaShare: " + stateText.toLowerCase()
  }

  function duration(seconds) {
    var s = Math.max(0, Math.floor(seconds))
    var h = Math.floor(s / 3600), m = Math.floor((s % 3600) / 60)
    if (h > 0) return h + " h " + m + " min"
    if (m > 0) return m + " min"
    return s + " s"
  }

  function run(args) {
    Quickshell.execDetached(["ideashare"].concat(args))
    refreshSoon.restart()
  }

  function refresh() {
    if (!statusProc.running) statusProc.running = true
  }

  function refreshOutputs() {
    if (!outputsProc.running) outputsProc.running = true
  }

  // Clic central: pasa a la siguiente pantalla (automática → cada una → automática)
  function cycleOutput() {
    var names = outputs.map(function(o) { return o.name })
    var options = ["auto"].concat(names)
    var current = forcedOutput === "" ? "auto" : forcedOutput
    var next = options[(options.indexOf(current) + 1) % options.length]
    run(["output", next])
  }

  visible: shown
  implicitWidth: shown ? button.implicitWidth : 0
  implicitHeight: button.implicitHeight

  onOpenedChanged: if (opened) {
    refresh()
    refreshOutputs()
  }

  Process {
    id: statusProc
    command: ["ideashare", "status", "--json"]
    stdout: StdioCollector {
      onStreamFinished: {
        var s
        try { s = JSON.parse(String(text || "").trim()) } catch (e) { return }
        root.keyConnected = s.key === true
        root.keyMode = s.keyMode || ""
        root.appRunning = s.app === true
        root.projecting = s.projecting === true
        root.output = s.output || ""
        root.frameWidth = s.width || 0
        root.frameHeight = s.height || 0
        root.fps = s.fps || 0
        root.since = s.since || 0
        root.forcedOutput = s.forcedOutput || ""
        root.backend = s.backend || ""
        root.nowSec = Date.now() / 1000
      }
    }
  }

  Process {
    id: outputsProc
    command: ["ideashare", "outputs", "--json"]
    stdout: StdioCollector {
      onStreamFinished: {
        try { root.outputs = JSON.parse(String(text || "[]").trim()) } catch (e) { root.outputs = [] }
      }
    }
  }

  Timer {
    interval: root.refreshSec * 1000
    running: true
    repeat: true
    triggeredOnStart: true
    onTriggered: root.refresh()
  }

  Timer {
    id: refreshSoon
    interval: 600
    onTriggered: { root.refresh(); root.refreshOutputs() }
  }

  IpcHandler {
    target: "ideashare.key.control"
    function refresh(): string { root.refresh(); return "ok" }
    function status(): string { return root.tooltip }
  }

  BarIconButton {
    id: button
    anchors.fill: parent
    bar: root.bar
    text: root.barGlyph
    active: root.projecting
    dimmed: !root.projecting && !root.appRunning
    tooltipText: root.opened ? "" : root.tooltip
    onPressed: function(buttonCode) {
      if (buttonCode === Qt.RightButton) root.run(["toggle"])
      else if (buttonCode === Qt.MiddleButton) { root.refreshOutputs(); root.cycleOutput() }
      else root.toggle()
    }
  }

  KeyboardPanel {
    id: panel
    anchorItem: button
    owner: root
    bar: root.bar
    open: root.opened
    focusTarget: keyCatcher
    contentWidth: panel.fittedContentWidth(Style.space(340))
    contentHeight: panel.fittedContentHeight(column.implicitHeight, Style.space(520))

    PanelKeyCatcher {
      id: keyCatcher
      anchors.fill: parent
      onCloseRequested: root.close()
      onTabRequested: function(direction) { root.switchPanel(direction) }
      onTextKey: function(t) {
        if (t === "o" || t === "O") root.run(["toggle"])
        else if (t === "s" || t === "S") root.cycleOutput()
        else if (t === "r" || t === "R") { root.refresh(); root.refreshOutputs() }
      }

      Column {
        id: column
        width: parent.width
        spacing: Style.space(12)

        PanelHero {
          width: parent.width
          title: "IdeaShare Key"
          meta: root.stateText
          foreground: root.foreground
          fontFamily: root.fontFamily
          iconOpacity: root.projecting || root.appRunning ? 1.0 : 0.5
          iconComponent: Component {
            Text {
              text: root.barGlyph
              color: root.projecting ? root.urgent : root.foreground
              font.family: root.fontFamily
              font.pixelSize: Style.font.display
            }
          }
        }

        Text {
          visible: root.backend === "unsupported"
          width: parent.width
          wrapMode: Text.WordWrap
          textFormat: Text.PlainText
          text: "Este compositor no ofrece wlr-screencopy: la proyección saldrá en negro. GNOME y KDE en Wayland aún no están soportados."
          color: root.urgent
          font.family: root.fontFamily
          font.pixelSize: Style.font.bodySmall
        }

        Column {
          width: parent.width
          spacing: Style.spacing.labelGap

          InfoPair { label: "Llave"; value: root.keyMode === "projection" ? "Conectada" : (root.keyMode === "installer" ? "Arrancando" : "Desconectada") }
          InfoPair { label: "App"; value: root.appRunning ? "Abierta" : "Cerrada" }
          InfoPair { visible: root.projecting; label: "Pantalla"; value: root.output + " · " + root.frameWidth + "×" + root.frameHeight }
          InfoPair { visible: root.projecting; label: "Fluidez"; value: root.fps + " fps" }
          InfoPair { visible: root.projecting && root.since > 0; label: "Proyectando"; value: root.duration(root.nowSec - root.since) }
          InfoPair { label: "Captura"; value: root.backend === "wlr-screencopy" ? "Wayland (wlr-screencopy)" : (root.backend === "x11" ? "X11" : (root.backend === "unsupported" ? "No soportada" : "—")) }
        }

        PanelSeparator { foreground: root.foreground }

        PanelSectionHeader {
          text: "PANTALLA A PROYECTAR"
          foreground: root.foreground
          fontFamily: root.fontFamily
        }

        Flow {
          width: parent.width
          spacing: Style.space(6)

          Button {
            text: "Automática"
            selected: root.forcedOutput === ""
            bordered: true
            foreground: root.foreground
            fontFamily: root.fontFamily
            fontSize: Style.font.bodySmall
            onClicked: root.run(["output", "auto"])
          }

          Repeater {
            model: root.outputs
            Button {
              required property var modelData
              text: modelData.name + " · " + modelData.width + "×" + modelData.height
              selected: root.forcedOutput === modelData.name
              bordered: true
              foreground: root.foreground
              fontFamily: root.fontFamily
              fontSize: Style.font.bodySmall
              onClicked: root.run(["output", modelData.name])
            }
          }
        }

        PanelSeparator { foreground: root.foreground }

        Row {
          spacing: Style.space(8)

          Button {
            text: root.appRunning ? "Cerrar app" : "Abrir app"
            iconText: root.appRunning ? String.fromCodePoint(0xf0156) : String.fromCodePoint(0xf040a)
            bordered: true
            foreground: root.foreground
            fontFamily: root.fontFamily
            fontSize: Style.font.bodySmall
            onClicked: root.run(["toggle"])
          }
        }

        Text {
          width: parent.width
          wrapMode: Text.WordWrap
          textFormat: Text.PlainText
          text: "o: abrir/cerrar · s: cambiar pantalla · r: actualizar"
          color: root.dim
          font.family: root.fontFamily
          font.pixelSize: Style.font.caption
        }
      }
    }
  }

  component InfoPair: Row {
    property string label: ""
    property string value: ""

    width: parent.width
    spacing: Style.space(8)

    Text {
      textFormat: Text.PlainText
      text: parent.label
      color: root.foreground
      opacity: 0.6
      font.family: root.fontFamily
      font.pixelSize: Style.font.bodySmall
    }
    Item { width: Math.max(0, parent.width - parent.children[0].implicitWidth - parent.children[2].implicitWidth - parent.spacing * 2); height: 1 }
    Text {
      textFormat: Text.PlainText
      text: parent.value
      color: root.foreground
      font.family: root.fontFamily
      font.pixelSize: Style.font.bodySmall
      elide: Text.ElideRight
    }
  }
}
