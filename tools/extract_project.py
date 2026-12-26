"""Generate an editable ALGP project from a cartridge and local sources."""
import argparse
import hashlib
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
DIGEST = '269fe6686faa216567c7f1ce4c173a515d9b67450473daaa0d59fce26d8597e7'
STEPS = 'texts images sprites_png maps_png portraits icons maps image videos'.split()


def prepare(project):
    template = ROOT / 'tools/project'
    shutil.copytree(ROOT / 'src', project / 'src')
    for item in template.iterdir():
        if not item.is_file() or (item.name != "Makefile" and item.suffix not in {".ld", ".py", ".csv", ".md"}):
            continue
        folder = project / 'tools'
        if item.name in ('Makefile', 'entry.ld', 'README.md'):
            folder = project
        elif item.name == 'tables.csv':
            folder = project / 'data/engine'
        folder.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(item, folder / item.name)
    (project / 'data/maps').mkdir()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('rom', type=Path)
    parser.add_argument('--out', type=Path, default=ROOT / 'editable')
    args = parser.parse_args()
    if args.out.exists() or args.out.is_symlink():
        parser.error('Output already exists. Choose a new directory with --out.')
    cart = args.rom.read_bytes()
    if hashlib.sha256(cart).hexdigest() != DIGEST:
        parser.error('Expected the European ALGP revision 0 ROM.')
    args.out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=args.out.parent, prefix='.extract-') as tmp:
        project = Path(tmp) / 'project'
        prepare(project)
        folder = project / "reference"
        folder.mkdir()
        (folder / "eu.gba").write_bytes(cart)
        for step in STEPS:
            print(f"Extracting {step}", flush=True)
            subprocess.run([sys.executable, f"tools/{step}.py"], cwd=project, check=True)
        (folder / "eu.gba").unlink()
        folder.rmdir()
        subprocess.run(['make', '-s', 'compile'], cwd=project, check=True)
        project.rename(args.out)
    print(args.out / 'build/boot.gba')


if __name__ == '__main__':
    main()
