"""Wrap the exact Windows release without rebuilding the game."""
import hashlib
from pathlib import Path
import sys
import tarfile
import tempfile
import zipfile

source = Path(sys.argv[1])
if hashlib.sha256(source.read_bytes()).hexdigest() != 'e9f6601dd316adf8d147429f05a02b4c806560b6932822f055395c4a01847374':
    raise ValueError('Expected the published Revline 1.7.1 Windows ZIP')
here = Path(__file__).resolve().parent
name = 'Revline-1.7.1'
with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    with zipfile.ZipFile(source) as archive:
        archive.extractall(root)
    for src, dst in [('revline', 'revline'), ('README.md', 'LINUX.md')]:
        (root / dst).write_bytes((here / src).read_bytes().replace(b'\r\n', b'\n'))
    with tarfile.open(name + '-Linux-x86_64-Wine.tar.gz', 'w:gz') as out:
        for path in sorted(root.rglob('*')):
            if path.is_file():
                info = out.gettarinfo(str(path), name + '/' + path.relative_to(root).as_posix())
                info.mode = 0o755 if path.name == 'revline' else 0o644
                info.uid = info.gid = 0
                info.uname = info.gname = 'root'
                info.mtime = 0
                with path.open('rb') as f:
                    out.addfile(info, f)
