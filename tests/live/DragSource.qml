import QtQuick
import QtQuick.Window
import org.kde.layershell 1.0 as LayerShell
// Live-test drag source: offers a file URL with Copy|Link only (never Move).
// A small layer-shell surface, so tiling scripts cannot maximize it over the fence.
Window {
    id: win
    width: 260; height: 160; visible: false; title: "Fences drag source"
    color: "#203040"
    LayerShell.Window.layer: LayerShell.Window.LayerTop
    LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorRight
    LayerShell.Window.margins.top: 40
    LayerShell.Window.margins.right: 40
    LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityNone
    LayerShell.Window.scope: "fences-drag-source"
    Component.onCompleted: visible = true
    Rectangle {
        id: tile
        x: 60; y: 40; width: 140; height: 80; radius: 8; color: "#4a90d9"
        Text { anchors.centerIn: parent; text: "drag me"; color: "white" }
        Drag.dragType: Drag.Automatic
        Drag.supportedActions: Qt.CopyAction | Qt.LinkAction
        Drag.mimeData: { "text/uri-list": Qt.application.arguments[Qt.application.arguments.length-1] + "\r\n" }
        Drag.onDragFinished: action => console.warn("SOURCE finished", action)
        DragHandler { target: null; onActiveChanged: { console.warn("SOURCE handler", active); if (active) tile.Drag.active = true } }
        TapHandler { onPressedChanged: console.warn("SOURCE pressed", pressed) }
        Drag.onActiveChanged: console.warn("SOURCE drag active", Drag.active)
    }
}
