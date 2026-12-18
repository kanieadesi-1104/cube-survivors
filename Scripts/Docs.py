"""Generate the project overview and check maintained documentation (Python 3.11+)."""
from __future__ import annotations

import argparse
from datetime import date
import hashlib
import json
from pathlib import Path
import re
import sys
from urllib.parse import urlsplit

if __package__:
    from . import DocMarkdown as markdown
else:
    import DocMarkdown as markdown

ROOT = Path(__file__).resolve().parents[1]
STATE = Path('docs/project-state.json')
STATUS = Path('docs/status.md')
LEGACY_ROOTS = ('Goal.md', 'CHANGELOG.md', '操作指南.md', 'THIRD_PARTY_ASSETS.md',
                '.agents/ue-project-context.md', 'SourceAssets/CombatAudio/README.md', '已弃用')
TEXT = {'.cpp', '.h', '.cs', '.ini', '.json', '.uproject', '.ps1', '.cmd', '.py', '.md'}
BINARY = {'.umap', '.uasset', '.ico', '.bmp'}
KINDS = {'build': '编译', 'native': '原生测试', 'flow': '注入流程', 'input': '输入回归', 'play': '真人试玩'}
RESULTS = {'verified': '通过', 'failed': '失败', 'pending': '待验证', 'blocked': '受阻'}


def digest(path: Path) -> str:
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def input_files(patterns: list[str]) -> list[Path]:
    if not isinstance(patterns, list) or not patterns:
        raise ValueError('Expected a non-empty input list')
    files = set()
    for pattern in patterns:
        if not isinstance(pattern, str) or Path(pattern).anchor or '..' in Path(pattern).parts:
            raise ValueError(f'Invalid input pattern: {pattern}')
        matches = {p for p in ROOT.glob(pattern)
                   if p.is_file() and p.suffix.lower() in TEXT | BINARY}
        if not matches or any(not p.resolve().is_relative_to(ROOT) for p in matches):
            raise ValueError(f'Missing or invalid inputs: {pattern}')
        files.update(matches)
    return sorted(files, key=lambda p: p.relative_to(ROOT).as_posix())


def fingerprint(patterns: list[str]) -> str:
    result = hashlib.sha256(b'source-lf-v1\n')
    for path in input_files(patterns):
        if path.suffix.lower() in TEXT:
            data = path.read_bytes().replace(b'\r\n', b'\n').replace(b'\r', b'\n')
            sha = hashlib.sha256(data).hexdigest()
        else:
            sha = digest(path)
        result.update(f'{path.relative_to(ROOT).as_posix()}:{sha}\n'.encode())
    return result.hexdigest()


def required(obj: dict, key: str) -> str:
    value = obj.get(key) if isinstance(obj, dict) else None
    if (not isinstance(value, str) or value != value.strip() or not any(c.isalnum() for c in value)
            or value.lower() in {'tbd', 'unknown', 'todo', 'n/a', '待定', '未知', '待验证'}):
        raise ValueError(f'Invalid or missing {key}')
    return value


def checksum(obj: dict, key: str, size: int = 64) -> str:
    value = required(obj, key)
    if not re.fullmatch(f'[0-9a-f]{{{size}}}', value) or len(set(value)) == 1:
        raise ValueError(f'Invalid {key}')
    return value


def check_date(obj: dict) -> None:
    value = required(obj, 'checkedAt')
    if not re.fullmatch(r'\d{4}-\d{2}-\d{2}', value) or date.fromisoformat(value) > date.today():
        raise ValueError(f'Invalid checkedAt: {value}')


def load_state() -> dict:
    data = json.loads((ROOT / STATE).read_text(encoding='utf-8-sig'))
    if not isinstance(data, dict) or data.get('schemaVersion') != 2 or not isinstance(data.get('areas'), list):
        raise ValueError(f'{STATE}: invalid schema')
    specs = ROOT / 'openspec/specs'
    expected = {p.parent.relative_to(specs).as_posix() for p in specs.rglob('spec.md')} - {'documentation-system'}
    seen = set()
    for area in data['areas']:
        key = required(area, 'id')
        if key in seen or key not in expected:
            raise ValueError(f'{STATE}: duplicate or unknown capability {key}')
        seen.add(key)
        required(area, 'title')
        try:
            check_date(area['sourceReview'])
            checksum(area['sourceReview'], 'commit', 40)
            checksum(area['sourceReview'], 'fingerprint')
            if not isinstance(area.get('checks'), list):
                raise ValueError('Expected checks list')
            if set(area) != {'id', 'title', 'inputs', 'tools', 'sourceReview', 'checks'}:
                raise ValueError('Unexpected or missing capability fields')
        except (ValueError, KeyError) as exc:
            raise ValueError(f'{STATE}: {key}: {exc}') from exc
    if not seen or expected != seen:
        raise ValueError(f'{STATE}: missing capability records: {sorted(expected - seen)}')
    return data


def verify_report(report: dict) -> None:
    location = required(report, 'path')
    sha = checksum(report, 'sha256')
    base = ROOT / 'Saved/Validation'
    url = urlsplit(location)
    if url.scheme == 'https' and url.hostname and url.path not in ('', '/') and url.username is None:
        path = base / 'cache' / sha
    elif location.startswith('Saved/Validation/') and not url.query and not url.fragment:
        path = ROOT / location
        if '..' in path.parts:
            raise ValueError('Invalid report path')
        if path.suffix.lower() not in {'.json', '.log', '.csv', '.xml', '.txt', '.zip', '.mp4', '.wav', '.png'}:
            raise ValueError('Unsupported report file')
    else:
        raise ValueError('Expected Saved/Validation/ report or HTTPS artifact')
    if not path.resolve().is_relative_to(base) or not path.is_file() or not path.stat().st_size or digest(path) != sha:
        raise ValueError(f'Missing or changed evidence: {path.relative_to(ROOT)}')


def assessment(record: dict, source: str, tools: str) -> str:
    kind = required(record, 'kind')
    state = required(record, 'state')
    scope = required(record, 'scope')
    if kind not in KINDS or state not in RESULTS:
        raise ValueError('Unknown kind or state')
    if state in {'pending', 'blocked'}:
        return f'{KINDS[kind]}{RESULTS[state]}（{scope}，{required(record, "reason")}）'
    check_date(record)
    environment = record.get('environment')
    context = ' / '.join(required(environment, field) for field in ('platform', 'engine', 'configuration', 'machine'))
    artifact = record.get('artifact')
    required(artifact, 'name')
    checksum(artifact, 'sha256')
    required(record, 'summary')
    stale = checksum(record, 'sourceFingerprint') != source
    if kind in {'native', 'flow', 'input'}:
        stale |= checksum(record, 'toolsFingerprint') != tools
    evidence = record.get('evidence')
    if not isinstance(evidence, list) or not evidence:
        raise ValueError('Missing evidence')
    for report in evidence:
        verify_report(report)
    result = '待复验' if stale else RESULTS[state]
    return f'{KINDS[kind]}{result}（{scope}，{context}）'


def cell(text: str) -> str:
    return ' '.join(text.splitlines()).replace('|', '\\|').replace('[', '\\[')


def area_row(area: dict, errors: list[str]) -> str:
    key = area['id']
    source = fingerprint(area['inputs'])
    tools = fingerprint(area['tools'])
    reviewed = source == area['sourceReview']['fingerprint']
    if not reviewed:
        errors.append(f'{key}: source review is stale; inspect inputs before updating')
    results = []
    covered = set()
    for index, record in enumerate(area['checks']):
        try:
            results.append(assessment(record, source, tools))
            covered.add(record['kind'])
        except (OSError, ValueError, TypeError) as exc:
            errors.append(f'{STATE}: {key}.checks[{index}]: {exc}')
            label = f'第 {index + 1} 条'
            if isinstance(record, dict) and isinstance(record.get('kind'), str) and record['kind'] in KINDS:
                covered.add(record['kind'])
                label = KINDS[record['kind']]
                if isinstance(record.get('scope'), str):
                    label += f'（{record["scope"]}）'
            results.append(f'{label}待验证（证据缺失或无效）')
    missing = '、'.join(label for kind, label in KINDS.items() if kind not in covered)
    if missing:
        results.append(f'{missing}待验证' if results else '全部待验证')
    title = f'[{cell(area["title"])}](../openspec/specs/{key}/spec.md)'
    review = '已核对实现入口' if reviewed else '待复核（输入已变更）'
    return f'| {title} | {review} | {cell("；".join(results))} |'


def active_changes() -> list[str]:
    rows = []
    for folder in sorted((ROOT / 'openspec/changes').iterdir()):
        if not folder.is_dir() or folder.name == 'archive' or folder.name.startswith('.'):
            continue
        taskfile = folder / 'tasks.md'
        target = taskfile if taskfile.is_file() else folder
        state = '草案'
        if taskfile.is_file():
            marks = re.findall(r'^[ \t]*- \[([ xX])\][ \t]+\S', markdown.prose(taskfile), re.M)
            done = sum(mark.lower() == 'x' for mark in marks)
            state = '暂无任务'
            if marks:
                phase = '待归档' if done == len(marks) else '进行中'
                state = f'{phase}，任务 {done}/{len(marks)}'
        rows.append(f'- [{folder.name}](../{target.relative_to(ROOT).as_posix()}) · {state}')
    return rows


def render_status(data: dict, errors: list[str]) -> str:
    lines = ['# 项目状态', '',
             '> 自动生成。更新 [能力证据](project-state.json) 或活跃任务后运行 '
             '`python Scripts/Docs.py status`。', '',
             '## 能力与证据', '',
             '源码复核只确认实现入口。编译、原生测试、注入流程、输入回归和真人试玩分别记录，'
             '结论仅适用于列出的环境与范围。见[验证指南](verification.md)。', '',
             '| 能力 | 源码复核 | 验证结果 |', '| --- | --- | --- |']
    lines.extend(area_row(area, errors) for area in data['areas'])
    lines.extend(['', '## 活跃工作', ''])
    lines.extend(active_changes() or ['没有活跃变更。'])
    return '\n'.join(lines) + '\n'


def maintained_markdown() -> list[Path]:
    paths = [ROOT / 'README.md', ROOT / 'AGENTS.md', ROOT / 'docs/deprecated/README.md']
    for directory in ('docs', 'openspec/specs', 'openspec/changes', '.agents/skills/project-doc-sync'):
        paths.extend(p for p in (ROOT / directory).rglob('*.md')
                     if not p.is_relative_to(ROOT / 'openspec/changes/archive')
                     and not p.is_relative_to(ROOT / 'docs/deprecated'))
    return sorted(set(paths))


def check(data: dict) -> list[str]:
    errors = []
    for path in maintained_markdown():
        if not path.is_file():
            errors.append(f'Missing document: {path.relative_to(ROOT)}')
        else:
            errors.extend(markdown.check_links(path, ROOT))
    expected = render_status(data, errors)
    if not (ROOT / STATUS).exists() or (ROOT / STATUS).read_text(encoding='utf-8') != expected:
        errors.append('docs/status.md is stale; run: python Scripts/Docs.py status')
    for relative in LEGACY_ROOTS:
        if (ROOT / relative).exists():
            errors.append(f'Legacy documentation entry recreated: {relative}')
    for path in (ROOT / 'Scripts').glob('*'):
        if path.suffix not in ('.py', '.ps1') or path.name == 'Docs.py':
            continue
        if re.search(r'[\'"]Docs[/\\]', path.read_text(encoding='utf-8-sig')):
            errors.append(f'{path.name}: references the legacy Docs directory')
    return errors


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='command', required=True)
    commands.add_parser('status')
    commands.add_parser('check')
    fp = commands.add_parser('fingerprint')
    fp.add_argument('capability')
    fp.add_argument('--tools', action='store_true')
    args = parser.parse_args()
    try:
        if args.command == 'fingerprint':
            data = json.loads((ROOT / STATE).read_text(encoding='utf-8-sig'))
            area = next((a for a in data['areas'] if a['id'] == args.capability), None)
            if area is None:
                raise ValueError(f'Unknown capability: {args.capability}')
            print(fingerprint(area['tools' if args.tools else 'inputs']))
            return 0
        data = load_state()
        if args.command == 'status':
            errors = []
            content = render_status(data, errors)
            target = ROOT / STATUS
            if not target.exists() or target.read_text(encoding='utf-8') != content:
                target.write_text(content, encoding='utf-8', newline='\n')
                print('Updated docs/status.md')
            else:
                print('Unchanged docs/status.md')
            for warning in errors:
                print(warning, file=sys.stderr)
        else:
            errors = check(data)
            if errors:
                print('\n'.join(errors), file=sys.stderr)
                return 1
            print(f'Document checks passed: {len(maintained_markdown())} files, '
                  f'{len(data["areas"])} capability records. No UE tests were run.')
        return 0
    except (OSError, ValueError, KeyError, TypeError) as error:
        print(f'Document check failed: {error}', file=sys.stderr)
        return 1


if __name__ == '__main__':
    raise SystemExit(main())
