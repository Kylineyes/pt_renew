"""本机证据条件预检。空 ETW 会话不启用事件提供者，权限测试不打开真实运行时。"""
import argparse
import ctypes as ct
import json
from pathlib import Path
import subprocess as sp
import tempfile
from uuid import uuid4

from guest_runtime import TOOLS, digest, need, simple_env
from pve_build import ROOT, check_machine, check_source, environment


def trace_access():
    """尝试创建唯一、空的实时会话，成功也只说明可创建，不代表能取得网络事件。"""
    # Windows x64 EVENT_TRACE_PROPERTIES 的固定头 120 字节，末尾留给会话名。
    need(ct.sizeof(ct.c_void_p)==8,'需要 64 位 Windows')
    props = (ct.c_uint32*256)()
    props[0] = ct.sizeof(props)  # Wnode.BufferSize
    props[10] = 1               # Wnode.ClientContext：QPC
    props[11] = 0x20000         # WNODE_FLAG_TRACED_GUID
    props[16] = 0x100           # EVENT_TRACE_REAL_TIME_MODE
    props[29] = 120             # LoggerNameOffset
    handle = ct.c_uint64()
    name = 'pt-renew-ex030-'+uuid4().hex
    api = ct.windll.advapi32
    status = api.StartTraceW(ct.byref(handle),name,ct.byref(props))
    if status==0:
        need(api.ControlTraceW(handle,None,ct.byref(props),1)==0,'空会话停止失败')
    return status


def check_policy():
    repo = ROOT/'src'
    check_source(repo,environment(ROOT))
    node = ROOT/'bin/node.exe'
    need(digest(node)==TOOLS['node'][3],'Node 摘要不符')
    # 从已核验源码目录解析相对模块，输出只存在于内存。运行目录没有侧车或用户数据。
    bundler = """
        const source = require('node:fs').readFileSync(0, 'utf8')
        const [file] = require('esbuild').buildSync({
          stdin: {contents: source, resolveDir: process.cwd(), sourcefile: 'pve_policy.js'},
          platform: 'node', format: 'cjs', bundle: true, write: false, logLevel: 'silent'
        }).outputFiles
        process.stdout.write(file.contents)
    """
    with tempfile.TemporaryDirectory(dir=ROOT) as temp:
        env = simple_env(Path(temp))
        bundle = sp.check_output([node,'-e',bundler],cwd=repo,env=env,timeout=40,
                                 input=Path(__file__).with_name('pve_policy.js').read_bytes())
        output = sp.check_output([node,'-'],input=bundle,cwd=temp,env=env,timeout=30)
    data = json.loads(output)
    need(data==dict(scope='source-only',pairedDenied=2,teamDenied=2,input=False),'权限验证未完成')
    return data


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--project-pve',action='store_true')
    args = parser.parse_args()
    check_machine(args.project_pve)
    print(json.dumps(dict(start_trace=trace_access(),network_events=False,p1_allowed=False)))
    print(json.dumps(check_policy()))
    # 不把取得空会话创建权或源码级反例通过误报为完整事件见证。
    raise SystemExit(2)
