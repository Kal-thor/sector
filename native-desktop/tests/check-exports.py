#!/usr/bin/env python3
"""Fail if a QML plugin exports any Folder View class symbols besides the plugin entry points."""
import re
import subprocess
import sys

library, register = sys.argv[1], sys.argv[2]
classes = r"\b(FolderModel|DirLister|KRunnerChecker|DragTracker|Positioner|ScreenMapper|DesktopSchemeHelper|ItemViewAdapter|LabelGenerator|MenuHelper|MimeTypesModel|PlacesModel|PreviewPluginsModel|SubDialog|ViewPropertiesMenu|WheelInterceptor|ShortCut|RemoveAction|EventGenerator|AppLauncher|DirectoryPicker)\b"
lines = subprocess.run(["nm", "-DC", "--defined-only", library], check=True, capture_output=True, text=True).stdout.splitlines()
text = [line.split(" ", 2)[2] for line in lines if line.split(" ", 2)[1] == "T"]
leaks = [line for line in lines if re.search(classes, line)]
expected = sorted(["qt_plugin_instance", "qt_plugin_query_metadata_v2", register])
print("exported text symbols:", sorted(text))
print("class symbol leaks:", leaks)
sys.exit(0 if sorted(text) == expected and not leaks else 1)
