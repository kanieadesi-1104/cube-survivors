"""Local Markdown conventions shared by task summaries and link checks."""
from pathlib import Path
import re
from urllib.parse import unquote, urlsplit


def prose(path: Path) -> str:
    """Mask code while keeping line numbers and the position of inline spans."""
    lines = []
    fence = ''
    for line in path.read_text(encoding='utf-8-sig').splitlines():
        if fence:
            if re.fullmatch(r' {0,3}' + fence[0] + '{' + str(len(fence)) + r',}\s*', line):
                fence = ''
            line = ''
        elif match := re.match(r' {0,3}(`{3,}|~{3,})', line):
            fence = match[1]
            line = ''
        lines.append(line)
    text = '\n'.join(lines)
    return re.sub(r'(?<!`)(`+)(?!`).*?(?<!`)\1(?!`)',
                  lambda m: re.sub(r'[^\n]', '·', m[0]), text, flags=re.S)


def anchors(path: Path) -> set[str]:
    text = prose(path)
    ids = set(re.findall(r"""<(?:a|h[1-6])\s+[^>]*?(?:id|name)=["']([^"']+)["']""", text, re.I))
    headings = set()
    for heading in re.findall(r'^ {0,3}#{1,6}\s+(.+)$', text, re.M):
        heading = re.sub(r'\[([^\]]+)\]\([^)]+\)', r'\1', heading)
        slug = re.sub(r'[^\w -]', '', heading.strip().lower()).replace(' ', '-')
        key, index = slug, 0
        while key in headings:
            index += 1
            key = f'{slug}-{index}'
        headings.add(key)
    return ids | headings


DEST = r'(<[^>\n]+>|(?:[^()\s]|\([^()\n]*\))+)'
DEFINITION = re.compile(r'^ {0,3}\[([^\]]+)\]:\s*' + DEST)
INLINE = re.compile(r'(?<!\\)\[[^\]\n]*\]\(\s*' + DEST + r"""(?:\s+(?:"[^"]*"|'[^']*'|\([^)]*\)))?\s*\)""")
REFERENCE = re.compile(r'(?<!\\)\[([^\]]+)\]\[([^\]]*)\]')


def check_links(path: Path, root: Path) -> list[str]:
    errors = []
    targets = []
    definitions = set()
    references = []
    for number, line in enumerate(prose(path).splitlines(), 1):
        if match := DEFINITION.match(line):
            definitions.add(match[1].casefold())
            targets.append((number, match[2]))
            continue
        targets.extend((number, match[1]) for match in INLINE.finditer(line))
        references.extend((number, m[2] or m[1]) for m in REFERENCE.finditer(line))
    label = path.relative_to(root).as_posix()
    for number, key in references:
        if key.casefold() not in definitions:
            errors.append(f'{label}:{number}: undefined reference [{key}]')
    for number, raw in targets:
        target = raw.strip('<>')
        url = urlsplit(target)
        if url.scheme or url.netloc:
            continue
        dest = (path.parent / unquote(url.path)).resolve() if url.path else path
        if not dest.is_relative_to(root) or not dest.exists():
            errors.append(f'{label}:{number}: broken local link {target}')
        elif url.fragment and dest.suffix.lower() == '.md' and unquote(url.fragment) not in anchors(dest):
            errors.append(f'{label}:{number}: missing anchor {target}')
    return errors
