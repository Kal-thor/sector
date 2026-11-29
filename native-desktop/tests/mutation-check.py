#!/usr/bin/env python3
"""Mutation checks: each deliberate break of FolderModel must make excludedurlstest fail."""
import filecmp
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
source = root / "vendor/plasma-desktop/containments/desktop/plugins/folder/foldermodel.cpp"
build = root / "build"
mutations = {
    "case-folding": ("return QUrl::fromLocalFile(QDir::cleanPath(path));", "return QUrl::fromLocalFile(QDir::cleanPath(path).toLower());"),
    "symlink-canonicalization": ("return QUrl::fromLocalFile(QDir::cleanPath(path));", "return QUrl::fromLocalFile(QFileInfo(path).canonicalFilePath().isEmpty() ? QDir::cleanPath(path) : QFileInfo(path).canonicalFilePath());"),
    "user-filter-bypass": ("    if (m_filterMode == NoFilter) {\n        return true;", "    if (true) {\n        return true;"),
    "wildcard-matching": ("    if (m_excludedUrls.contains(localEntryUrl(item.url()))) {", "    if (std::any_of(m_excludedUrls.cbegin(), m_excludedUrls.cend(), [&item](const QUrl &u) { return QRegularExpression::fromWildcard(u.fileName(), Qt::CaseInsensitive).match(item.name()).hasMatch(); })) {"),
}
backup = Path(tempfile.mkdtemp(prefix="sector-mutation-")) / "foldermodel.cpp"
shutil.copy2(source, backup)
failed = []
try:
    for name, (old, new) in mutations.items():
        text = backup.read_text()
        if text.count(old) != 1:
            sys.exit(f"{name}: anchor not unique")
        source.write_text(text.replace(old, new))
        subprocess.run(["cmake", "--build", str(build), "--target", "excludedurlstest"], check=True, stdout=subprocess.DEVNULL)
        result = subprocess.run(["ctest", "--test-dir", str(build), "-R", "^excludedurlstest$", "--timeout", "30", "--output-on-failure"], capture_output=True, text=True)
        lines = [line for line in result.stdout.splitlines() if line.startswith("FAIL!")]
        print(f"{name}: {'KILLED' if result.returncode else 'SURVIVED'} {lines[:1]}")
        if result.returncode == 0:
            failed.append(name)
finally:
    # copy() (not copy2) gives the restored file a fresh mtime so ninja rebuilds it.
    shutil.copy(backup, source)
    source.touch()
    subprocess.run(["cmake", "--build", str(build)], check=True, stdout=subprocess.DEVNULL)
print("source restored:", filecmp.cmp(backup, source, shallow=False))
sys.exit(1 if failed else 0)
