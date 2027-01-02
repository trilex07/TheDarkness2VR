"""Run in an x86 MSVC developer prompt with OPENXR_SDK set. No GPU or game."""
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
src = (root / 'src/d3d9.cpp').read_text(encoding='utf-8-sig')
start = src.index('bool EnsureSwapchains(UINT w, UINT h) {')
end = src.index('\n}', start) + 2
with tempfile.TemporaryDirectory(prefix='d2-stereo-') as tmp:
    path = Path(tmp)
    (path / 'setup.inl').write_text(src[start:end], encoding='utf8')
    subprocess.run(['cl', '/nologo', '/std:c++17', '/EHsc', '/utf-8', '/I' + tmp,
                    '/I' + str(root / 'src'), '/I' + str(Path(os.environ['OPENXR_SDK']) / 'include'),
                    str(root / 'tests/swapchain_setup_fixture.cpp'), '/Fe:stereo.exe'], cwd=tmp, check=True)
    subprocess.run([str(path / 'stereo.exe')], cwd=tmp, check=True)
