"""Synthetic negative cases for the evidence parser. These do not run a game."""
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from Scripts.CompareWeapons import audit, compare


class WeaponAnalysis(unittest.TestCase):
    def setUp(self):
        storage = TemporaryDirectory()
        self.addCleanup(storage.cleanup)
        self.base = Path(storage.name)

    def sample(self, mode, gunner=False):
        role = int(gunner)
        first = 3 * role
        lines = []
        slots = [(f, r) for f in range(1, 4) for r in range(1, 5)] + [(4, 0)]
        for floor, room in slots:
            data = f'mode={mode} role={role} floor={floor} room={room}'
            lines += [f'WEAPON_TACTICS BEGIN {data} family={first} route=0 rank=0']
            detail = ''.join(
                f' f{i}_hits=1/2 f{i}_damage=4.25 f{i}_reloads=0 f{i}_reload_s=0.00 f{i}_breaks=0 f{i}_heads=0'
                for i in range(first, first + 3))
            lines += [f'WEAPON_TACTICS ROOM {data} seconds=7.355 shield=0.00 hp=1.00 kills=1 cycles=3 '
                      f'opportunities=1 uses=1{detail} weapon=12.75 skill=10.00 secondary=0.00 attack_keys=6 '
                      f'start_family={first} end_family={first} complete=1']
        for i in (1, 2):
            example = {1:'three-stabs-in-opening', 2:'katana-mobile-or-ranged',
                       4:'four-in-magazine', 5:'aimed-beyond-assist'}[first+i]
            location = 'limit_cm=700' if first+i == 4 else 'distance=902.0' if first+i == 5 else 'distance=150.0'
            lines += [f'WEAPON_TACTICS PROOF floor=1 room=2 family={first+i} example={example} '
                      f'count=1 {location} window_s=0.334 damage=4.25']
        lines += [f'WEAPON_TACTICS COMPLETE mode={mode} role={role} rooms=13 core=1 wedges=3 cycles=39 '
                  'close_hits=12 close_rooms=12 reach_hits=12 reach_rooms=12 close_proof=1 reach_proof=1 valid=1']
        file = self.base / (mode + '.log')
        file.write_text('\n'.join(lines), encoding='utf-8')
        return file

    def test_all_three_family_counters(self):
        for role in (0, 1):
            result = audit(self.sample('adaptive', role), 'adaptive', role, 13)
            self.assertEqual(result['Totals'][f'f{role*3+2}_attempts'], 26)
            self.assertEqual(result['Totals']['weapon'], 165.75)
            self.assertEqual(result['Totals']['hp'], 13)

    def test_refuse_partial_and_mismatched_runs(self):
        for before, after in [('floor=1 room=2', 'floor=1 room=1'), ('wedges=3', 'wedges=2'),
                              ('TACTICS PROOF', 'TACTICS MISSING'), ('window_s=0.334','window_s=4.0'), ('close_hits=12', 'close_hits=1'),
                              ('weapon=12.75', 'weapon=12.35'), ('f2_hits', 'f5_hits'), ('valid=1', 'valid=0')]:
            file = self.sample('adaptive')
            file.write_text(file.read_text().replace(before, after))
            with self.subTest(before=before), self.assertRaises(ValueError):
                audit(file, 'adaptive', 0, 13)

    def test_match_seed_route_device_and_hash(self):
        reports = []
        for mode in ('control', 'adaptive'):
            log = self.sample(mode)
            report = dict(Suite='Input', Passed=True, FullInput=True, WeaponInput=True, Role='Sword',
                          SHA256='fixture', ModuleSHA256=None, ScriptSHA256='script', WeaponAnalysisHash='py',
                          Rendered=False, ForcedFallback=False, Log=str(log), Seed=441,
                          Arguments=['-weaponinput'] + (['-weapontactics'] if mode == 'adaptive' else []),
                          WeaponAnalysis=audit(log, mode, 0, 13))
            file = self.base / (mode + '.json')
            file.write_text(json.dumps(report))
            reports.append(file)
        self.assertEqual(compare(*reports)['AdaptiveMinusControl']['seconds'], 0)
        for key, val in [('Seed', 442), ('SHA256', 'other'), ('Arguments', ['-weapontactics', '-padinput'])]:
            file.write_text(json.dumps({**report, key: val}))
            with self.assertRaises(ValueError):
                compare(*reports)
