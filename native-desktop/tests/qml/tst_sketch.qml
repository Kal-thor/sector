import QtQuick
import QtTest
import "../../package/contents/ui" as Sector

TestCase {
    id: test
    name: "SectorSketch"
    width: 800; height: 600; visible: true; when: windowShown

    property var created: []
    property var replays: []
    property var bridge: ({helperAvailable: true,
        createFence: function(screen, x, y, w, h) { test.created.push([screen, x, y, w, h]); return true; }})

    Component { id: factory; Sector.SectorSketch {} }
    function make(available) {
        created = []; replays = [];
        var b = available === false ? {helperAvailable: false, createFence: bridge.createFence} : bridge;
        return createTemporaryObject(factory, test, {bridge: b, screenName: "Test-1",
            replayMenu: function(x, y, m) { test.replays.push([x, y, m]); }});
    }
    function m(x, y, mods) { return {x: x, y: y, modifiers: mods === undefined ? Qt.NoModifier : mods}; }

    function test_plainRightClickReplaysDesktopMenu() {
        var s = make();
        verify(s.begin(m(40, 50)));
        verify(s.update(m(41, 51))); // within the drag threshold
        verify(!s.active);
        verify(s.finish(m(41, 51)));
        compare(replays, [[40, 50, Qt.NoModifier]]);
        verify(!s.menu.opened); compare(created.length, 0);
    }
    function test_dragSketchesAndCreatesFence() {
        var s = make();
        verify(s.begin(m(10, 20)));
        s.update(m(210, 170));
        verify(s.active); verify(s.band.visible);
        compare([s.band.x, s.band.y, s.band.width, s.band.height], [10, 20, 200, 150]);
        verify(s.finish(m(210, 170)));
        compare(replays.length, 0);
        tryCompare(s.menu, "opened", true);
        s.menu.itemAt(0).triggered();
        compare(created, [["Test-1", 10, 20, 200, 150]]);
        s.menu.close();
        tryCompare(s, "active", false);
    }
    function test_reverseDragAndCancel() {
        var s = make();
        s.begin(m(300, 300)); s.update(m(100, 50));
        compare([s.band.x, s.band.y, s.band.width, s.band.height], [100, 50, 200, 250]);
        s.update(m(-40, 900)); // clamped to the desktop
        compare([s.band.x, s.band.y, s.band.width, s.band.height], [0, 300, 300, 300]);
        s.finish(m(-40, 900));
        tryCompare(s.menu, "opened", true);
        s.menu.itemAt(1).triggered(); s.menu.close();
        tryCompare(s, "active", false);
        compare(created.length, 0);
    }
    function test_inactiveWithoutHelperOrWithModifiers() {
        var s = make(false);
        verify(!s.begin(m(10, 10)));
        verify(!s.update(m(200, 200))); verify(!s.finish(m(200, 200)));
        s = make();
        verify(!s.begin(m(10, 10, Qt.ControlModifier)));
        verify(s.begin(m(10, 10))); s.cancel();
        verify(!s.finish(m(200, 200)));
        compare(replays.length, 0);
    }
}
