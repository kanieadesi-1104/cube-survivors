"""Compare matched full input runs. Never infer player skill from a scripted fight."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import sys


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


METRICS = ('seconds', 'shield', 'hp', 'kills', 'cycles', 'opportunities', 'uses',
           'weapon', 'skill', 'secondary', 'attack_keys')
FAMILY = ('hits', 'attempts', 'damage', 'reloads', 'reload_s', 'breaks', 'heads')


def parse_fields(line):
    """UE prints ASCII numbers in the audit, independent of the desktop locale."""
    result = {}
    for key, value in re.findall(r'(\w+)=([^\s]+)', line):
        require(key not in result, f'duplicate key {key}')
        if key.endswith('_hits') and '/' in value:
            value, attempts = value.split('/')
            result[key[:-4] + 'attempts'] = int(attempts)
        if re.fullmatch(r'-?\d+(\.\d+)?', value):
            result[key] = float(value) if '.' in value else int(value)
        else:
            result[key] = value
    return result


def events(log, label):
    return [parse_fields(s) for s in re.findall(r'WEAPON_TACTICS ' + label + r' ([^\r\n]+)', log)]


def metrics(role):
    return list(METRICS) + [f'f{i}_{key}' for i in range(role*3, role*3+3) for key in FAMILY]


def proves_action(p, number):
    if p['family'] != number or p['damage'] <= 0 or p['count'] <= 0:
        return False
    expected = {1:'three-stabs-in-opening', 2:'katana-mobile-or-ranged',
                4:'four-in-magazine', 5:'aimed-beyond-assist'}
    if p['example'] != expected[number]:
        return False
    if number in (1, 4) and not 0 < p['window_s'] <= .8:
        return False
    if number == 4:
        return p['limit_cm'] == 700
    return p['distance'] >= (780 if number == 5 else 0)


def audit(path, mode, role, count):
    log = path.read_text(encoding='utf-8-sig', errors='replace')
    require(not re.search('WEAPON_TACTICS (FAIL|UNREQUESTED)', log), 'runtime reported a weapon failure')
    entries = events(log, 'BEGIN')
    rooms = events(log, 'ROOM')
    totals = events(log, 'COMPLETE')
    require(len(totals) == 1, 'missing or duplicate completion')
    receipt = totals[0]
    require(len(entries) == len(rooms) == receipt['rooms'] == count, 'missing combat room')
    keys = set()
    for begin, row in zip(entries, rooms):
        key = row['floor'], row['room']
        require(key not in keys and key == (begin['floor'], begin['room']), f'unpaired combat {key}')
        keys.add(key)
        require(begin['mode'] == row['mode'] == mode and begin['role'] == row['role'] == role,
                f'inconsistent controls {key}')
        require(begin['family'] == row['start_family'] and
                all(role*3 <= row[k] <= role*3+2 for k in ('start_family','end_family')),
                f'wrong loadout {key}')
        row.update(route=begin['route'], rank=begin['rank'])
        require(row['seconds'] > 0 and row['complete'] == 1, f'incomplete encounter {key}')
        require(all(isinstance(row.get(name), (int, float)) and row[name] >= 0 for name in metrics(role)),
                f'missing or negative counter {key}')
        direct = sum(row[f'f{i}_damage'] for i in range(role*3, role*3+3))
        require(abs(direct - row['weapon']) < .04, f'weapon ledger differs {key}')
    require(receipt['role'] == role and receipt['mode'] == mode and
            receipt['core'] == receipt['valid'] == 1 and receipt['wedges'] == 3, 'incomplete ending')
    require((rooms[-1]['floor'], rooms[-1]['room']) == (4, 0) and rooms[-1]['weapon'] > 0,
            'final core not fought')
    require(all((f, r) in keys for f in range(1, 4) for r in range(1, 5)), 'main path skipped')
    require(sum(r['cycles'] for r in rooms) == receipt['cycles'], 'unaccounted cycle inputs')
    proof = events(log, 'PROOF')
    if mode == 'adaptive':
        for slot, family in enumerate(('close', 'reach'), 1):
            number = role * 3 + slot
            examples = [p for p in proof if (p['floor'],p['room']) in keys and proves_action(p, number)]
            contacts = [r[f'f{number}_hits'] for r in rooms if r[f'f{number}_damage'] > 0]
            require(receipt[family+'_hits'] >= 8 and receipt[family+'_rooms'] >= 2 and
                    receipt[family+'_proof'] and examples and len(contacts) >= 2 and sum(contacts) >= 8,
                    f'missing tactical evidence for family {number}')
    totals = {name: round(sum(row[name] for row in rooms), 3) for name in metrics(role)}
    return dict(Summary=receipt, Rooms=rooms, Proof=proof, Totals=totals, LogHash=sha(path))


def compare(control, adaptive):
    reports = [json.loads(file.read_text(encoding='utf-8-sig')) for file in (control, adaptive)]
    left, right = reports
    for key in ('SHA256','ModuleSHA256','ScriptSHA256','WeaponAnalysisHash','Seed','Role','Rendered','ForcedFallback'):
        require(left[key] == right[key], f'mismatched {key}')

    def flags(report):
        return sorted(x for x in report['Arguments']
                      if not x.startswith(('-abslog=', '-UserDir=', '-capturefolder=', '-weapontactics')))

    require(flags(left) == flags(right), 'incompatible device, frame cap or route options')
    role = {'Gunner':1, 'Sword':0}[left['Role']]
    runs = []
    for rep, mode in zip(reports, ('control','adaptive')):
        require(rep['Suite'] == 'Input' and rep['Passed'] and rep['WeaponInput'] and rep['FullInput'],
                'comparison needs two successful weapon journeys')
        require(('-weapontactics' in rep['Arguments']) == (mode == 'adaptive'), f'expected {mode}')
        count = 13 + int('-v7detour' in rep['Arguments']) + int('-branchinput' in rep['Arguments'])
        current = audit(Path(rep['Log']), mode, role, count)
        require(rep['WeaponAnalysis'] == current, 'evidence changed since test')
        runs.append(current)

    def diff(a, b):
        return {m: round(b[m] - a[m], 3) for m in metrics(role)}

    rows = []
    for a, b in zip(runs[0]['Rooms'], runs[1]['Rooms'], strict=True):
        require(all(a[k] == b[k] for k in ('floor','room','route','rank')), 'mismatched route or rank')
        rows.append(dict(Floor=b['floor'], Room=b['room'], Route=b['route'], Rank=b['rank'], Delta=diff(a,b)))
    a, b = [r['Totals'] for r in runs]
    return dict(Passed=True, SHA256=left['SHA256'], Role=left['Role'], Seed=left['Seed'],
                Source=[dict(Path=str(p), Hash=sha(p)) for p in (control, adaptive)],
                Device='pad' if '-padinput' in left['Arguments'] else 'keyboard',
                Control=a, Adaptive=b, AdaptiveMinusControl=diff(a,b), Encounters=rows)


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    sub = cli.add_subparsers(required=True, dest='action')
    single = sub.add_parser('audit', help='Check one game log during VerifyCampaign')
    single.add_argument('log', type=Path)
    single.add_argument('mode', choices=['control','adaptive'])
    single.add_argument('role', type=int, choices=[0,1])
    single.add_argument('rooms', type=int, choices=[13,14,15])
    pair = sub.add_parser('compare', help='Compare two successful VerifyCampaign JSON reports')
    pair.add_argument('control', type=Path)
    pair.add_argument('adaptive', type=Path)
    pair.add_argument('output', type=Path)
    args = cli.parse_args()
    try:
        if args.action == 'audit':
            print(json.dumps(audit(args.log, args.mode, args.role, args.rooms)))
        else:
            result = compare(args.control, args.adaptive)
            with args.output.open('x', encoding='utf-8') as target:
                json.dump(result, target, ensure_ascii=False, indent=2)
                target.write('\n')
            print(json.dumps(result['AdaptiveMinusControl']))
    except (OSError, ValueError, KeyError, TypeError, IndexError) as error:
        print(f'Weapon audit failed: {error}')
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
