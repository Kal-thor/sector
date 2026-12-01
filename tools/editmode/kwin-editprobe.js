// Temporary probe: log window add/activate and show-desktop changes with timestamps.
function d(w) { return w ? (w.resourceClass + "|" + w.caption + "|normal=" + w.normalWindow + "|dock=" + w.dock + "|popup=" + w.popupWindow + "|appletPopup=" + w.appletPopup + "|tooltip=" + w.tooltip + "|special=" + w.specialWindow + "|" + w.frameGeometry.x + "," + w.frameGeometry.y + " " + w.frameGeometry.width + "x" + w.frameGeometry.height) : "null"; }
workspace.windowAdded.connect(function (w) { console.warn("EDITPROBE added " + Date.now() + " " + d(w)); });
workspace.windowRemoved.connect(function (w) { console.warn("EDITPROBE removed " + Date.now() + " " + d(w)); });
workspace.windowActivated.connect(function (w) { console.warn("EDITPROBE activated " + Date.now() + " " + d(w)); });
// showingDesktop is polled by editprobe.sh
