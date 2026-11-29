// SPDX-FileCopyrightText: 2026 Sector contributors
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Window
import org.kde.kirigami as Kirigami

// Right-drag on empty desktop sketches a new fence, like Stardock Fences.
// A plain right-click still opens the normal desktop menu (replayed press).
// Only active while the fence helper is running; otherwise nothing changes.
Item {
    id: sketch
    anchors.fill: parent
    z: 99998

    property var bridge: null
    property var replayMenu: null // function(x, y, modifiers)
    property string screenName: Screen.name
    property bool armed: false   // right button held on blank desktop
    property bool active: false  // dragged past the threshold; band shown
    property point origin
    property int modifiers: 0
    readonly property alias band: band
    readonly property alias menu: menu

    function begin(mouse) {
        if (!bridge || !bridge.helperAvailable || mouse.modifiers !== Qt.NoModifier || menu.opened)
            return false;
        armed = true;
        active = false;
        origin = Qt.point(mouse.x, mouse.y);
        modifiers = mouse.modifiers;
        return true;
    }
    function update(mouse) {
        if (!armed)
            return false;
        if (!active && Math.abs(mouse.x - origin.x) + Math.abs(mouse.y - origin.y) < Qt.styleHints.startDragDistance)
            return true;
        active = true;
        band.x = Math.max(0, Math.min(origin.x, mouse.x));
        band.y = Math.max(0, Math.min(origin.y, mouse.y));
        band.width = Math.min(width, Math.max(origin.x, mouse.x)) - band.x;
        band.height = Math.min(height, Math.max(origin.y, mouse.y)) - band.y;
        return true;
    }
    function finish(mouse) {
        if (!armed)
            return false;
        armed = false;
        if (!active) {
            if (replayMenu)
                replayMenu(origin.x, origin.y, modifiers);
            return true;
        }
        menu.popup(sketch, mouse.x, mouse.y);
        return true;
    }
    function cancel() {
        armed = false;
        if (!menu.opened)
            active = false;
    }
    function create() {
        const p = sketch.mapToItem(null, band.x, band.y);
        bridge.createFence(screenName, Math.round(p.x), Math.round(p.y), Math.round(band.width), Math.round(band.height));
    }

    Rectangle {
        id: band
        visible: sketch.active
        radius: 10
        color: Qt.alpha(Kirigami.Theme.highlightColor, 0.22)
        border.width: 2
        border.color: Kirigami.Theme.highlightColor
        Text {
            anchors.centerIn: parent
            visible: parent.width > implicitWidth + 16 && parent.height > implicitHeight + 8
            text: "New fence"
            font.bold: true
            color: Kirigami.Theme.textColor
        }
    }

    QQC2.Menu {
        id: menu
        QQC2.MenuItem {
            objectName: "createFenceHere"
            text: "Create fence here"
            icon.name: "list-add"
            onTriggered: sketch.create()
        }
        QQC2.MenuItem {
            text: "Cancel"
            icon.name: "dialog-cancel"
        }
        onClosed: sketch.active = false
    }
}
