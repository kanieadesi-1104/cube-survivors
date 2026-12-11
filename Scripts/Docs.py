"""Generate a stable project view and validate maintained documentation (stdlib only)."""
from __future__ import annotations

import argparse
import hashlib
import json
import re
import sys
from pathlib import Path
from urllib.parse import unquote, urlsplit

ROOT = Path(__file__).resolve().parents[1]
STATE = Path('docs/project-state.json')
STATUS = Path('docs/status.md')
LEGACY_ROOTS = ('Goal.md', 'CHANGELOG.md', '操作指南.md', 'THIRD_PARTY_ASSETS.md',
                '.agents/ue-project-context.md', 'SourceAssets/CombatAudio/README.md', '已弃用')
RUNTIME_STATES = {'pending', 'verified', 'failed', 'blocked'}


def local_path(value: str) -> Path:
    path = (ROOT / value).resolve()
    if not path.is_relative_to(ROOT):
        raise ValueError(f'Path outside repository: {value}')
    return path


def digest(path: Path) -> str:
    result = hashlib.sha256()
    with path.open('rb') as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b''):
            result.update(chunk)
    return result.hexdigest()


def fingerprint(patterns: list[str]) -> str:
    paths = set()
    for pattern in patterns:
        if Path(pattern).is_absolute() or '..' in Path(pattern).parts:
            raise ValueError(f'Invalid input pattern: {pattern}')
        matches = {p for p in ROOT.glob(pattern) if p.is_file()}
        if not matches:
            raise ValueError(f'Input pattern has no files: {pattern}')
        paths.update(matches)
    if not paths:
        raise ValueError('Source inputs must not be empty')
    content = '\n'.join(f'{p.relative_to(ROOT).as_posix()}:{digest(p)}'
                        for p in sorted(paths, key=lambda p: p.relative_to(ROOT).as_posix()))
    return hashlib.sha256(content.encode('utf-8')).hexdigest()


def load_state() -> dict:
    data = json.loads((ROOT / STATE).read_text(encoding='utf-8-sig'))
    if data.get('schemaVersion') != 1 or not isinstance(data.get('areas'), list):
        raise ValueError('Unsupported project-state schema')
    seen = set()
    for area in data['areas']:
        key = area['id']
        if key in seen or not re.fullmatch(r'[a-z0-9]+(?:-[a-z0-9]+)*', key):
            raise ValueError(f'Duplicate/invalid capability: {key}')
        seen.add(key)
        if not local_path(f'openspec/specs/{key}/spec.md').is_file():
            raise ValueError(f'Missing spec: {key}')
        if not area.get('inputs') or not area.get('title'):
            raise ValueError(f'Missing input scope/title: {key}')
        review = area['sourceReview']
        if not re.fullmatch(r'[a-f0-9]{64}', review['fingerprint']):
            raise ValueError(f'Invalid source review fingerprint: {key}')
        runtime = area['runtime']
        if runtime['state'] not in RUNTIME_STATES or not runtime.get('reason'):
            raise ValueError(f'Invalid runtime status/reason: {key}')
        if runtime['state'] == 'verified':
            for field in ('checkedAt', 'scope', 'sourceFingerprint', 'artifact', 'evidence'):
                if not runtime.get(field):
                    raise ValueError(f'{key}: verified requires {field}')
            if not re.fullmatch(r'[a-f0-9]{64}', runtime['sourceFingerprint']):
                raise ValueError(f'{key}: invalid verification fingerprint')
            for evidence in runtime['evidence']:
                path = local_path(evidence['path'])
                if not path.is_file() or digest(path) != evidence['sha256'].lower():
                    raise ValueError(f'{key}: missing/changed evidence {evidence["path"]}')
    return data


def active_changes() -> list[dict]:
    changes = []
    for folder in sorted((ROOT / 'openspec/changes').iterdir()):
        if not folder.is_dir() or folder.name == 'archive':
            continue
        taskfile = folder / 'tasks.md'
        content = taskfile.read_text(encoding='utf-8') if taskfile.exists() else ''
        tasks = re.findall(r'^\s*- \[([^\]])\]\s+(.+)$', content, re.M)
        changes.append({'id': folder.name, 'done': sum(mark.lower() == 'x' for mark, _ in tasks),
                        'total': len(tasks), 'tasks': tasks,
                        'path': taskfile.relative_to(ROOT).as_posix() if taskfile.exists()
                        else folder.relative_to(ROOT).as_posix()})
    return changes


def cell(text: str) -> str:
    return str(text).replace('|', '\\|').replace('\n', ' ')


def render_status(data: dict) -> str:
    lines = ['# 项目状态', '', '> 自动生成：修改 docs/project-state.json 或活跃变更任务后运行 '
             '`python Scripts/Docs.py status`。不要手改本页。', '',
             data['baselineNote'], '', '## 能力与证据', '',
             '| 能力 | 源码复核 | 运行状态 | 范围或限制 |',
             '| --- | --- | --- | --- |']
    for area in data['areas']:
        current = fingerprint(area['inputs'])
        reviewed = current == area['sourceReview']['fingerprint']
        runtime = area['runtime']
        state = {'pending': '待验证', 'verified': '已验证（限记录范围）',
                 'blocked': '待验证（受阻）', 'failed': '验证失败'}[runtime['state']]
        if runtime['state'] == 'verified' and current != runtime['sourceFingerprint']:
            state = '待验证（证据后实现已变更）'
        title = f'[{cell(area["title"])}](../openspec/specs/{area["id"]}/spec.md)'
        review = '已核对实现入口' if reviewed else '待复核（输入已变更）'
        lines.append(f'| {title} | {review} | {state} | {cell(runtime["reason"])} |')
    lines += ['', '源码复核仅证明记录时检查过实现入口；运行通过仅适用于证据所列范围。'
              '状态字段定义见 [验证指南](verification.md)。', '', '## 活跃工作', '']
    changes = active_changes()
    if not changes:
        lines += ['没有活跃变更。未创建变更不表示所有能力已经验收。']
    for change in changes:
        lines += [f'### [{change["id"]}](../{change["path"]})', '',
                  f'任务完成：{change["done"]}/{change["total"]}。这是任务计数，不是产品完成百分比。', '']
        pending = [text for mark, text in change['tasks'] if mark.lower() != 'x']
        lines.extend(f'- {text}' for text in pending)
        if not pending:
            lines.append('任务已勾选完成，等待确认必要证据并归档。')
        lines.append('')
    lines += ['## 使用边界', '',
              '- 构建脚本的机器路径需要本机适配，见 [开发指南](development.md)。',
              '- 历史报告冻结在 [docs/deprecated](deprecated/README.md)；不计作当前机器的通过证据。',
              '- 完成的变更由 OpenSpec 归档，不在此页追加历史流水账。', '']
    return '\n'.join(lines).rstrip() + '\n'


def maintained_markdown() -> list[Path]:
    paths = [ROOT / 'README.md', ROOT / 'AGENTS.md', ROOT / 'docs/deprecated/README.md']
    for directory in ('docs', 'openspec/specs', 'openspec/changes',
                      '.agents/skills/project-doc-sync'):
        paths += [p for p in (ROOT / directory).rglob('*.md')
                  if 'archive' not in p.relative_to(ROOT).parts
                  and not p.is_relative_to(ROOT / 'docs/deprecated')]
    return sorted(set(paths))


def check_links(path: Path) -> list[str]:
    errors = []
    text = re.sub(r'^```.*?^```\s*$', '', path.read_text(encoding='utf-8'), flags=re.M | re.S)
    for match in re.finditer(r'!?\[[^\]\n]*\]\((<[^>]+>|[^)\s]+)(?:\s+"[^"]*")?\)', text):
        target = match.group(1).strip('<>')
        parsed = urlsplit(target)
        if parsed.scheme or parsed.netloc or not parsed.path:
            continue
        resolved = (path.parent / unquote(parsed.path)).resolve()
        if not resolved.is_relative_to(ROOT) or not resolved.exists():
            errors.append(f'{path.relative_to(ROOT).as_posix()}: broken local link {target}')
    return errors


def check(data: dict) -> list[str]:
    errors = []
    for path in maintained_markdown():
        if not path.is_file():
            errors.append(f'Missing document: {path.relative_to(ROOT)}')
        else:
            errors += check_links(path)
    expected = render_status(data)
    actual = (ROOT / STATUS).read_text(encoding='utf-8') if (ROOT / STATUS).exists() else ''
    if actual != expected:
        errors.append('docs/status.md is stale; run: python Scripts/Docs.py status')
    for relative in LEGACY_ROOTS:
        if (ROOT / relative).exists():
            errors.append(f'Legacy documentation entry recreated: {relative}')
    for area in data['areas']:
        if fingerprint(area['inputs']) != area['sourceReview']['fingerprint']:
            errors.append(f'{area["id"]}: source review is stale; inspect the change before updating its fingerprint')
    # Old report producers must not recreate the retired document directory.
    for path in (ROOT / 'Scripts').glob('*'):
        if path.suffix not in ('.py', '.ps1') or path.name == 'Docs.py':
            continue
        text = path.read_text(encoding='utf-8-sig')
        if re.search(r'[\'\"]Docs[/\\]', text):
            errors.append(f'{path.name}: still writes/references the legacy Docs directory')
    return errors


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('command', choices=('status', 'check', 'fingerprint'))
    parser.add_argument('capability', nargs='?')
    args = parser.parse_args()
    try:
        data = load_state()
        if args.command == 'fingerprint':
            area = next((a for a in data['areas'] if a['id'] == args.capability), None)
            if area is None:
                raise ValueError('Specify a capability id from docs/project-state.json')
            print(fingerprint(area['inputs']))
        elif args.command == 'status':
            content = render_status(data)
            target = ROOT / STATUS
            if not target.exists() or target.read_text(encoding='utf-8') != content:
                target.write_text(content, encoding='utf-8', newline='\n')
                print('Updated docs/status.md')
            else:
                print('Unchanged docs/status.md')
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
