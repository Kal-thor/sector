const restore = [];
workspace.showingDesktop = false;
for (const w of workspace.windowList()) {
    if (w.normalWindow && !w.minimized) { restore.push(String(w.internalId)); w.minimized = true; }
}
console.info('FENCES_MINIMIZED_TEST', JSON.stringify(restore));
