var ids = ["{cb596835-aba9-4b35-b9ef-ef419088b4f4}", "{ca26277c-0831-4ede-b570-dd1313b62b9e}"];
var list = workspace.windowList();
for (var i = 0; i < list.length; ++i) {
    var w = list[i];
    var id = String(w.internalId);
    if (id === ids[0] || id === ids[1]) {
        w.minimized = false;
        if (id === ids[1]) workspace.activeWindow = w;
        console.info("FENCES_RESTORED", w.caption, w.minimized);
    }
}
