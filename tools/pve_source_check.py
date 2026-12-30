"""从保留的离线输入复算 EX-030 源码差异，不读取 build/pve30，不检出或执行上游程序。"""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE / 'ex030_provider'))
from guest_runtime import COMMIT, import_source, simple_env, verify_inputs
from pve_build import BASE, LOCK, MANIFEST, MOBILE_LOCK, overlay_files
from pve_offline import WORK, check_root, require

# 固定原开发树 11 份改动与 2 份新增，不允许用本次生成的内容自证通过。
OVERLAY = '67c43576b32fc0a8a2de825ef6ba130a62fec74a203fe0847f2a60a380db7702'


def verify_overlay(files):
    hashes = {key: hashlib.sha256(data).hexdigest() for key, data in files.items()}
    digest = hashlib.sha256(json.dumps(hashes, sort_keys=True).encode('ascii')).hexdigest()
    require(digest == OVERLAY, '覆盖项路径或原始字节发生变化')
    return digest


def main():
    require(sys.platform == 'win32' and sys.version_info >= (3, 12), '需要 Windows 和 Python 3.12 以上')
    check_root(BASE)
    verify_inputs(BASE, MANIFEST)
    check_root(WORK.parent)
    WORK.mkdir(exist_ok=True)
    check_root(WORK)
    require(shutil.disk_usage(WORK).free > 2**31 + 256 * 1024**2, '保留 2 GiB 后没有足够的对象导入空间')
    git = shutil.which('git.exe')
    require(git and Path(git).is_absolute(), '需要本机 Git')
    with tempfile.TemporaryDirectory(dir=WORK) as temp:
        root = Path(temp)
        env = simple_env(root)
        env.update(PATH=str(Path(git).parent) + os.pathsep + env['PATH'], GIT_CONFIG_GLOBAL='NUL',
                   GIT_CONFIG_NOSYSTEM='1', GIT_TERMINAL_PROMPT='0', GIT_ALLOW_PROTOCOL='')
        repo, _ = import_source(BASE, root, env)
        for name, pin in [('pnpm-lock.yaml', LOCK), ('mobile/pnpm-lock.yaml', MOBILE_LOCK)]:
            data = subprocess.check_output([git, 'cat-file', 'blob', COMMIT + ':' + name], cwd=repo,
                                           env=env, stdin=subprocess.DEVNULL, timeout=30)
            require(hashlib.sha256(data).hexdigest() == pin, '依赖锁不符：' + name)
        identity = verify_overlay(overlay_files(repo, env))
    print('离线源码树、两份依赖锁与 13 个覆盖项复算通过：', identity)
    print('仅校验源码输入，不证明依赖可重装、运行包可重编或现场资格有效。')


if __name__ == '__main__':
    main()
