"""独立复核两份已知 CLI 文本的绑定差异；不启动 CLI，不签发 H2 资格。"""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import zipfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from pve_offline import WORK, SOURCE, check_root, plain, publish, require

KIT = WORK / 'cli-inputs.zip'
CHECKER = HERE / 'ex030_provider/h2-rebuild-cli.cjs'
CHECKER_SHA = 'ab676e2caeb8c822a29af35ddd015176263f302deb7df61562f9402225c1c93e'
MODULES = {
    'acorn@8.16.0/node_modules/acorn/dist/acorn.js':
        ('acorn/dist/acorn.js', '2261c5f0e4abe860e889dfc67081683a4ba4d27deb7f4cbc8ad06a1b7fdd510c'),
    'eslint-scope@9.1.2/node_modules/eslint-scope/dist/eslint-scope.cjs':
        ('eslint-scope/dist/eslint-scope.cjs', '615c9351593f8d8d3a2700fad7c288b0e0d48188fe4ef70e98707887ac9b302b'),
    'esrecurse@4.3.0/node_modules/esrecurse/esrecurse.js':
        ('esrecurse/index.js', 'aa99847033c240a621fe987f0e06b754f388f22abd11a05bdf9cdd00794b7350'),
    'esrecurse@4.3.0/node_modules/esrecurse/package.json':
        ('esrecurse/package.json', '3bc67cb54672ec6957b53947613c23599371bf9222dbbe97275d20516a561a20'),
    'estraverse@5.3.0/node_modules/estraverse/estraverse.js':
        ('estraverse/index.js', '818578222a4686be24197cac7e9ea00a6b32a0312c86a2bb946ec4b7faeee93c'),
}
INPUTS = {f'src/node_modules/.pnpm/{src}': ('node_modules/' + name, pin)
          for src, (name, pin) in MODULES.items()}
INPUTS.update({
    'h2-warm/orcad/out/cli/index.js': ('left.txt', 'd36c727b2f4207859ea0ef1f0703cab4e48f28819744f0392272af3336289af9'),
    'h2-warm-renew1/orcad/out/cli/index.js': ('right.txt', '2fe4001bf88246d8329287809668081cdab77c6c447d549f31e637746ecfae49'),
})


def checked(data, pin):
    require(hashlib.sha256(data).hexdigest() == pin, '静态复核输入摘要不符')
    return data


def read_input(path, pin):
    check_root(path.parent)
    require(plain(path) <= 4_000_000, '输入文件过大')
    return checked(path.read_bytes(), pin)


def prepare(source, kit):
    check_root(kit.parent)
    if os.path.lexists(kit):
        raise FileExistsError(kit)
    parts = {key: read_input(source / src, pin) for src, (key, pin) in INPUTS.items()}
    with tempfile.TemporaryDirectory(dir=kit.parent) as temp:
        staged = Path(temp) / 'cli-inputs.zip'
        with zipfile.ZipFile(staged, 'x', compression=zipfile.ZIP_DEFLATED) as z:
            for key, data in parts.items():
                z.writestr(key, data)
        require(verified_parts(staged) == parts, '复核包读回不一致')
        publish(staged, kit)


def verified_parts(kit):
    require(plain(kit) <= 9_000_000, '复核包过大')
    with zipfile.ZipFile(kit) as z:
        require(sorted(z.namelist()) == sorted(name for name, _ in INPUTS.values()), '复核包文件集合不符')
        require(all(m.file_size <= 4_000_000 for m in z.infolist()), '复核成员过大')
        return {key: checked(z.read(key), pin) for key, pin in INPUTS.values()}


def compare(kit):
    parts = verified_parts(kit)
    # 冻结比较器原件不可改；仅将内存副本中唯一的模块根指向独立小包。
    code = read_input(CHECKER, CHECKER_SHA)
    prefix = b'../../build/pve30/src/node_modules/'
    require(code.count(prefix) == 1, '比较器模块根不符')
    node = shutil.which('node')
    require(node and Path(node).is_absolute(), '需要本机 Node.js（支持 --permission）')
    with tempfile.TemporaryDirectory(dir=kit.parent) as tmp:
        root = Path(tmp)
        for key, data in parts.items():
            # esrecurse 的 package.json 指定了入口，不能依赖 Node 的 index.js 回退。
            path = root / ('node_modules/esrecurse/esrecurse.js' if key == 'node_modules/esrecurse/index.js' else key)
            path.parent.mkdir(parents=True, exist_ok=True)
            with path.open('xb') as f:
                f.write(data)
        with (root / 'check.cjs').open('xb') as f:
            f.write(code.replace(prefix, b'./node_modules/'))
        env = {k: os.environ[k] for k in ('SystemRoot', 'WINDIR') if k in os.environ}
        result = subprocess.run([node, '--no-addons', '--no-global-search-paths', '--permission',
                                 '--allow-fs-read=' + tmp, 'check.cjs', 'left.txt', 'right.txt'],
                                env=env, cwd=root, stdin=subprocess.DEVNULL, capture_output=True, timeout=30)
        require(result.returncode == 0 and not result.stderr and result.stdout.strip() == b'1299/464',
                '绑定差异复核失败：' + result.stderr.decode(errors='replace')[:600])
    print('静态比对通过：1299 处、464 种标识符；未执行待验 CLI，不代表现场通过。')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('operation', choices=('prepare', 'check'))
    args = parser.parse_args()
    check_root(WORK.parent)
    if args.operation == 'prepare':
        WORK.mkdir(exist_ok=True)
        check_root(WORK)
        prepare(SOURCE, KIT)
        print('已核验 5 个解析依赖文件和 2 份 CLI 文本，压缩字节：', plain(KIT))
    else:
        check_root(WORK)
        compare(KIT)
