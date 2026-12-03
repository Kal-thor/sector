// Temporary observer owned by the running helper; loaded and unloaded with the fence surfaces.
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

// Focus guard. The fence surfaces are desktop-type windows stacked above Plasma's
// desktop, so when a Plasma popup closes (the desktop right-click menu, an edit-mode
// popup) KWin's focus fallback picks a fence surface. Plasma then has no focused
// window and drops out of edit mode straight after "Enter Edit Mode" is chosen.
// Activation that follows a closing Plasma popup within a few frames is that
// fallback, not a click on a fence, so focus goes back to Plasma's desktop.
let plasmaPopupClosedAt = 0;
workspace.windowRemoved.connect(function (w) {
    if (w && String(w.resourceClass) === "plasmashell" && !w.desktopWindow && !w.dock)
        plasmaPopupClosedAt = Date.now();
});
workspace.windowActivated.connect(function (w) {
    if (!w || String(w.resourceClass) !== "sector" || Date.now() - plasmaPopupClosedAt > 150) return;
    const desktop = workspace.windowList().find(d => d.desktopWindow && String(d.resourceClass) === "plasmashell" && d.output === w.output);
    if (desktop) workspace.activeWindow = desktop;
});
