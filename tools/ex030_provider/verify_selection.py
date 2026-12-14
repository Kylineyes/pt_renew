"""使用现有 Qt 6.12.0 及独立校准器测试几何与动作条件，不创建许可，不启动可见窗口。"""
import os
from pathlib import Path
import subprocess as sp
from tempfile import TemporaryDirectory

from build import HERE, checked, generate
from pipe_overlay import WORK
from selection import PROBE, PROBE_SHA, variant
from verify import SAMPLES, load_samples, require, run


def main():
    qt = Path.home()/'scoop/apps/qt6-msvc/current'
    checked(PROBE,PROBE_SHA)
    board = checked(SAMPLES/'probe/A.PCB', '92f1a18c0a7cd84b847431be564a9229b685cee9a626acb2e86c3d3ff10490dd')
    rows = load_samples()['main-batch']['rows']
    text, = [r['30045'] for r in rows if r['30011'] == 'QApplication.mainWindow.selectionDock.selectionText']
    with TemporaryDirectory(dir=WORK) as tmp:
        root = Path(tmp)
        (root/'A.PCB').write_bytes(board)
        env = {k:os.environ[k] for k in ('SystemRoot','WINDIR','COMSPEC','PATHEXT')}
        env.update(PATH=str(qt/'bin')+os.pathsep+str(Path(env['SystemRoot'])/'System32'),
                   QT_PLUGIN_PATH=str(qt/'plugins'),QT_QPA_PLATFORM='offscreen',TEMP=tmp,TMP=tmp,
                   USERPROFILE=tmp,HOME=tmp,APPDATA=tmp,LOCALAPPDATA=tmp)
        p = sp.run([PROBE,'--geometry-only'],cwd=root,env=env,stdin=sp.DEVNULL,capture_output=True,
                   timeout=10,creationflags=sp.CREATE_NO_WINDOW)
        require(p.returncode == 0 and not p.stderr, f'离屏校准失败：{p.returncode} {p.stderr!r}')
        (root/'ft.txt').write_bytes(text.encode())
        (root/'runtime.ps1').write_bytes(variant(generate()))
        test = root/'offline.ps1'
        test.write_bytes((HERE/'test-selection.ps1').read_text('utf-8').encode('utf-8-sig'))
        result, = run(root,test)
        require(result == dict(points=49,bad=16,noInput=True),'未完成拒绝验证')
        print('离屏命中、前置与同窗后验通过，未操作桌面：',result)


if __name__ == '__main__':
    main()
