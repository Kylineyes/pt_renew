"""EX-030 独立客体构建器。主机只允许校验输入及工具；不安装系统组件。"""
import argparse
import ctypes as ct
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess as sp
import sys
import tarfile
import tempfile
import zipfile

COMMIT = 'd02f63665294434d86853308bdff93e484b43ca2'
TREE = '7e99b95a7dbecff8988b326141fb0963a7ba8c85'
ARCHIVES = {
    'node.zip':'e612af99f626ab415ea225af6bce5c971feb448cb5cae250bb1c3fa50c5f7d9f',
    'node-headers.tar.gz':'bc93bde109befc916a62348caae708a48f9550150d786398fea2d773607c18da',
    'node.lib':'a0a84aa03917b578d286010b7521837e9ff1136ffb2e4a406c14316c33fd06f7',
    'bun.zip':'cd2c0fccc78f3ede1f50ca827a15f063eda13d4d150a3d0674f4f6e323d864a5',
    'pnpm.tgz':'29d1d7d99bf6ec6d0a3dbb0ec5656f0d16e997e8be676ca45c581d11cb71f753',
    'pnpm-native.tgz':'492a9087c3489069727f7ba03c95faf41651a39f60872c9b4542397b48c45738',
}
TOOLS = {
    'node':('node.zip','node-v24.22.3-win-x64/node.exe','v24.22.3',
            '86fc4785327db5f5c7558dc6156c543b433c313e813a222e088086222ab4afa6'),
    'bun':('bun.zip','bun-windows-x64/bun.exe','1.4.4',
           'cb1d8e6564e655e49d30cead359750a1cbbd12f42651caa4b62244d7bd93c244'),
    'pnpm':('pnpm-native.tgz','package/pnpm.exe','12.18.0',
            '914a039dcfdd75a040eee5bb67a0658f249dda116c4eb049419a3da396982d7a'),
}
BASE = Path(__file__).resolve().parent


def need(ok, why):
    if not ok:
        raise ValueError(why)


def digest(path):
    need(path.is_file() and not path.is_symlink() and path.resolve()==path.absolute()
         and path.stat().st_nlink==1, f'文件缺失、重定向或有硬链接：{path.name}')
    with path.open('rb') as stream:
        return hashlib.file_digest(stream,'sha256').hexdigest()


def inventory(root,exclude=()):
    need(root.resolve()==root.absolute() and root.is_dir(),'目录不符')
    result = {}
    def fail(error):
        raise error
    for directory,dirs,files in os.walk(root,onerror=fail):
        for name in dirs:
            path = Path(directory)/name
            need(not path.is_symlink() and not path.is_junction(),'不接受目录链接')
        for name in files:
            path = Path(directory)/name
            key = path.relative_to(root).as_posix()
            if key not in exclude:
                result[key] = digest(path)
    return result


def fingerprint():
    # 仅返回本机安装标识摘要；不同摘要只是必要条件，并不证明客体可丢弃。
    import winreg
    with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, r'SOFTWARE\Microsoft\Cryptography',0,
                        winreg.KEY_READ|winreg.KEY_WOW64_64KEY) as key:
        identity = winreg.QueryValueEx(key,'MachineGuid')[0]
    need(isinstance(identity,str) and len(identity)>=32,'无法核验系统身份')
    return hashlib.sha256(('ex030-guest:'+identity.lower()).encode()).hexdigest()


def verify_inputs(base,expected):
    manifest = base/'manifest.json'
    need(digest(manifest)==expected,'清单与外部摘要不符')
    records = json.loads(manifest.read_bytes())
    need(all(records.get(name)==value for name,value in ARCHIVES.items()),'上游工具不是指定版本')
    need(inventory(base,{'manifest.json'})==records,'输入文件集合或内容改变')
    need({'source.pack','guest_probe.py','overlay/bin/runtime.ps1'}<=records.keys(),'缺少源码、资格探针或提供方')
    origin = json.loads((base/'origin.json').read_bytes())
    need(origin['commit']==COMMIT,'来源不同')
    return origin


def simple_env(root):
    env = {k:os.environ[k] for k in ('SystemRoot','WINDIR','COMSPEC','PATHEXT')}
    for var,name in dict(USERPROFILE='home',HOME='home',APPDATA='roaming',LOCALAPPDATA='local',
                         TEMP='tmp',TMP='tmp',XDG_CONFIG_HOME='config',XDG_CACHE_HOME='cache',
                         XDG_DATA_HOME='data',ORCA_USER_DATA='profile',ORCA_USER_DATA_PATH='profile').items():
        directory = root/name
        directory.mkdir(exist_ok=True)
        env[var] = str(directory)
    env['PATH'] = os.pathsep.join([str(root/'bin'),str(Path(env['SystemRoot'])/'System32')])
    return env


def install_tools(base,root):
    binary = root/'bin'
    binary.mkdir()
    env = simple_env(root)
    versions = {}
    for name,(archive,member,version,expected) in TOOLS.items():
        path = binary/(name+'.exe')
        need(digest(base/archive)==ARCHIVES[archive],'工具归档变化')
        with path.open('xb') as out:
            if archive.endswith('.zip'):
                with zipfile.ZipFile(base/archive) as z, z.open(member) as stream:
                    shutil.copyfileobj(stream,out)
            else:
                with tarfile.open(base/archive) as t:
                    entry = t.getmember(member)
                    need(entry.isfile(),'非法工具条目')
                    with t.extractfile(entry) as stream:
                        shutil.copyfileobj(stream,out)
        need(digest(path)==expected,'可执行文件摘要不符：'+name)
        value = sp.check_output([path,'--version'],cwd=root,env=env,stdin=sp.DEVNULL,timeout=15).decode().strip()
        need(value==version,'工具版本不符：'+name)
        versions[name] = value
    print(json.dumps(versions))
    return binary


def require_guest(origin, approved):
    need(approved,'缺少可丢弃客体确认')
    need(sys.platform=='win32' and sys.version_info>=(3,12) and os.environ.get('PROCESSOR_ARCHITECTURE')=='AMD64',
         '需要 Windows x64 与 Python 3.12 以上')
    need(fingerprint()!=origin['host'],'不可在来源系统构建或启动')
    need(not ct.windll.shell32.IsUserAnAdmin(),'不允许提升运行')
    need(not any(k.upper().startswith(('ORCA_','ORCAD_','EX030_','ELECTRON_','NODE_OPTIONS','PSEXECUTIONPOLICYPREFERENCE'))
                 for k in os.environ),'禁止继承其它运行时、脚本策略或 Node 启动参数')
    need(ct.windll.kernel32.GetDriveTypeW(str(BASE.anchor))==3,'只允许客体内本地固定磁盘')


def import_source(base,root,env):
    repo = root/'src'
    git = shutil.which('git.exe',path=env['PATH'])
    need(git,'缺少 Git')
    def command(*args):
        return sp.check_output([git,*args],env=env,cwd=root,stdin=sp.DEVNULL,timeout=1800).decode().strip()
    command('init','-q',str(repo))
    def local(*args):
        return command('-C',str(repo),'-c','core.autocrlf=false','-c','core.longpaths=true',*args)
    package = base/'source.pack'
    # 只接受该版本的完整浅层包；在写入工作树之前核树及全部可达对象，不回落在线拉取。
    with package.open('rb') as stream:
        sp.run([git,'-C',repo,'index-pack','--stdin'],env=env,stdin=stream,timeout=300,check=True)
    (repo/'.git/shallow').write_bytes((COMMIT+'\n').encode())
    need(local('rev-parse',COMMIT+'^{tree}')==TREE,'版本树不符')
    local('fsck','--full','--no-dangling', COMMIT)
    return repo, local


def checkout(base,root,env):
    repo, local = import_source(base,root,env)
    local('checkout','--detach','-q',COMMIT)
    need(local('status','--porcelain')=='','非全新检出')
    for part in (base/'overlay/src').rglob('*.ts'):
        dest = repo/part.relative_to(base/'overlay')
        need(dest.resolve()==dest and dest.parent.is_dir(),'源码目标不是既有根内普通路径')
        if dest.exists():
            need(dest.stat().st_nlink==1 and dest.is_file(),'源码不是独立文件')
        dest.write_bytes(part.read_bytes())
    local('diff','--check')
    return repo


def build(base,root):
    # 在全新客体的 x64 原生开发命令环境内运行，保留编译器 SDK 环境但不带入当前工作站配置。
    need(shutil.disk_usage(root.parent).free>=18*1024**3,'客体至少需要 18 GiB 可用空间')
    for program in ['git.exe','cl.exe','cargo.exe','rustc.exe','python.exe']:
        need(shutil.which(program),'缺少客体工具：'+program)
    root.mkdir()
    binary = install_tools(base,root)
    env = dict(os.environ,PATH=str(binary)+os.pathsep+os.environ['PATH'],CI='true',
               GIT_CONFIG_GLOBAL='NUL',GIT_CONFIG_NOSYSTEM='1',GIT_TERMINAL_PROMPT='0',
               TEMP=str(root/'tmp'),TMP=str(root/'tmp'),ORCA_NODE_RUNTIME_CACHE_DIR=str(root/'cache'))
    repo = checkout(base,root,env)
    for name,filename in [('node.zip','node-v24.22.3-win-x64.zip'),('node.lib','node-v24.22.3-win-x64-node.lib'),
                          ('node-headers.tar.gz','node-v24.22.3-headers.tar.gz')]:
        shutil.copyfile(base/name,root/'cache'/filename)
    lock = digest(repo/'pnpm-lock.yaml')
    need(lock=='a2213dc92d6dfc09fd524b18daf2a77b8a80c9aa81d370dbe869ea4add8bf7e3','依赖锁不是固定上游版本')
    for args in [('install','--frozen-lockfile','--store-dir',str(root/'store')),('run','build:orcad')]:
        sp.run([binary/'pnpm.exe',*args],cwd=repo,env=env,stdin=sp.DEVNULL,timeout=3600,check=True)
        need(digest(repo/'pnpm-lock.yaml')==lock,'冻结锁文件改变')
    out = repo/'out'
    slot = out/'orcad'
    for name in ['bin/orca.exe','out/cli/index.js','orcad-server.js','computer-sidecar.js',
                 'windows-security.node','windows-process-tree.node','.runtime-node']:
        digest(slot/name)
    need(json.loads((slot/'out/package.json').read_bytes())['version']=='1.4.284','打包版本不符')
    node = out/'runtimes'/('node-'+TOOLS['node'][3])/'node.exe'
    need(digest(node)==TOOLS['node'][3],'非固定 Node 运行时')
    need(not (slot/'bin/orca-launcher.cfg').exists(),'已有启动器配置')
    records = inventory(slot)
    raw = json.dumps(records,sort_keys=True,indent=2).encode()
    with (root/'build.json').open('xb') as stream:
        stream.write(raw)
    print('请独立核准构建清单；本次未启动服务。SHA-256：'+hashlib.sha256(raw).hexdigest())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('step',choices=['verify','build','probe'])
    parser.add_argument('--manifest',required=True,help='由来源系统单独记录的清单摘要')
    parser.add_argument('--disposable-guest',action='store_true',help='已独立确认在无主机资料共享的可丢弃客体中')
    parser.add_argument('--build-hash',help='经独立核准的客体构建清单摘要')
    args = parser.parse_args()
    origin = verify_inputs(BASE,args.manifest)
    if args.step=='verify':
        need(sys.version_info>=(3,12),'请使用 Python 3.12 以上')
        with tempfile.TemporaryDirectory(dir=BASE.parent) as tmp:
            install_tools(BASE,Path(tmp))
            env = dict(os.environ,GIT_CONFIG_NOSYSTEM='1',GIT_CONFIG_GLOBAL='NUL',GIT_TERMINAL_PROMPT='0')
            _, local = import_source(BASE,Path(tmp),env)
            print('完整树验证通过：',local('rev-parse',COMMIT+'^{tree}'))
        return
    require_guest(origin,args.disposable_guest)
    root = BASE.parent/'work'
    need(root.resolve()==root and len(str(root))<=42,'工作根必须是较短的客体本地路径，不含重定向')
    if args.step=='build':
        build(BASE,root)
    else:
        need(args.build_hash and digest(root/'build.json')==args.build_hash,'未核准客体构建')
        # 资格查询不在制品目录内写 Python 字节码。
        sys.dont_write_bytecode = True
        from guest_probe import probe
        probe(BASE,root,args.build_hash)


if __name__=='__main__':
    main()
