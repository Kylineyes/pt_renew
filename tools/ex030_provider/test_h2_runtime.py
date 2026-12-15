"""只测试候选绑定策略、QPC 边界和无目标握手，内存模型不写任何现场文件。"""
import json
import os
from pathlib import Path
import subprocess as sp
from tempfile import TemporaryDirectory
import unittest

from h2_runtime import BASE, ROOT, EXE, IMAGE, PIN, prior, source, digest, transport, render, DEST, review
from guest_runtime import simple_env
from pve_witness import SHELL


class Runtime(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.script,src=transport(digest(prior.P2/'read-clock.node'))
        cls.policy,=[text for key,text in src.items() if key.endswith('/pipe-policy.ts')]

    def test_package(self):
        self.assertEqual(review(),dict(files=301,children=17,remaining=0,dispatch_allowed=False))

    def test_packaged_cli_rejections(self):
        # 直接测包内 Node 和 CLI，不连接运行时，也不复用已结束的资格槽。
        self.check_cli(DEST)

    def check_cli(self,dest):
        args=[dest/prior.NODE_REL,dest/'orcad/out/cli/index.js','--p2-once']
        with TemporaryDirectory(dir=BASE) as tmp:
            root=Path(tmp)
            env=dict(simple_env(root),EX030_READ='1',EX030_H2='unified',EX030_ROOT=tmp,
                     EX030_TARGET_PID='999999999',EX030_TARGET_BIRTH='100000000000000001')
            invalid=json.dumps(['computer','invalid','--environment','local','--app','pid:999999999',
                                '--window-id','1','--json'],separators=(',',':')).encode()
            for n in range(1,28):
                with self.subTest(n=n):
                    p=sp.run(args,cwd=root,env=dict(env,EX030_H2_FRAME=str(n)),input=invalid,
                             capture_output=True,timeout=10,creationflags=sp.CREATE_NO_WINDOW)
                    warmed=2<=n<=26
                    self.assertEqual(p.returncode,1)
                    self.assertEqual(p.stdout,b'p2-ready:no-query\n' if warmed else b'')
                    self.assertIn(('Error: '+('H2 命令不属于本帧' if warmed else '不是一次性校准进程')).encode(),p.stderr)
            self.assertFalse([p for p in root.rglob('*') if p.is_file()])

    def test_binding(self):
        self.assertEqual(digest(EXE),IMAGE)
        text=self.script.decode('utf-8-sig')
        self.assertNotIn('<H2未绑定>',text)
        self.assertIn(str(EXE),text)
        self.assertIn(IMAGE,text)
        self.assertIn(render('h2-runtime.ps1'),text)
        self.assertIn(render('h2-runtime.ts'),self.policy)
        self.assertEqual(text.count('H2Budget.Issue('),3)
        self.assertEqual(text.count('$script:h2Dispatch = $true'),1)
        self.assertIn('H2Budget.Issue(start,now,stage>0)',text)
        self.assertNotIn('now-start<System.Diagnostics.Stopwatch.Frequency/2',text)
        self.assertNotIn('now-start < System.Diagnostics.Stopwatch.Frequency/2',text)

    def test_policy(self):
        body=self.policy+'''
import assert from 'node:assert/strict'
const nonce='0'.repeat(32)
const name='ex030-'+nonce
const root=join(ROOT,name)
const base={EX030_READ:'1',EX030_ROOT:root}
const probe={...base,EX030_PROBE_ONLY:'1'}
const env={...base,EX030_H2:'unified',EX030_TARGET_PID:'15',EX030_TARGET_BIRTH:'134418018901107165',
  EX030_H2_START:'3504510373285',EX030_H2_ENTRY:'a'.repeat(64),EX030_H2_PLAN:'b'.repeat(64)}
const slot=join(BASE,name)
const entry={birth:env.EX030_TARGET_BIRTH,handle:'96',holder:'12',holder_birth:'134418018901107100',image:IMAGE,
  mode:'--external-h2',nonce,pid:'15',slot:slot.replaceAll('\\\\','/'),start:env.EX030_H2_START}
const plan={scope:'h2-external-once',name,start:entry.start,candidate:PIN,target:IMAGE,dispatch_allowed:true,scenario:'H2'}
function loader(a=entry,b=plan) {
  return (path,hash)=>{
    if(path===join(slot,'entry-consumed.json') && hash===env.EX030_H2_ENTRY) return JSON.stringify(a)
    if(path===slot+'.plan.json' && hash===env.EX030_H2_PLAN) return JSON.stringify(b)
    throw Error('错误的绑定来源')
  }
}
h2RuntimePolicy(root,probe,()=>assert.fail('资格运行不得读取入口'))
h2RuntimePolicy(root,env,loader())
for (const key of Object.keys(env)) {
  const v={...env};delete v[key];assert.throws(()=>h2RuntimePolicy(root,v,loader()))
}
for (const k of ['EX030_H2','EX030_TARGET_PID','EX030_CHAIN','EX030_H2_FRAME','ex030_h2']) {
  assert.throws(()=>h2RuntimePolicy(root,{...probe,[k]:'1'},loader()))
}
for (const patch of [{EX030_H2_START:'0'},{EX030_TARGET_BIRTH:'42'},{EX030_TARGET_PID:'16'},
                     {EX030_H2_ENTRY:'f'.repeat(64)},{EX030_H2_PLAN:'0'.repeat(64)},{EX030_H2:'legacy'}]) {
  assert.throws(()=>h2RuntimePolicy(root,{...env,...patch},loader()))
}
for (const patch of [{pid:15},{holder:'15'},{holder_birth:'999999999999999999'},{mode:'--check-h2-entry'},
                     {extra:1},{nonce:'1'.repeat(32)},{image:'a'.repeat(64)},{slot:'other'},{handle:'0'}]) {
  assert.throws(()=>h2RuntimePolicy(root,env,loader({...entry,...patch})))
}
for (const patch of [{dispatch_allowed:false},{scenario:'H1'},{candidate:IMAGE},{target:PIN},{name:'other'},{start:'12'}]) {
  assert.throws(()=>h2RuntimePolicy(root,env,loader(entry,{...plan,...patch})))
}
'''
        prefix='\n'.join('const '+k+'='+json.dumps(str(v)) for k,v in dict(ROOT=ROOT,BASE=BASE,PIN=PIN,IMAGE=IMAGE).items())
        node=prior.DEST/prior.NODE_REL
        result=sp.run([node,'--input-type=module-typescript','-'],input=(prefix+'\n'+body).encode(),
                      capture_output=True,creationflags=sp.CREATE_NO_WINDOW,timeout=10)
        self.assertEqual(result.returncode,0,result.stderr.decode(errors='replace'))

    def run_ps(self,script,args,stdin=b'',**variables):
        env={k:v for k,v in os.environ.items() if not k.upper().startswith('EX030_')}
        with TemporaryDirectory(dir=BASE) as tmp:
            path=Path(tmp)/'bin/runtime.ps1'
            path.parent.mkdir()
            path.write_bytes(script)
            result=sp.run([SHELL,'-NoLogo','-NoProfile','-NonInteractive','-File',path,*args],cwd=tmp,
                          env=dict(env,EX030_ROOT=tmp,EX030_READ='1',**variables),input=stdin,capture_output=True,
                          creationflags=sp.CREATE_NO_WINDOW,timeout=20)
            self.assertEqual(list(Path(tmp).iterdir()),[path.parent])
        return result

    def test_deadlines(self):
        script="""$ErrorActionPreference='Stop'
Add-Type -TypeDefinition @'
"""+source('H2Budget.cs')+"""
'@
$t=[Diagnostics.Stopwatch]::GetTimestamp()
if ([H2Budget]::Frame(1,$t) -or [H2Budget]::Initialize(0) -or [H2Budget]::Initialize($t-3000000000L)) { throw '错误起点' }
if (![H2Budget]::Initialize($t) -or [H2Budget]::Initialize($t+1)) { throw '重复设置起点' }
foreach ($i in 1..26) {
    $limit=if ($i -eq 1) { 3000000000L } elseif ($i -lt 21) { 10800000000L } else { 15000000000L }
    if (![H2Budget]::Frame($i,$t+$limit-1) -or [H2Budget]::Frame($i,$t+$limit)) { throw '帧边界' }
}
if ([H2Budget]::Frame(0,$t) -or [H2Budget]::Frame(27,$t) -or [H2Budget]::Issue($t-1,$t,$false) -or
    ![H2Budget]::Issue($t,$t+4999999,$false) -or [H2Budget]::Issue($t,$t+5000000,$true)) { throw '动作边界' }
$end=$t+10800000000L
if ([H2Budget]::Issue($end-2,$end,$false) -or ![H2Budget]::Issue($end-2,$end,$true)) { throw '末七分钟' }
"""
        result=self.run_ps(script.encode('utf-8-sig'),[])
        self.assertEqual(result.returncode,0,result.stderr)
        self.assertFalse(result.stderr)

    def test_minimal_capabilities(self):
        from h2_channel import section
        from h2_runtime import confirm_caps
        from read_main import load_checks
        from copy import deepcopy
        # 只提取两个构造返回值的纯函数；测试进程中没有常驻循环、窗口读取或输入函数。
        text=self.script.decode('utf-8-sig')
        body='\n'.join(section(text,'function '+key+' ', '\n}')+'\n}' for key in
                       ('Get-OrcaHandshake','Get-CalibrationHandshake'))
        body+='\n$script:transitionLive=$true\nGet-CalibrationHandshake | ConvertTo-Json -Depth 10 -Compress\n'
        p=self.run_ps(body.encode('utf-8-sig'),[])
        self.assertEqual(p.returncode,0,p.stderr)
        caps=json.loads(p.stdout)
        cli=dict(ok=True,result=deepcopy(caps),_meta=dict(runtimeId='model'))
        cli['result']['supports']['observation']['treeDiff']=True
        native=dict(ok=True,requestId=1,capabilities=caps)
        audit=load_checks()[0]
        confirm_caps(audit,cli,native,'model')
        for group,key in [('actions','typeText'),('actions','pressKey'),('observation','screenshot'),
                          ('windows','focus'),('windows','targetByIndex'),('input','background')]:
            for result in (cli['result'],caps):
                values=result['supports'][group]
                values[key]=not values[key]
                with self.assertRaises(ValueError):
                    confirm_caps(audit,cli,native,'model')
                values[key]=not values[key]

    def test_disabled(self):
        hello=b'{"tool":"handshake","requestId":1}\n'
        denied=b'{"tool":"get_app_state","requestId":2}\n'
        result=self.run_ps(self.script,['-Serve'],hello+denied+hello,EX030_PROBE_ONLY='1')
        self.assertEqual(result.returncode,0,result.stderr)
        ready,reply,blocked,replay=map(json.loads,result.stdout.splitlines())
        self.assertEqual(blocked,dict(ok=False,requestId=2,error='未核准 H2 动作'))
        self.assertEqual(replay,dict(ok=False,requestId=1,error='H2 帧重复、乱序或已封闭'))
        self.assertEqual(ready,{'ready':True})
        self.assertTrue(reply['ok'])
        caps=reply['capabilities']['supports']
        self.assertFalse(any(caps['actions'].values()))
        self.assertIs(caps['observation']['screenshot'],False)
        for extra in [dict(EX030_PROBE_ONLY='1',EX030_TARGET_PID='15'),dict(EX030_H2='unified')]:
            bad=self.run_ps(self.script,['-Serve'],hello,**extra)
            self.assertNotEqual(bad.returncode,0)
            self.assertNotIn(b'"ready":true',bad.stdout)
