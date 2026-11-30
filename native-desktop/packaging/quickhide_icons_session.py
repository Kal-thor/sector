#!/usr/bin/env python3
"""Spike: can quick-hide take EVERY loose desktop icon away (through KDE's
`.hidden`) and bring each back to its own manual spot? Invoked only by
host_check.py --quickhide-icons inside the disposable KWin/Plasma host, on the
STOCK Folder View. Observes and records; changes no production code.

Known (spike 005): an icon that comes back from `.hidden` is put in the first
free cell. Question here: does writing the saved `positions` config back
through Plasma scripting put the icons where they were?
"""
import json
import time

from hidden_list_session import HiddenListSession


class QuickHideIconsSession(HiddenListSession):
    def positions_config(self):
        return self.script('''var d=desktops()[0];d.currentConfigGroup=["General"];
            print(d.readConfig("positions",""));''')

    def write_positions(self, value):
        self.script('var d=desktops()[0];d.currentConfigGroup=["General"];d.writeConfig("positions",'
                    + json.dumps(value) + ');d.reloadConfig();')

    def settle(self):
        time.sleep(1.5)
        return self.record().get('icons', {})

    def compare(self, label, icons, baseline):
        moved = {n: [icons.get(n), baseline[n]] for n in baseline if icons.get(n) != baseline[n]}
        self.note(label + '-all-in-place', not moved)
        self.note(label + '-moved', moved)
        return not moved

    def desktop_checks(self):
        self.script('''var d=desktops()[0];d.currentConfigGroup=["General"];
            d.writeConfig("url","desktop:/");d.reloadConfig();''')
        self.wait(lambda: self.names() == self.all_names, 'stock desktop:/ listing')
        baseline = self.configure_manual()
        saved = self.positions_config()
        self.note('positions-config-saved', bool(saved))
        self.screenshot('quickhide-00-baseline')

        # A: hide everything, show everything (what spike 005 saw for a few icons).
        self.write_hidden(self.all_names)
        self.timed([], 'hide-all')
        self.write_hidden([])
        self.timed(self.all_names, 'show-all')
        icons = self.settle()
        self.compare('plain-unhide', icons, baseline)
        self.screenshot('quickhide-01-plain-unhide')

        # B: then write the saved positions back.
        self.write_positions(saved)
        icons = self.settle()
        restored = self.compare('positions-written-back', icons, baseline)
        self.screenshot('quickhide-02-positions-written-back')

        # C: the order a helper would use: write positions back the moment the
        # icons are listed again (no settle in between), twice in a row.
        for round_ in (1, 2):
            self.write_hidden(self.all_names)
            self.timed([], f'hide-all-{round_}')
            self.write_hidden([])
            self.timed(self.all_names, f'show-all-{round_}')
            self.write_positions(saved)
            icons = self.settle()
            self.compare(f'immediate-write-back-{round_}', icons, baseline)

        # D: survives a cold shell restart afterwards (positions really saved).
        self.stop_shell()
        self.start_shell()
        self.wait(lambda: self.record().get('icons'), 'cold shell icons')
        icons = self.settle()
        self.compare('after-cold-restart', icons, baseline)
        self.note('positions-config-after', self.positions_config() == saved)
        self.screenshot('quickhide-03-after-cold-restart')
        return restored

    def run(self):
        self.compile_input()
        self.start_shell()
        self.desktop_checks()


def main():
    host = QuickHideIconsSession()
    try:
        host.run()
        print('SECTOR_RESULT ' + json.dumps({'success': True, 'findings': host.findings}), flush=True)
    except Exception as error:
        print('SECTOR_RESULT ' + json.dumps({'success': False, 'findings': host.findings,
                                             'error': str(error)}), flush=True)
        raise
    finally:
        try:
            (host.desktop / '.hidden').unlink()
        except FileNotFoundError:
            pass
        host.close()


if __name__ == '__main__':
    main()
