#!/usr/bin/env bash
# Build and test locally. Never install or switch the user's containment.
set -euo pipefail
root="$(cd -- "$(dirname -- "$0")" && pwd)"
case "${1:-}" in
  ""|--host|--integration) ;;
  *) printf 'Usage: bash native-desktop/test.sh [--host|--integration]\n' >&2; exit 2 ;;
esac
cmake -S "$root" -B "$root/build" -G Ninja -DBUILD_TESTING=ON
cmake --build "$root/build" --parallel 4
ctest --test-dir "$root/build" --output-on-failure --timeout 60
python3 "$root/packaging/test_package.py"
python3 "$root/packaging/test_migrate_config.py"
python3 "$root/packaging/prepare_package.py"
QT_QPA_PLATFORM=offscreen /usr/lib/qt6/bin/qmltestrunner -input "$root/tests/qml"
if [[ "${1:-}" == --host ]]; then
  python3 "$root/packaging/host_check.py"
fi
if [[ "${1:-}" == --integration ]]; then
  bash "$root/../tools/test.sh"
  python3 "$root/packaging/host_check.py" --pointer
  python3 "$root/packaging/host_check.py" --migration
  python3 "$root/packaging/host_check.py" --everyday
  python3 "$root/packaging/host_check.py" --displays
  python3 "$root/packaging/host_check.py" --panels
  python3 "$root/packaging/host_check.py" --stock-fences
fi
