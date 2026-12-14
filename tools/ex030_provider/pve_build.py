"""专用 PVE 客体的独立构建入口，不能用来启动 Orca 或发布动作。"""
import argparse
import ctypes
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess as sp
import sys
import tarfile

from guest_runtime import COMMIT, TOOLS, checkout, digest, fingerprint, install_tools, need, simple_env, verify_inputs

PROJECT = Path(__file__).resolve().parents[2]
BASE = PROJECT/'.local-analysis/acceptance-wave/ex030-orca/runtime-kit/payload'
ROOT = PROJECT/'build/pve30'
MANIFEST = '42cffba6d3074958473dca0109ed86bf4347516c13f3afb9ea08748d30719c0e'
MOBILE_LOCK = '3e4d39643c23335f37a21582970d4f187b650f71f37e8266453374ea61d96752'
LOCK = 'a2213dc92d6dfc09fd524b18daf2a77b8a80c9aa81d370dbe869ea4add8bf7e3'


def check_machine(approved):
    need(approved, '仅适用于用户确认的项目专用 PVE 客体')
    need(sys.platform=='win32' and sys.version_info>=(3,12) and ctypes.sizeof(ctypes.c_void_p)==8,
         '需要 Windows x64 与 Python 3.12 以上')
    need(not ctypes.windll.shell32.IsUserAnAdmin(), '禁止提权运行')
    origin = verify_inputs(BASE, MANIFEST)
    need(fingerprint()==origin['host'], '不是已确认的项目客体')
    need(ROOT.resolve()==ROOT and ctypes.windll.kernel32.GetDriveTypeW(ROOT.anchor)==3, '构建根重定向或非本地磁盘')
    need(shutil.disk_usage(ROOT.parent).free>=18*1024**3, '需 18 GiB 空间余量')


def environment(root):
    env = simple_env(root)
    del env['ORCA_USER_DATA'], env['ORCA_USER_DATA_PATH']
    for key in ('ProgramFiles','ProgramFiles(x86)','ProgramW6432','ProgramData','SystemDrive',
                'NUMBER_OF_PROCESSORS','PROCESSOR_ARCHITECTURE','OS','CommonProgramFiles','CommonProgramFiles(x86)'):
        env[key] = os.environ[key]
    system = Path(env['SystemRoot'])/'System32'
    git = shutil.which('git.exe')
    need(git,'缺少 Git')
    env['PATH'] = os.pathsep.join(map(str,[root/'bin',root/'rust/bin',system,system.parent,system/'Wbem',
                                          system/'WindowsPowerShell/v1.0',Path(git).parent,Path(sys.executable).parent]))
    env.update(CI='true',HUSKY='0',GIT_CONFIG_GLOBAL='NUL',GIT_CONFIG_NOSYSTEM='1',GIT_TERMINAL_PROMPT='0',
               CARGO_HOME=str(root/'cargo'),PNPM_HOME=str(root/'pnpm'),ORCA_NODE_RUNTIME_CACHE_DIR=str(root/'cache'),
               PNPM_CONFIG_STORE_DIR=str(root/'store'),PNPM_CONFIG_VERIFY_DEPS_BEFORE_RUN='error',
               npm_config_python=sys.executable, npm_config_devdir=str(root/'gyp'),
               npm_config_userconfig=str(root/'home/.npmrc'), npm_config_cache=str(root/'npm'))
    vswhere = Path(env['ProgramFiles(x86)'])/'Microsoft Visual Studio/Installer/vswhere.exe'
    vs = sp.check_output([vswhere,'-latest','-products','*','-requires','Microsoft.VisualStudio.Component.VC.Tools.x86.x64',
                          '-property','installationPath','-utf8'],env=env,cwd=root,timeout=15).decode().strip()
    vc = Path(vs)/'VC/Auxiliary/Build/vcvars64.bat'
    need(vc.is_absolute() and vc.is_file(),'缺少 MSVC x64 开发环境')
    cmd = f'cmd.exe /d /u /c call "{vc}" >nul && set'
    result = sp.check_output(cmd,executable=system/'cmd.exe',env=env,cwd=root,timeout=45).decode('utf-16-le')
    return {name.upper():value for line in result.splitlines() if '=' in line and not line.startswith('=')
            for name,value in [line.split('=',1)]}


# 固定 static.rust-lang.org/dist/2026-11-27/ 的 x86_64-pc-windows-msvc 组件。
RUST = {
    'cargo':'2b11b1e1838b7a4725d3a1c9a8ada9224725a288a7aefaa2f63a172f2428fc1c',
    'rustc':'89d7f3846c892f5c025dfbb8b9a0291895cf51c80441b9e9e4a1139b7218ea6c',
    'rust-std':'d0c5ef973943cc926f5d57716ffbaec82f94f30557da4607a668ba9b09b922a6',
}


def install_rust():
    dest = ROOT/'rust'
    dest.mkdir()
    for name,expected in RUST.items():
        path = BASE.parents[1]/'pve'/(name+'.tar.xz')
        need(digest(path)==expected,'Rust 官方组件校验失败')
        with tarfile.open(path,'r|xz') as archive:
            for entry in archive:
                parts = entry.name.split('/')
                if len(parts)<4 or parts[2] not in ('bin','lib') or not entry.isfile():
                    continue
                target = dest.joinpath(*parts[2:])
                need(target.resolve()==target and target.is_relative_to(dest),'组件目标越界')
                target.parent.mkdir(exist_ok=True,parents=True)
                with archive.extractfile(entry) as src,target.open('xb') as out:
                    shutil.copyfileobj(src,out)
    rust_versions()


def rust_versions():
    env = environment(ROOT)
    for name in ('rustc','cargo'):
        exe = ROOT/'rust/bin'/(name+'.exe')
        version = sp.check_output([exe,'--version'],cwd=ROOT,env=env,timeout=60).decode().strip()
        need(version.startswith(name+' 1.100.1 '),'工具版本不符：'+version)
        print(version,digest(exe))


SIDECAR = 'src/main/computer/computer-sidecar.ts'
SIDECAR_SHA = '01477e5ef3d909c5155c1574bb164ae4d2db10416d70c30e4f7861f4dbd62157'


def overlay_files(repo,env):
    """修正全量编译发现的入口缺失和未读属性，不改变原包。"""
    files = {p.relative_to(BASE/'overlay').as_posix():p.read_bytes() for p in (BASE/'overlay/src').rglob('*.ts')}
    def patch(key, before, after):
        raw = files[key]
        need(raw.count(before.encode())==1, '缺少唯一修改点：'+key)
        files[key] = raw.replace(before.encode(),after.encode())
    key = 'src/main/computer/desktop-script/desktop-script-provider-client.ts'
    for name in ('platform','scriptPath'):
        patch(key,'private readonly '+name+':',name+':')
    # 侧车由创建者通过 IPC 明确要求收尾。等待 PowerShell 的 close 后才允许侧车报正常退出。
    key = 'src/main/computer/desktop-script/runtime-host/desktop-script-serve-channel.ts'
    patch(key,'if (code !== 0 || signal || this.stderrTail) process.exitCode = 1',"""if (code !== 0 || signal || this.stderrTail) process.exitCode = 1
      if (process.env.ORCA_COMPUTER_SIDECAR === '1' && process.env.EX030_PROBE_ONLY === '1') {
        process.stdout.write('provider-closed\\n', () => process.exit(process.exitCode ?? 0))
      }""")
    key = SIDECAR
    # 仅父进程 IPC，非 RPC；资格查询完成后先明确停止提供方，不能把断开管道当成退出。
    git = shutil.which('git.exe',path=env['PATH'])
    files[key] = sp.check_output([git,'-C',repo,'show',COMMIT+':'+key],env=env,timeout=30)
    need(hashlib.sha256(files[key]).hexdigest()==SIDECAR_SHA,'上游侧车不符')
    patch(key,'  void handleMessage(message)',"""  if (process.env.EX030_PROBE_ONLY === '1' && message === 'ex030:stop-provider') {
    shutdownProviders()
    return
  }
  void handleMessage(message)""")
    key = 'src/main/computer/sidecar-transport/sidecar-client.ts'
    patch(key,'      child.disconnect()',"""      if (process.env.EX030_PROBE_ONLY === '1') child.send('ex030:stop-provider')
      else child.disconnect()""")
    patch(key,"      child.once('close', (code, signal) => {", """      let receipt = ''
      let diagnostic = false
      child.stdout?.on('data', (chunk: Buffer) => { receipt = (receipt + chunk.toString()).slice(0,64) })
      child.stderr?.on('data', () => { diagnostic = true })
      child.once('close', (code, signal) => {""")
    patch(key,'if (code === 0 && !signal) resolve()',"""if (code === 0 && !signal && !diagnostic &&
            (process.env.EX030_PROBE_ONLY !== '1' || receipt === 'provider-closed\\n')) resolve()""")
    key = 'src/main/orcad/main.ts'
    anchor = '} else {\n  assertOrcadServerRuntime()'
    patch(key,anchor,"""} else if (process.argv.length === 4 && process.argv[2] === '--orcad-profile-state-preflight') {
  assertOrcadServerRuntime()
  void import('./runtime-launch/orcad-profile-preflight')
    .then(({ runOrcadProfilePreflight }) => runOrcadProfilePreflight(process.argv[3], { nativeFeatures: true }))
    .then(() => process.stdout.write('', () => process.exit(0)), (err: unknown) => {
      console.error('构建预检失败：', err instanceof Error ? err.message.slice(0, 300) : '未知')
      process.exit(1)
    })
"""+anchor)
    # 复用上游进程所有者的退出语义：必须等入口（含全部清理）兑现，再由进程自己退出。
    patch(key,".then(m => m.runCalibration()).catch(() => {\n    console.error('隔离运行时未正常完成')\n    process.stdin.pause()\n    process.exitCode = 1",
          """.then(m => m.runCalibration()).then(() => {
    process.exit(process.exitCode ?? 0)
  }).catch((err: unknown) => {
    const known = ['仍有在途请求','侧车退出异常','侧车退出超时','创建者提前断开','侧车断开或仍有在途请求']
    const index = err instanceof Error ? known.indexOf(err.message) : -1
    console.error('隔离运行时未正常完成：' + (known[index] ?? '未分类'))
    process.exit(1)""")
    return files


def check_source(repo,env,apply=False):
    files = overlay_files(repo,env)
    git = shutil.which('git.exe',path=env['PATH'])
    def local(*args):
        return sp.check_output([git,'-c','core.autocrlf=false',*args],cwd=repo,env=env,timeout=90).decode().strip()
    need(local('rev-parse','HEAD')==COMMIT,'来源提交变化')
    changes = set(local('diff','--name-only','HEAD').splitlines())
    generated = {'.build/windows-process-tree/x64/windows-process-tree.node'}
    for exe in ('orca.exe','orca-administrator-restart.exe'):
        generated.update('.build/windows-cli-launcher/x64/'+exe+s for s in ('','.sha256'))
    changes.update(set(local('ls-files','--others','--exclude-standard').splitlines())-generated)
    if apply and SIDECAR not in changes and digest(repo/SIDECAR)==SIDECAR_SHA:
        changes.add(SIDECAR)
    need(changes==files.keys(),'存在非预期源码差异：'+str(changes^files.keys()))
    pending = {}
    for name,data in files.items():
        target = repo/name
        current = digest(target)
        if target.read_bytes()==data:
            continue
        original = SIDECAR_SHA if name==SIDECAR else digest(BASE/'overlay'/name)
        need(apply and current==original,'覆盖内容不符：'+name)
        pending[target] = data
    for target,data in pending.items():
        target.write_bytes(data)
        need(target.read_bytes()==data,'覆盖写入失败')
    local('diff','--check','HEAD')


def init():
    ROOT.mkdir()
    install_tools(BASE, ROOT)
    env = environment(ROOT)
    checkout(BASE, ROOT, env)
    check_source(ROOT/'src',env,apply=True)
    for name,filename in [('node.zip','node-v24.22.3-win-x64.zip'),('node.lib','node-v24.22.3-win-x64-node.lib'),
                          ('node-headers.tar.gz','node-v24.22.3-headers.tar.gz')]:
        shutil.copyfile(BASE/name,ROOT/'cache'/filename)
    (ROOT/'source.json').write_text(json.dumps({'commit':COMMIT,'input':MANIFEST}),encoding='utf-8')


def run(step,proxy):
    repo = ROOT/'src'
    need(json.loads((ROOT/'source.json').read_bytes())=={'commit':COMMIT,'input':MANIFEST}, '构建槽未就绪')
    env = environment(ROOT)
    if step=='overlay':
        check_source(repo,env,apply=True)
        return
    check_source(repo,env)
    if proxy:
        env.update(HTTPS_PROXY='http://127.0.0.1:10808',HTTP_PROXY='http://127.0.0.1:10808')
    for name,tool in TOOLS.items():
        need(digest(ROOT/'bin'/(name+'.exe'))==tool[3],'工具已变更')
    def verify_locks():
        need(digest(repo/'pnpm-lock.yaml')==LOCK and digest(repo/'mobile/pnpm-lock.yaml')==MOBILE_LOCK,
             '依赖锁变更')
    verify_locks()
    args = ['run',step]
    if step=='build:orcad':
        need(not any((ROOT/'dist').glob('build-*.json')), '已有核验清单，必须另立构建槽')
        rust_versions()
        # 成品不能位于源码下；Node 会优先解析上层开发依赖而非同目录的原生模块。
        args.extend(['--out-dir',str(ROOT/'dist/orcad')])
    if step=='bun':
        args = ['rebuild','bun']
    if step in ('tc:node','tc:cli'):
        # 官方项目执行器的 Bun 检查路径比原生 tsc 节省内存；只启一个检查线程。
        args.extend(['--compiler=bun','--bun-threads=1','--bun-concurrency=1'])
    if step in ('deps','mobile'):
        args = ['install','--frozen-lockfile','--store-dir',str(ROOT/'store'),'--reporter=append-only']
        if step=='deps':
            # 与上游 install-node-dependencies 一致；Node 服务不需要下载 Electron 并重编其 ABI。
            args.append('--ignore-scripts')
    if step=='process-tree':
        # 此模块每次都用 node-gyp rebuild 全编。避免 MSBuild 增量跟踪日志超出 MAX_PATH。
        env['TrackFileAccess'] = 'false'
        cmd = [ROOT/'bin/node.exe','config/scripts/native-build/windows/build-windows-process-tree-addon.mjs','--arch=x64']
    else:
        cmd = [ROOT/'bin/pnpm.exe',*args]
    proc = sp.run(cmd,env=env,cwd=repo/'mobile' if step=='mobile' else repo,
                  stdin=sp.DEVNULL,timeout=3600)
    verify_locks()
    proc.check_returncode()
    print('完成：',step)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('step',choices=['init','overlay','rust','deps','bun','mobile','build:packages',
                                        'build:mobile-web','process-tree','tc:node','tc:cli','build:orcad'])
    parser.add_argument('--project-pve',action='store_true')
    parser.add_argument('--proxy',action='store_true')
    args = parser.parse_args()
    check_machine(args.project_pve)
    if args.step=='init':
        init()
    elif args.step=='rust':
        install_rust()
    else:
        run(args.step,args.proxy)


if __name__=='__main__':
    main()
