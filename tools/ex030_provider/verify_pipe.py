"""测试本机原版命名管道模块和新常驻桥；既不启动 orcad，也不连接现用实例。"""
import ctypes as ct
from ctypes import wintypes as w
from concurrent.futures import ThreadPoolExecutor
import json
import msvcrt
import os
from pathlib import Path
import shutil
import subprocess as sp
from tempfile import TemporaryDirectory
from uuid import UUID, uuid4

from pipe_overlay import HERE, WORK, checked, overlay, source

# 固定 d02f63665294434d86853308bdff93e484b43ca2 的附加模块。
PARTS = {
    'main/computer/desktop-script/runtime-host/desktop-script-request-queue.ts':'25609aaea0fd1753b12d8f1c6615fa8df116dd8b45a6e0ffe4289b5759d1af4c',
    'main/computer/runtime-client-error.ts':'f4d011837b8dd7190484dd8c1a8bf2838dfd8d2945448e712cf693db039146e1',
    'shared/remote-runtime/rpc/local-runtime-rpc-limits.ts':'cbf685722535558cb534d0f2c080d80e3d0cf5439d9ba065a7f85fe58b096608',
    'shared/text/own-retained-string.ts':'b00f60c35f0da5016c3bdfa3e6a0a10db43931f5a52c7411a135b110d943f811',
    'shared/text/owned-utf16-suffix.ts':'1ca0bb35dfff2d9f3c02caee3d05b0e0c97378df71c878622acf703524d2c475',
}


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def exchange(child):
    msg = json.loads(child.stdout.readline())
    tag = str(UUID(msg['tag']))
    endpoint = rf'\\.\pipe\orca-{child.pid}-{tag[:4]}'
    require(msg['pid'] == child.pid and msg['endpoint'] == endpoint and child.poll() is None, '管道来源不符')
    server_pid = ct.WinDLL('kernel32', use_last_error=True).GetNamedPipeServerProcessId
    server_pid.argtypes = [w.HANDLE, ct.POINTER(w.DWORD)]
    server_pid.restype = w.BOOL
    owner = w.DWORD()
    with open(endpoint,'r+b',buffering=0) as pipe:
        require(server_pid(msvcrt.get_osfhandle(pipe.fileno()),ct.byref(owner)) and
                owner.value == child.pid and child.poll() is None, '原进程不是管道持有者')
        pipe.write((tag+'\n').encode())
        require(pipe.readline(128) == '仅传输校准\n'.encode(), '传输帧不符')
    child.stdin.write(b'done\n')
    child.stdin.flush()
    return owner.value


def verify(selection=False, *, portable_tools=None):
    name = 'ex030-'+uuid4().hex
    with TemporaryDirectory(dir=WORK, prefix='test-') as tmp:
        root = Path(tmp)/name
        if portable_tools is None:
            files = overlay(selection)
            bun, node = shutil.which('bun'), shutil.which('node')
        else:
            from pack_runtime import portable
            files = portable()
            bun, node = portable_tools/'bun.exe', portable_tools/'node.exe'
        transport = 'main/runtime/rpc/transports/unix-socket-transport.ts'
        files['src/'+transport] = source(transport).encode('utf-8')
        for part,digest in PARTS.items():
            files['src/'+part] = checked(WORK/part,digest)
        for path,data in files.items():
            dest = root/path
            dest.parent.mkdir(exist_ok=True,parents=True)
            dest.write_bytes(data)
        env = {k:os.environ[k] for k in ['SystemRoot','WINDIR','COMSPEC','PATHEXT']}
        env.update(EX030_ROOT=str(root), PATH=str(Path(env['SystemRoot'])/'System32'))
        layout = dict(HOME='home', USERPROFILE='home', APPDATA='roaming', LOCALAPPDATA='local',
                      TEMP='tmp', TMP='tmp', XDG_CONFIG_HOME='config', XDG_DATA_HOME='data',
                      XDG_CACHE_HOME='cache', ORCA_USER_DATA='profile', ORCA_USER_DATA_PATH='profile')
        for key, relative in layout.items():
            directory = root/relative
            directory.mkdir(exist_ok=True)
            env[key] = str(directory)
        # 只用现有 Bun 的纯语法转换，不安装依赖，也不执行上游入口。
        transform = """
        const tr = new Bun.Transpiler({loader:'ts',target:'node'});
        for (const f of process.argv.slice(1)) {
          const js = tr.transformSync(await Bun.file(f).text());
          await Bun.write(f, js);
        }
        """
        sp.run([bun,'-e',transform,*(s for s in files if s.endswith('.ts'))],
               cwd=root,env=env,timeout=12,check=True)
        if portable_tools is not None:
            env['EX030_PROBE_ONLY'] = '1'
        args = [node,HERE/'pipe-test.mjs']
        with sp.Popen(args,env=env,stdin=sp.PIPE,stdout=sp.PIPE,stderr=sp.PIPE,
                      creationflags=sp.CREATE_NO_WINDOW,cwd=root) as child, ThreadPoolExecutor(1) as pool:
            try:
                pid = pool.submit(exchange,child).result(timeout=8)
                out,err = child.communicate(timeout=15)
            except BaseException:
                if child.poll() is None:
                    child.kill()
                child.wait(4)
                print(child.stderr.read().decode(errors='replace'))
                raise
            require(not err and child.returncode == 0, f'原等待 {child.returncode}：{err.decode(errors="replace")}')
            result = json.loads(out)
            require(result == dict(launches=1,denied=1,providerExit=0,mode='components-only'), '缺组件回执')
            print(json.dumps(dict(result,owner=pid,holderExit=child.returncode)))


if __name__ == '__main__':
    verify()
    verify(True)
