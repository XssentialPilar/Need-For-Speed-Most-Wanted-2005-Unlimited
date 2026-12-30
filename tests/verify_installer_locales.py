"""Audit the installer translations, without compiling or launching Setup."""

import argparse
from codecs import BOM_UTF8
from collections import Counter
import os
from pathlib import Path
import re
import unicodedata


INSTALLER = Path(__file__).resolve().parents[1] / 'installer'
INCLUDES = INSTALLER / 'include'
# File, Windows language ID and native name, in the order of the language picker.
LANGUAGES = {
    'en': ('Default', '0409', 'English'),
    'es': ('Spanish', '0c0a', 'Español'),
    'fr': ('French', '040c', 'Français'),
    'de': ('German', '0407', 'Deutsch'),
    'it': ('Italian', '0410', 'Italiano'),
    'nl': ('Dutch', '0413', 'Nederlands'),
    'pt': ('Portuguese', '0816', 'Português (Portugal)'),
    'pl': ('Polish', '0415', 'Polski'),
    'ru': ('Russian', '0419', 'Русский'),
    'ja': ('Japanese', '0411', '日本語'),
    'sv': ('Swedish', '041d', 'Svenska'),
    'da': ('Danish', '0406', 'Dansk'),
}
TABLES = {
    'manager/Messages.iss': 'Essentials PackHint PackInvalid PackConflict PackSpace PackNews',
    'Messages.iss': """
        WrongGame GameOpen BackupFailed AssetTitle AssetSubtitle AssetInstructions
        UpscaledHudSource HDCutsceneSource AssetImportFailed AssetConflict WrongHudSource
        WrongMovieSource AssetProgress EmbeddedHud EmbeddedHudInstructions InstallHud OptionalSkipped""",
    'StudioMessages.iss': """
        NoSpeed MissingData ReadIssue PickRoot CheckGame ValidGame WelcomeLead InstallDone
        StartGame OpenFolder ReviewChanges Highlights ReadySafe GameFolder Customize Summary
        InstallingNow OptionalFilms KeepMovies InstallStopped""",
}
WITH_FILENAME = {'BackupFailed', 'AssetConflict', 'WrongHudSource', 'WrongMovieSource', 'OptionalSkipped'}
LITERALS = {
    'NoSpeed': ('speed.exe',), 'PickRoot': ('speed.exe',), 'StartGame': ('speed.exe',),
    'MissingData': ('TRACKS', 'GLOBAL', 'GLOBALB.BUN', 'GlobalB.lzc'),
    'WrongGame': ('Need for Speed Most Wanted (2005)', '1.3'),
    'ValidGame': ('PC 1.3',), 'ReadySafe': (r'UnlimitedCommunity\BeforeUnlimited',),
    'KeepMovies': ('VP6',), 'AssetInstructions': ('VP6',), 'EmbeddedHudInstructions': ('VP6',),
}
TOKEN = re.compile(r'%[0-9]+|%n|%|\[[^\]]*\]|[\[\]]')
# Replacement character and common double-encoded Latin letters, punctuation or BOM.
BROKEN_UTF8 = re.compile(r'\ufffd|\u00c3[\x80-\xbf]|\u00e2\u20ac|\u00ef\u00bb\u00bf')


def require(condition, problem):
    if not condition:
        raise ValueError(problem)


def read_table(path, custom=False):
    raw = path.read_bytes()
    if custom:
        require(raw.startswith(BOM_UTF8), f'{path.name} must have a UTF-8 BOM')
    sections = {}
    section = None
    for i, line in enumerate(raw.decode('utf-8-sig').splitlines(), 1):
        where = f'{path.name}:{i}'
        if not line.strip() or line.lstrip().startswith(';'):
            continue
        if line.startswith('[') and line.endswith(']'):
            section = line[1:-1]
            require(section not in sections, f'{where} duplicate section {section}')
            sections[section] = {}
            continue
        key, equals, value = line.partition('=')
        require(section and key and equals, f'{where} malformed entry')
        require(key not in sections[section], f'{where} duplicate {key}')
        if custom:
            require(value and value == value.strip(), f'{where} empty or padded {key}')
        value = value.strip()
        require(unicodedata.is_normalized('NFC', value) and
                not any(unicodedata.category(c) in ('Cc', 'Cf') for c in value) and
                not BROKEN_UTF8.search(value), f'{where} invalid text in {key}')
        sections[section][key] = value
    expected = {'CustomMessages'} if custom else {'LangOptions', 'Messages', 'CustomMessages'}
    require(sections.keys() == expected, f'{path.name} unexpected sections {list(sections)}')
    return sections


def check_custom(script):
    names = set()
    for filename, keys in TABLES.items():
        path = INSTALLER / filename if '/' in filename else INCLUDES / filename
        include = path.relative_to(INSTALLER).as_posix().replace('/', '\\')
        require(script.count(f'#include "{include}"') == 1, f'Check inclusion of {filename}')
        table = read_table(path, custom=True)['CustomMessages']
        expected = {f'{lang}.{key}' for lang in LANGUAGES for key in keys.split()}
        require(table.keys() == expected, f'{filename} missing or unexpected {sorted(table.keys() ^ expected)}')
        require(names.isdisjoint(keys.split()), f'{filename} redefines an existing key')
        names.update(keys.split())
        for name, value in table.items():
            key = name.split('.')[1]
            tokens = ['%1'] if key in WITH_FILENAME else []
            if key == 'Highlights':
                tokens = ['%n'] * 4
                parts = value.split('%n%n')
                require(len(parts) == 3 and all(p.strip() for p in parts), f'{name} needs three paragraphs')
            if key == 'WelcomeLead':
                require(len(value) < 130, f'{name} too long for the welcome page')
            require(TOKEN.findall(value) == tokens, f'{name} expected placeholders {tokens}')
            for literal in LITERALS.get(key, ()):
                # The GLOBAL folder should not match the name of GLOBALB.BUN.
                pattern = r'(?<!\w)' + re.escape(literal) + r'(?!\w)'
                require(re.search(pattern, value, re.ASCII), f'{name} missing {literal}')
    # Resolve literal includes relative to their owner, including nested imports.
    sources = []
    pending = [(INSTALLER, script)]
    seen = set()
    while pending:
        directory, source = pending.pop()
        sources.append(source)
        for include in re.findall(r'^#include "([^"]+\.iss)"', source, re.M):
            path = directory / include.replace('\\', '/')
            if path.name not in TABLES and path not in seen:
                seen.add(path)
                pending.append((path.parent, path.read_text('utf-8-sig')))
    calls = re.findall(r"(?:CustomMessage\(\s*'|\{cm:)(\w+)", '\n'.join(sources), re.I)
    require(names.issuperset(calls), f'Undefined custom messages {sorted(set(calls) - names)}')
    print(f'OK: {len(names)} custom messages in {len(LANGUAGES)} languages ({len(names) * len(LANGUAGES)} entries)')


def check_inno(script, root):
    block = script.split('[Languages]', 1)[1].split('#include', 1)[0]
    expected = []
    reference = {}
    total = 0
    for lang, (stem, language_id, title) in LANGUAGES.items():
        filename = f'{stem}.isl' if lang == 'en' else f'Languages\\{stem}.isl'
        expected.append(f'Name: "{lang}"; MessagesFile: "compiler:{filename}"')
        path = root.joinpath(*filename.split('\\'))
        sections = read_table(path)
        options = sections.pop('LangOptions')
        native = re.sub(r'<([\da-fA-F]{4})>', lambda m: chr(int(m[1], 16)), options['LanguageName'])
        require(options['LanguageID'].lower() == '$' + language_id and native == title,
                f'{filename} wrong language ID or native name')
        table = {f'{section}.{k}': v for section, rows in sections.items() for k, v in rows.items()}
        total += len(table)
        if lang == 'en':
            require(len(table) >= 293, 'Incomplete or outdated Default.isl (expected Inno Setup 6.5+)')
            reference = table
        # Inno 6.7.3 omits an empty, optional help note from Dutch and Japanese.
        if lang in ('nl', 'ja') and reference.get('Messages.HelpTextNote') == '':
            table.setdefault('Messages.HelpTextNote', '')
        require(table.keys() == reference.keys(), f'{filename} unexpected keys {sorted(table.keys() ^ reference.keys())}')
        for key, value in table.items():
            require(value or not reference[key], f'{filename} empty {key}')
            # Two upstream typos in unused dialogs. Neither condition is enabled by Unlimited.
            if lang == 'it' and key == 'Messages.PrepareToInstallNeedsRestart' and not re.search(
                    r'\bNeedsRestart\s*:=', script, re.I):
                value = value.replace('.%Per completare', '. Per completare')
            if lang == 'sv' and key == 'Messages.ConfirmDeleteSharedFile2' and 'Uninstallable=no' in script:
                value = value.replace('%n%n%1%n%n', '%n%n')
            # Formatting line breaks vary by language, but each argument must appear exactly as often.
            actual = Counter(TOKEN.findall(value.replace('%n', '')))
            wanted = Counter(TOKEN.findall(reference[key].replace('%n', '')))
            require('%' not in actual and actual == wanted, f'{filename} {key} expected {wanted}, got {actual}')
    entries = [row.strip() for row in block.splitlines() if row.strip() and not row.lstrip().startswith(';')]
    require(entries == expected, 'Unexpected [Languages] order, name or MessagesFile in Unlimited.iss')
    print(f'OK: {len(expected)} Inno Setup language files ({total} entries)')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--inno-dir', type=Path,
                        default=Path(os.getenv('LOCALAPPDATA', '.')) / 'Programs' / 'Inno Setup 6')
    args = parser.parse_args()
    source = (INSTALLER / 'Unlimited.iss').read_text('utf-8-sig')
    check_custom(source)
    check_inno(source, args.inno_dir)
