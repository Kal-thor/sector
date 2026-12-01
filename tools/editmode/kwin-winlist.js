var out = [];
var ws = workspace.windowList();
for (var i = 0; i < ws.length; i++) {
    var w = ws[i];
    if (w.desktopWindow || w.resourceClass == "sector" || w.resourceName == "sector")
        out.push(w.resourceClass + "|" + w.caption + "|desktopWindow=" + w.desktopWindow + "|layer=" + w.layer + "|wantsInput=" + w.wantsInput + "|acceptsFocus=" + w.acceptsFocus + "|onAll=" + w.onAllDesktops + "|stack=" + w.stackingOrder);
}
console.warn("WINLIST " + out.join(" ;; "));
