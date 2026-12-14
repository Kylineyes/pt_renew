"""本机只读输入与源码权限预检。默认不启动 ETW、运行时或校准窗口，不签发现场许可。"""
import argparse
import ctypes as ct
import json
from pathlib import Path
import subprocess as sp
import tempfile
from uuid import uuid4

from guest_runtime import TOOLS, digest, need, simple_env
from pve_build import PROJECT, ROOT, check_machine, check_source, environment
from pve_probe import DIST, material


# 只比对当前资格构建和原始 P1 输入，不把本批历史探针报告当作下一槽的现场批准。
QUALIFICATION = 'eccc26475b64923f900f57424fc9910960ee572daccf1c6b82450ad33a79acd5'
WAVE = PROJECT/'.local-analysis/acceptance-wave'
READ_INPUTS = {
    PROJECT/'build/ex030-cache/batch.exe':'835ff58b9c0765b947147cce61e08a6a80626a25c539dec2065b59b522fbdf83',
    PROJECT/'build/ex030-cache/cache-read.exe':'f0c673694f2e324599e97beb6fde26a55c767a6b269f08a2b4c7262d75a6cc76',
    WAVE/'ex030-cache/probe/A.PCB':'92f1a18c0a7cd84b847431be564a9229b685cee9a626acb2e86c3d3ff10490dd',
    WAVE/'ex030-orca/timing/audit_p1.py':'249f75745c48ac950f0cc3c1a05359b142c27a1578f1f578cc7e2a29f33c0579',
    WAVE/'ex030-orca/timing/capture.py':'9e4a7eebc4911838a0d7438beb2637191b9337f355de647492cbd5f974f359f1',
}


def check_read_inputs():
    path = DIST/'build-0.1.0+f436959b25ca.json'
    need(digest(path)==QUALIFICATION,'资格制品清单不符')
    files = material()
    need(files==json.loads(path.read_bytes()),'资格制品已变化')
    for item,expected in READ_INPUTS.items():
        need(digest(item)==expected,'只读输入已变化：'+item.name)
    return dict(qualification_files=len(files['slot']),read_inputs=len(READ_INPUTS))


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


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--project-pve',action='store_true')
    parser.add_argument('--trace-access',action='store_true',help='仅诊断普通用户空 ETW 会话创建权，不采集事件')
    args = parser.parse_args(argv)
    check_machine(args.project_pve)
    if args.trace_access:
        status = trace_access()
        print(json.dumps(dict(scope='trace-access-only',start_trace=status,network_events=False,p1_allowed=False)))
        return 2 if status else 0
    result = check_read_inputs()
    result.update(scope='inputs-only',policy=check_policy(),network_events=False,
                  p1_allowed=False,dispatch_allowed=False)
    print(json.dumps(result))
    return 0


if __name__=='__main__':
    raise SystemExit(main())
