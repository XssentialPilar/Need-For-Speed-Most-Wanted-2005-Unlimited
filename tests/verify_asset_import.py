"""Exercise the production optional-file transaction in a small isolated Inno fixture."""
import argparse
import hashlib
import os
from pathlib import Path
import stat
import subprocess
import tempfile


FIXTURE = r"""
#define EmbeddedHudPayload
#define EmbeddedNtscMovies
#define EmbeddedHudBytes "14"
[Setup]
AppName=Unlimited asset transaction fixture
AppVersion=1
DefaultDirName={tmp}\Unused
OutputDir=.
OutputBaseFilename=fixture
PrivilegesRequired=lowest
Uninstallable=no
UsePreviousAppDir=no
CreateAppDir=yes
[Tasks]
Name: "hdhud"; Description: "Test"
[Files]
Source: "unlimited-setup-private.dll"; Flags: dontcopy
Source: "upscaled-hud-checksums.tsv"; Flags: dontcopy
Source: "*.hdasset"; Flags: dontcopy
[Dirs]
Name: "{app}\UnlimitedCommunity"
[CustomMessages]
OptionalSkipped=Skipped %1
AssetConflict=Changed %1
AssetTitle=Test
AssetImportFailed=Failed
AssetProgress=Checking
WrongHudSource=Source %1
BackupFailed=Backup %1
[Code]
function VerifyGameDirectory(Dir: string): LongWord;
  external 'VerifyGameDirectory@files:unlimited-setup-private.dll stdcall delayload setuponly';
procedure BackupOriginal(Name: string);
begin
  RaiseException('Unexpected executable backup in disposable fixture');
end;
#include "@IMPORT@"
procedure VerifyByteProgress(Path: string);
var
  Status: TOutputProgressWizardPage;
  Size, Done, Total: Int64;
begin
  if not FileSize64(Path, Size) or (Size = 0) then RaiseException('Missing progress fixture');
  Status := CreateOutputProgressPage('Staging', '');
  { Simulate a multi-GiB queue while using a tiny real file for the final bytes. }
  Total := 1000000000;
  Total := Total * 5;
  Done := (Total div 2) - Size;
  ConfirmStagedBytes(Status, Path, Done, Total);
  if (Done <> Total div 2) or (Status.ProgressBar.Position <> 500) then
    RaiseException('Staging progress overflow');
  Done := Total - Size;
  ConfirmStagedBytes(Status, Path, Done, Total);
  if (Done <> Total) or (Status.ProgressBar.Position >= Status.ProgressBar.Max) then
    RaiseException('Staging finished prematurely');
  ConfirmStagedBytes(Status, Path + '.missing', Done, Total);
  if Total <> -1 then RaiseException('Stale progress for an unavailable file');
  Log('Verified staged byte progress');
end;

function PrepareToInstall(var NeedsRestart: Boolean): string;
var
  Mode, Root, Source, NewMovie, Digest: string;
  Required: Int64;
begin
  Root := AddBackslash(WizardDirValue);
  Mode := ExpandConstant('{param:MODE|}');
  if Mode = 'embedded' then VerifyByteProgress(Root + 'GLOBAL\one.bin');
  Source := ExpandConstant('{param:SOURCE|}');
  if (Mode = 'embedded') or (Mode = 'repair') then Source := '';
  Result := PrepareHudImport(Source, Root);
  if Result <> '' then Exit;
  if (Mode = 'repair') and FileExists(ExpandConstant('{tmp}\@FIRST@.hdasset')) then
    RaiseException('Single-file repair extracted an unnecessary asset');
  if (Mode = 'raced') or (Mode = 'movie') then begin
    NewMovie := 'MOVIES_HD\opening_pal.vp6';
    if not MovieTarget(Root, NewMovie, Digest) or (Digest <> '') then
      RaiseException('Missing movie must be eligible');
    Source := AddBackslash(Source) + 'movie.bin';
    QueueAsset(Source, NewMovie, '', AssetDigest(Source));
    if Mode = 'raced' then begin
      ForceDirectories(ExtractFileDir(Root + NewMovie));
      if not SaveStringToFile(Root + NewMovie, 'concurrent update', False) then
        RaiseException('Could not prepare conflict');
    end;
  end;
  Required := AssetStageBytes(Root);
  Log('Fixture stage size ' + IntToStr(Required));
  if Mode = 'short' then ApplyAssetBudget(Required, Required - 1)
  else if Mode = 'exact' then ApplyAssetBudget(Required, Required)
  else CheckAssetSpace(Root);
end;
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--compiler', type=Path, default=Path(os.environ['LOCALAPPDATA']) /
                        'Programs/Inno Setup 6/ISCC.exe')
    args = parser.parse_args()
    if not __debug__:
        parser.error('Run with assertions enabled.')
    repo = Path(__file__).resolve().parents[1]
    stock = [b'original one', b'original two']
    hd = [b'new one', b'new two']
    names = [Path('GLOBAL/one.bin'), Path('GLOBAL/two.bin')]
    with tempfile.TemporaryDirectory(prefix='mw-import-') as name:
        root = Path(name)
        source = root / 'Source'
        (source / 'GLOBAL').mkdir(parents=True)
        manifest = []
        for filename, before, after in zip(names, stock, hd):
            manifest.append(f'{filename}\t{hashlib.sha256(before).hexdigest()}\t{hashlib.sha256(after).hexdigest()}\n')
            (source / filename).write_bytes(after)
            (root / (hashlib.sha256(after).hexdigest() + '.hdasset')).write_bytes(after)
        (source / 'movie.bin').write_bytes(b'new movie')
        (root / 'upscaled-hud-checksums.tsv').write_text(''.join(manifest), encoding='ascii')
        dll = root / 'unlimited-setup-private.dll'
        subprocess.run(['i686-w64-mingw32-clang.exe', '-std=c17', '-O2', '-Wall', '-Wextra', '-Werror',
                        '-nostdlib', '-shared', '-fno-stack-protector', '-Wl,--entry,_DllMain@12',
                        'installer/native/setup_private.c', 'installer/native/setup_private.def', '-lkernel32',
                        '-lbcrypt', '-lgdi32', '-o', dll], cwd=repo, check=True)
        script = root / 'fixture.iss'
        fixture = FIXTURE.replace('@IMPORT@', str(repo / 'installer/include/AssetImport.iss'))
        script.write_text(fixture.replace('@FIRST@', hashlib.sha256(hd[0]).hexdigest()), encoding='utf-8-sig')
        subprocess.run([args.compiler, '/Q', script], cwd=root, check=True)
        (source / names[0]).chmod(stat.S_IREAD)
        for mode in ('embedded', 'repair', 'exact', 'short', 'updated', 'protected', 'previous', 'movie', 'raced'):
            target = root / mode
            (target / 'GLOBAL').mkdir(parents=True)
            backup = target / 'UnlimitedCommunity/BeforeUnlimited'
            expected = sum(map(len, hd)) + 2 * sum(map(len, stock))
            for filename, data in zip(names, stock):
                (target / filename).write_bytes(data)
            if mode in ('updated', 'repair'):
                (target / names[0]).write_bytes(hd[0])
                expected -= len(hd[0]) + 2 * len(stock[0])
            if mode in ('updated', 'protected'):
                (target / names[0]).chmod(stat.S_IREAD)
            if mode == 'protected':
                expected = 0
            if mode == 'previous':
                (backup / 'GLOBAL').mkdir(parents=True)
                (backup / names[0]).write_bytes(b'first backup')
                expected -= len(stock[0])
            if mode in ('movie', 'raced'):
                expected += len(b'new movie')
            log = root / (mode + '.log')
            result = subprocess.run([root / 'fixture.exe', '/VERYSILENT', '/SUPPRESSMSGBOXES', '/SP-', '/NORESTART',
                                     f'/MODE={mode}', f'/DIR={target}', f'/SOURCE={source}', f'/LOG={log}'],
                                    timeout=60, creationflags=subprocess.CREATE_NO_WINDOW)
            text = log.read_text(encoding='utf-8-sig', errors='replace')
            assert result.returncode == (10 if mode == 'raced' else 0), (mode, result.returncode, text[-1800:])
            assert f'Fixture stage size {expected}' in text, (mode, expected, text[-1800:])
            if mode == 'embedded':
                assert 'Verified staged byte progress' in text
            wanted = stock if mode in ('short', 'protected', 'raced') else hd
            assert [(target / path).read_bytes() for path in names] == wanted, mode
            assert bool((target / names[0]).stat().st_mode & stat.S_IWRITE) == (mode not in ('updated', 'protected'))
            assert not (source / names[0]).stat().st_mode & stat.S_IWRITE
            if mode == 'short':
                assert 'Insufficient space for optional files' in text and not backup.exists()
            if mode == 'updated':
                assert not (backup / names[0]).exists()
            if mode == 'previous':
                assert (backup / names[0]).read_bytes() == b'first backup'
            if mode in ('exact', 'raced'):
                assert [(backup / path).read_bytes() for path in names] == stock
            if mode in ('movie', 'raced'):
                movie = target / 'MOVIES_HD/opening_pal.vp6'
                assert movie.read_bytes() == (b'concurrent update' if mode == 'raced' else b'new movie')
            assert not list((target / 'UnlimitedCommunity').glob('SetupAssets-*'))
            print('PASS', mode, flush=True)


if __name__ == '__main__':
    main()
