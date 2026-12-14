"""生成可搬入一次性 Windows x64 客体的 EX-030 只读构建包，不会构建或启动运行时。"""
import json
import subprocess as sp

from build import BASE, HERE, TARGET, checked, replace_once, sha256
from pipe_overlay import COMMIT, POLICY, SERVER, overlay
from guest_runtime import ARCHIVES, TREE, digest, fingerprint, inventory, verify_inputs


KIT = BASE/'runtime-kit'
PAYLOAD = KIT/'payload'


def portable():
    """保留上一轮候选并另生成可搬运版，只有原锁定校准器才可能通过读门。"""
    files = overlay(False)
    ps = files['bin/runtime.ps1'].decode('utf-8-sig')
    old = sha256(files['bin/runtime.ps1']).hexdigest()
    ps = replace_once(ps, "    $expected = '"+str(TARGET).replace("'", "''")+"'",
                      "    $expected = [IO.Path]::Combine($PSScriptRoot,'target','batch.exe')")
    marker = "    if ($op.tool -ceq 'handshake') { return }"
    ps = replace_once(ps, marker, marker+"\n    if ($env:EX030_PROBE_ONLY) { throw '资格预检只允许握手' }")
    files['bin/runtime.ps1'] = ps.encode('utf-8-sig')

    def change(path, before, after):
        key = 'src/'+path
        files[key] = replace_once(files[key].decode('utf-8'),before,after).encode('utf-8')

    change(POLICY,old,sha256(files['bin/runtime.ps1']).hexdigest())
    anchor = '  if (!/^[1-9]'
    change(POLICY,anchor,"""  // 无目标资格预检不产生目标身份；此模式 RPC 与脚本两侧都禁止应用读取。
  if (process.env.EX030_PROBE_ONLY === '1') {
    if (process.env.EX030_TARGET_PID || process.env.EX030_TARGET_BIRTH || process.env.EX030_SELECT) {
      throw new Error('预检和窗口模式不可混用')
    }
    return join(root, 'profile')
  }
"""+anchor)
    anchor = '    const { request, callerScope } = parsed'
    change(SERVER+'runtime-rpc-request-admission.ts',anchor,anchor+"""
    if (process.env.EX030_PROBE_ONLY && !['status.get','computer.capabilities'].includes(request.method)) {
      return this.buildError(request.id, 'bad_request', '资格预检不允许读取应用')
    }""")
    # 官方构建会分别执行两项加载检查；不能使第二项误入普通运行入口或伪造成功。
    anchor = '} else {\n  assertOrcadServerRuntime()'
    change('main/orcad/main.ts',anchor,"""} else if (process.argv.length === 3 && process.argv[2] === '--orcad-structured-provider-load-check') {
  void import('./native-runtime/orcad-structured-provider-smoke')
    .then(({ smokeLoadOrcadStructuredProviders }) => smokeLoadOrcadStructuredProviders())
    .then(() => process.exit(0), () => process.exit(1))
"""+anchor)
    if any(str(TARGET.parents[2]).encode() in s for s in files.values()):
        raise ValueError('仍包含当前工作区的绝对路径')
    return files


def prepare():
    if PAYLOAD.resolve()!=PAYLOAD:
        raise ValueError('输出目录有重定向')
    PAYLOAD.mkdir(exist_ok=True)
    files = {'overlay/'+name: data for name,data in portable().items()}
    for name in ('guest_runtime.py','guest_probe.py'):
        files[name] = (HERE/name).read_text('utf-8').encode('utf-8')
    files['origin.json'] = json.dumps({'commit':COMMIT, 'host':fingerprint()},sort_keys=True).encode()
    for name,data in files.items():
        path = PAYLOAD/name
        if path.resolve()!=path:
            raise ValueError('输出路径有重定向')
        path.parent.mkdir(exist_ok=True,parents=True)
        if path.exists():
            checked(path,sha256(data).hexdigest())
        else:
            with path.open('xb') as out:
                out.write(data)
    for name,expected in ARCHIVES.items():
        target = PAYLOAD/name
        if not target.exists():
            archive = KIT/name
            if digest(archive)!=expected:
                raise ValueError('归档摘要不符：'+name)
            archive.rename(target)
    pack = PAYLOAD/'source.pack'
    if not pack.exists():
        repo = KIT/'source.git'
        cmd = ['git','-C',repo]
        if repo.resolve()!=repo or sp.check_output([*cmd,'rev-parse',COMMIT+'^{tree}']).decode().strip()!=TREE:
            raise ValueError('来源提交或树不符')
        sp.run([*cmd,'fsck','--full','--no-dangling',COMMIT],check=True,timeout=180)
        archive, = (repo/'objects/pack').glob('*.pack')
        # 每次 fetch 的压缩顺序不固定；信任锚是提交与目录树，客体须再次独立导入。
        digest(archive)
        archive.rename(pack)
    records = inventory(PAYLOAD, exclude={'manifest.json'})
    expected = set(ARCHIVES) | set(files) | {'source.pack'}
    if set(records)!=expected:
        raise ValueError('输出根内有清单外文件')
    manifest = json.dumps(records,sort_keys=True,indent=2).encode()
    path = PAYLOAD/'manifest.json'
    if path.exists():
        checked(path,sha256(manifest).hexdigest())
    else:
        with path.open('xb') as out:
            out.write(manifest)
    verify_inputs(PAYLOAD,sha256(manifest).hexdigest())
    print('客体输入包：',PAYLOAD,'\n清单 SHA-256：',sha256(manifest).hexdigest())


if __name__ == '__main__':
    prepare()
