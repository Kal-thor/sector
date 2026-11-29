// Temporary observer owned by the running helper; never changes windows or layouts.
// Hidden docks are included on purpose: KWin keeps an auto-hidden panel's
// shown frame while hidden, so fences keep that space reserved (no jumping,
// never covered when the panel slides back). Removed panels leave windowList.
function report() {
    const panels = workspace.windowList().filter(w => w.dock && String(w.resourceClass) === "plasmashell").map(w => ({x:w.frameGeometry.x,y:w.frameGeometry.y,width:w.frameGeometry.width,height:w.frameGeometry.height}));
    callDBus("io.github.kal_thor.sector", "/Fences", "io.github.kal_thor.sector", "PanelGeometry", JSON.stringify(panels));
}
function watch(w) {
    if (w.dock) { w.frameGeometryChanged.connect(report); w.hiddenChanged.connect(report); }
    report();
}
workspace.windowAdded.connect(watch);
workspace.windowRemoved.connect(report);
workspace.windowList().forEach(watch);
report();
