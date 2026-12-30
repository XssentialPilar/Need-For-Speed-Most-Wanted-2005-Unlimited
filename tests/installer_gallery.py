"""Index unmodified wizard previews and verify the measured control bounds."""
import argparse
from pathlib import Path
import re
import shutil

LANGUAGES = 'es en fr de it nl pt pl ru ja sv da'.split()
VARIANTS = ('standard', 'large', 'system')
PAGES = ('01-welcome', '02-directory', '03-tasks', '04-ready', '05-installing',
         '06-finished', 'state-missing', 'state-preserved', 'state-error')
METRIC = re.compile(r'Preview metrics: (button|label|option) \(.+?\) (\d+)x(\d+) in (\d+)x(\d+) ')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in (*VARIANTS, 'output'):
        parser.add_argument('--' + key, type=Path, required=True)
    args = parser.parse_args()
    total, callbacks = 0, 0
    margins = []
    for mode in VARIANTS:
        destination = args.output / mode
        destination.mkdir(exist_ok=True, parents=True)
        source = getattr(args, mode)
        for language in LANGUAGES:
            log = (source / (language + '.log')).read_text(encoding='utf-8-sig')
            if 'Preview actions passed' not in log or 'Preview layout:' in log or 'Setup artwork unavailable:' in log:
                raise ValueError(f'Failed checks for {mode}/{language}')
            callbacks += 1
            measured = METRIC.findall(log)
            if not any(k == 'button' for k, *_ in measured):
                raise ValueError(f'No button measurements for {mode}/{language}')
            for kind, w, h, width, height in measured:
                if kind == 'button':
                    margins.append((int(width) - int(w), int(height) - int(h)))
            for page in PAGES:
                stem = f'{page}-{language}' if page.startswith('state-') else f'{language}-{page}'
                image = source / (stem + '.png')
                with image.open('rb') as stream:
                    if stream.read(8) != b'\x89PNG\r\n\x1a\n':
                        raise ValueError(f'Invalid image {image}')
                shutil.copyfile(image, destination / f'{language}-{page}.png')
                total += 1
    print(f'{total} previews, {callbacks} routes, {len(margins)} measured buttons, '
          f'minimum spare width {min(w for w, h in margins)} px, height {min(h for w, h in margins)} px')
    html = (Path(__file__).parent / 'installer/installer_gallery.html').read_text(encoding='utf-8')
    (args.output / 'index.html').write_text(html, encoding='utf-8')


if __name__ == '__main__':
    main()
