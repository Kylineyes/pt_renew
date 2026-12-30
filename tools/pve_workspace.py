"""只核 PVE 开发树。drill 在全新目录试验 Git 稀疏检出和恢复，不操作原仓库。"""
import argparse
from contextlib import ExitStack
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
import pve_modules as modules
from pve_offline import WORK, check_root, digest, plain, require, walk
from pve_source_check import BASE, COMMIT, MANIFEST, verify_inputs, verify_overlay
from pve_build import check_source, overlay_files
from guest_runtime import TREE, checkout, simple_env

EXCLUDE = ('src/renderer', 'docs', '.github', 'resources', 'config/patches', 'tests', 'examples',
           'cloud', 'src/preload', 'src/wsl-guest')
EXCLUDED_PIN = 'a95f9f553b8671236bd0f8e203963a90282bfcd736602d2f5b25aeef02a51e68'
DIST = 'src/packages/process-host/dist'
DIST_PIN = '51d8be26a420697d1e0bff996cee97a66afe9c9989f74f3a654c9a968e0c9359'
BUILDER = 'node_modules/.pnpm/@esbuild+win32-x64@0.28.2/node_modules/@esbuild/win32-x64/esbuild.exe'
POLICY = HERE / 'ex030_provider/pve_policy.js'


def git_env(temp):
    env = simple_env(temp)
    git = shutil.which('git.exe')
    require(git and Path(git).is_absolute(), '需要本地 Git')
    env.update(PATH=str(Path(git).parent) + os.pathsep + env['PATH'], GIT_CONFIG_NOSYSTEM='1',
               GIT_CONFIG_GLOBAL='NUL', GIT_ALLOW_PROTOCOL='', GIT_TERMINAL_PROMPT='0', GIT_OPTIONAL_LOCKS='0')
    return env


def git(repo, env, *args):
    return subprocess.check_output(['git', '-C', repo, '-c', 'core.autocrlf=false', '-c', 'core.longpaths=true',
                                    '-c', 'core.fsmonitor=false', *args], env=env, stdin=subprocess.DEVNULL,
                                   timeout=180).decode('utf-8').strip()


def pinned_files(repo, folders, pin):
    result = {}
    for name in folders:
        check_root(repo / name)
        for path in walk(repo / name):
            result[path.relative_to(repo).as_posix()] = [plain(path), digest(path)]
    require(hashlib.sha256(json.dumps(result, sort_keys=True).encode()).hexdigest() == pin,
            '源码或本地生成物与核验基线不同')
    return result


def check_git(repo, env, sparse):
    check_root(repo / '.git')
    require(Path(git(repo, env, 'rev-parse', '--show-toplevel')) == repo and
            git(repo, env, 'rev-parse', 'HEAD') == COMMIT and git(repo, env, 'rev-parse', 'HEAD^{tree}') == TREE,
            '不属于指定的第三方开发树')
    require(not git(repo, env, 'diff', '--cached', '--name-only'), '存在已暂存修改')
    skipped = {line[2:] for line in git(repo, env, '-c', 'core.quotePath=false', 'ls-files', '-t', '-z').split('\0')
               if line.startswith('S ')}
    expected = set(git(repo, env, 'ls-files', '-z', '--', *EXCLUDE).strip('\0').split('\0'))
    require(len(expected) == 13901 and skipped == (expected if sparse else set()), '稀疏范围与预期不符')
    if sparse:
        require(not any(os.path.lexists(repo / name) for name in EXCLUDE), '排除目录有额外内容')
    else:
        require(pinned_files(repo, EXCLUDE, EXCLUDED_PIN).keys() == expected, '候选未全部由 Git 跟踪')
    check_source(repo, env)
    verify_overlay(overlay_files(repo, env))


def policy(repo, temp):
    # 只调用固定的编译器。产物作为字节比较，不加载 CLI、用户配置或打包后的策略程序。
    compiler = repo / BUILDER
    check_root(compiler.parent)
    require(plain(compiler) == 11694592 and digest(compiler) ==
            'c7bee37877d0aa6a046e52783fa0a2cf1a9ce5579d68bb3083bda99d4bff18ef', 'esbuild 身份不符')
    require(digest(POLICY) == '975d194287326c2b81d53b874bca6374cfa7eb448d941988ada207a419f25f9c', '固定策略入口发生变化')
    env = {k: os.environ[k] for k in ('SystemRoot', 'WINDIR')}
    env.update(TEMP=str(temp), TMP=str(temp))
    meta, bundle = temp / 'inputs.json', temp / 'bundle.cjs'
    result = subprocess.run([compiler, '--platform=node', '--format=cjs', '--bundle', '--log-level=warning',
                             '--sourcefile=pve_policy.js', '--metafile=' + str(meta), '--outfile=' + str(bundle)],
                            input=POLICY.read_bytes(), cwd=repo, env=env, capture_output=True, timeout=60, check=True)
    require(not result.stderr, '静态打包出现警告')
    inputs = sorted(json.loads(meta.read_bytes())['inputs'])
    require(hashlib.sha256(json.dumps(inputs).encode()).hexdigest() ==
            '020e37e8e6a1cd3a1d1968d9c4a72223c636b729f0e79b3669d56bcffbee3bde', '静态依赖图改变')
    require(digest(bundle) == 'e6a05ce27273b6ceb0277393b39bbaaab8d2571913773d5c0ba74e36dca97bda',
            '精简后策略编译结果变化')
    print('策略静态打包输入与原始产物一致：', len(inputs), '项；未执行待验代码')


def trial(root, env):
    # 从独立原料而非工作树副本检出，验证排除项确实可由 Git 恢复。
    check_root(BASE)
    verify_inputs(BASE, MANIFEST)
    repo = checkout(BASE, root, env)
    check_source(repo, env, apply=True)
    check_git(repo, env, False)
    git(repo, env, 'sparse-checkout', 'set', '--no-cone', '/*', *('!/' + d + '/' for d in EXCLUDE))
    check_git(repo, env, True)
    with ExitStack() as stack:
        index, retained, packed = modules.verify_kit(stack, modules.KIT)
        current = modules.inventory(modules.MODULES)
        reduced = modules.slim(index)
        require(current in (index, reduced), '本地依赖清单不一致')
        modules.materialize(repo / 'node_modules', reduced, retained, packed)
    pinned_files(modules.REPO, (DIST,), DIST_PIN)
    shutil.copytree(modules.REPO / DIST, repo / DIST)
    pinned_files(repo, (DIST,), DIST_PIN)
    policy(repo, root)
    git(repo, env, 'sparse-checkout', 'disable')
    check_git(repo, env, False)
    print('独立检出、稀疏及恢复核对通过：13901 个 Git 文件、13 个项目覆盖项')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=('audit', 'drill'))
    args = parser.parse_args()
    require(os.name == 'nt', '仅适用于项目 Windows 环境')
    check_root(WORK)
    modules.room(WORK, 1024**3 if args.action == 'drill' else 32 * 1024**2)
    with tempfile.TemporaryDirectory(dir=WORK) as tmp:
        root = Path(tmp)
        env = git_env(root)
        if args.action == 'drill':
            trial(root, env)
        else:
            repo = modules.REPO
            check_git(repo, env, (repo / '.git/info/sparse-checkout').exists())
            pinned_files(repo, (DIST,), DIST_PIN)
            policy(repo, root)


if __name__ == '__main__':
    main()
