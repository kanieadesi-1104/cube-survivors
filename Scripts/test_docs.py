"""Isolated documentation checks. Run from the repository root with unittest."""
from contextlib import redirect_stderr, redirect_stdout
from copy import deepcopy
import io
import json
from pathlib import Path
import shutil
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from Scripts import Docs as docs


class DocumentTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()
        self.data = docs.load_state()
        self.areas = {a['id']: a for a in self.data['areas']}
        for area in self.areas.values():
            area['checks'] = []
            area['sourceReview']['fingerprint'] = docs.fingerprint(area['inputs'])
        files = {p for a in self.areas.values() for p in docs.input_files(a['inputs'] + a['tools'])}
        for src in files:
            dst = self.root / src.relative_to(docs.ROOT)
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(src, dst)
        for name in self.areas:
            self.put(f'openspec/specs/{name}/spec.md', '# Specification')
        for name in ['README.md', 'AGENTS.md', 'docs/deprecated/README.md', 'docs/verification.md']:
            self.put(name, '# Guide')
        self.changes = self.root / 'openspec/changes'
        self.changes.mkdir()
        self.save()
        self.enterContext(patch.object(docs, 'ROOT', self.root))

    def put(self, name, text):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding='utf-8', newline='\n')
        return path

    def save(self):
        self.put(docs.STATE, json.dumps(self.data))

    def run_cli(self, *args, expected=0):
        output = io.StringIO()
        with patch.object(sys, 'argv', ['Docs.py', *args]), redirect_stdout(output), redirect_stderr(output):
            self.assertEqual(docs.main(), expected, output.getvalue())
        return output.getvalue()

    def changed(self):
        return {k for k, a in self.areas.items()
                if docs.fingerprint(a['inputs']) != a['sourceReview']['fingerprint']}

    def test_eol_and_binary(self):
        for eol in (b'\n', b'\r\n'):
            for path in self.root.rglob('*'):
                if path.suffix in docs.TEXT:
                    path.write_bytes(path.read_bytes().replace(b'\r\n', b'\n').replace(b'\n', eol))
            self.assertEqual(self.changed(), set())
        asset = self.put('Content/Roguelite/V6/DT_RouteRewards.uasset', 'a\nb')
        first = docs.fingerprint(self.areas['rewards-builds']['inputs'])
        asset.write_bytes(b'a\r\nb')
        self.assertNotEqual(first, docs.fingerprint(self.areas['rewards-builds']['inputs']))

    def test_dependency_boundaries(self):
        prefix = 'Source/TP_ThirdPerson/Roguelite'
        self.put(prefix + 'Journey.cpp.bak', 'backup')
        self.put('openspec/specs/journey/spec.md', 'reworded')
        tools = self.areas['journey']['tools']
        before = docs.fingerprint(tools)
        self.put('Scripts/VerifyJourney.ps1', 'new test')
        self.assertNotEqual(before, docs.fingerprint(tools))
        self.assertEqual(self.changed(), set())
        for file, expected in [('ManualCombat', {'journey', 'interface-feedback', 'player-combat'}),
                               ('Dungeon', {'rewards-builds', 'dungeon'}),
                               ('HostileProjectile', {'enemy-encounters'})]:
            path = self.root / (prefix + file + '.cpp')
            data = path.read_bytes()
            path.write_bytes(data + b'// change')
            self.assertTrue(expected <= self.changed(), file)
            path.write_bytes(data)

    def test_windows_artwork_is_binary_and_delivery_uses_bundled_guides(self):
        for name in ('Build/Windows/Application.ico', 'Content/Splash/Splash.bmp'):
            path = self.root / name
            data = path.read_bytes()
            path.write_bytes(b'\x00\xff\n')
            before = docs.fingerprint([name])
            path.write_bytes(b'\x00\xff\r\n')
            self.assertNotEqual(before, docs.fingerprint([name]))
            self.assertTrue({'interface-feedback', 'delivery-verification'} <= self.changed())
            path.write_bytes(data)
        self.put('docs/play.md', 'revised edition')
        self.assertEqual({'delivery-verification'}, self.changed())

    def test_capability_coverage_and_review(self):
        original = deepcopy(self.data)
        for key in ('checkedAt', 'commit', 'fingerprint'):
            self.data = deepcopy(original)
            del self.data['areas'][0]['sourceReview'][key]
            self.save()
            with self.assertRaisesRegex(ValueError, key):
                docs.load_state()
        for areas in ([], original['areas'][1:], original['areas'] * 2):
            self.data['areas'] = areas
            self.save()
            with self.assertRaises(ValueError):
                docs.load_state()

    def sample(self):
        report = self.put('Saved/Validation/run/log.json', '{"result":"passed"}\n')
        return dict(kind='build', state='verified', scope='Editor', checkedAt='2026-01-01',
                    sourceFingerprint=docs.fingerprint(self.areas['journey']['inputs']),
                    environment=dict(platform='Windows', engine='5.8', configuration='Development', machine='test'),
                    artifact=dict(name='Editor', sha256=docs.digest(self.root / 'LaunchDemo.cmd')),
                    summary='编译完成', evidence=[dict(path='Saved/Validation/run/log.json', sha256=docs.digest(report))])

    def test_reject_placeholders(self):
        record = self.sample()
        readme = dict(path='README.md', sha256=docs.digest(self.root / 'README.md'))
        for field, invalid in [('checkedAt', '?'), ('checkedAt', '2026-02-30'), ('scope', ' '),
                               ('artifact', '?'), ('summary', ''), ('environment', {}),
                               ('sourceFingerprint', None), ('evidence', [readme]), ('evidence', [])]:
            self.areas['journey']['checks'] = [{**record, field: invalid}]
            errors = []
            view = docs.render_status(self.data, errors)
            self.assertTrue(errors, field)
            self.assertNotIn('编译通过', view)

    def test_independent_results_and_missing_evidence(self):
        record = self.sample()
        failed = dict(record, kind='native', state='failed', summary='失败样本',
                      toolsFingerprint=docs.fingerprint(self.areas['journey']['tools']))
        self.areas['journey']['checks'] = [record, failed]
        self.save()
        self.run_cli('status')
        self.run_cli('check')
        for text in ['编译通过', 'Editor', '原生测试失败', '真人试玩待验证']:
            self.assertIn(text, (self.root / docs.STATUS).read_text(encoding='utf-8'))
        self.put('Scripts/VerifyJourney.ps1', 'changed')
        view = docs.render_status(self.data, [])
        self.assertIn('原生测试待复验', view)
        self.assertIn('编译通过', view)
        (self.root / record['evidence'][0]['path']).unlink()
        self.assertIn('Missing or changed evidence', self.run_cli('status'))
        self.assertNotIn('编译通过', (self.root / docs.STATUS).read_text(encoding='utf-8'))
        self.assertIn('Missing or changed evidence', self.run_cli('check', expected=1))
        self.assertRegex(self.run_cli('fingerprint', 'dungeon'), r'^[a-f0-9]{64}\s*$')
        self.sample()
        self.put('Source/TP_ThirdPerson/RogueliteJourney.cpp', 'changed')
        self.assertIn('编译待复验', docs.render_status(self.data, []))

    def test_external_report_cache(self):
        report = self.sample()['evidence'][0]
        cache = self.root / 'Saved/Validation/cache' / report['sha256']
        cache.parent.mkdir()
        raw = (self.root / report['path']).read_bytes()
        report['path'] = 'https://example.org/runs/report.json'
        cache.write_bytes(raw)
        docs.verify_report(report)
        cache.write_bytes(raw.replace(b'\n', b'\r\n'))
        with self.assertRaises(ValueError):
            docs.verify_report(report)

    def test_change_lifecycle_and_idempotence(self):
        self.put('openspec/changes/draft/proposal.md', '# Plan')
        self.assertIn('草案', docs.active_changes()[0])
        name = 'openspec/changes/draft/tasks.md'
        self.put(name, '## Notes\n')
        self.assertIn('暂无任务', docs.active_changes()[0])
        sample = ('~~~md\n- [x] example\n~~~\n```\n- [ ] sample\n```\n- [?] unknown\n'
                  '- [X] done\n- [ ] [see plan](proposal.md)\n')
        self.put(name, sample)
        self.assertIn('1/2', docs.active_changes()[0])
        self.assertNotIn('proposal.md', docs.active_changes()[0])
        self.run_cli('status')
        self.run_cli('check')
        self.put(name, sample.replace('[ ]', '[x]'))
        self.assertIn('待归档', docs.active_changes()[0])
        self.run_cli('status')
        archive = self.changes / 'archive'
        archive.mkdir()
        (self.changes / 'draft').rename(archive / 'draft')
        self.run_cli('check', expected=1)
        self.run_cli('status')
        self.run_cli('check')
        status = self.root / docs.STATUS
        self.assertIn('没有活跃变更', status.read_text(encoding='utf-8'))
        before = status.stat().st_mtime_ns
        self.assertIn('Unchanged', self.run_cli('status'))
        self.assertEqual(before, status.stat().st_mtime_ns)

    def test_local_links(self):
        self.put('docs/a b.md', '<a id="section"></a>\n## 活跃工作\n')
        page = self.put('docs/sample.md', (
            '# Sample\n[local](#sample)\n[ref][s]\n[s]: <a b.md#section>\n'
            '[heading](a%20b.md#活跃工作)\n`[code](missing)`\n'
            '~~~\n[fake][none]\n~~~\n```md\n[bad](missing)\n```\n'
            '[bad](#unknown)\n[broken][r]\n[r]: absent.md\n'
            '[broken][missing]\n[bad](a%20b.md#wrong)\n'))
        errors = docs.markdown.check_links(page, self.root)
        self.assertEqual(len(errors), 4, errors)
        for number in [13, 15, 16, 17]:
            self.assertTrue(any(f'docs/sample.md:{number}:' in error for error in errors), errors)


if __name__ == '__main__':
    unittest.main()
