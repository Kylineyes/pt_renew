"""双放弃框的离线协议与拒绝反例；不打开窗口，不向产品派发。"""
from copy import deepcopy
import json
import os
from pathlib import Path
import subprocess as sp
import tempfile
import unittest
from unittest.mock import patch

from discard_build import discard_script
from discard_sample import FOLDER
from p2_discard import BUTTON,PROMPT,check_link,check_view
from p2_live import caps,phases
from p2_plan import BASE,HERE,VALUES,load_checks
from p2_port import following,arguments,grant
from read_build import NODE_REL
from verify import run


class Discard(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.audit = load_checks()[0]

    def test_witness_sample(self):
        slot = FOLDER/'sample-witness'
        report = self.audit.read(slot/'audit.json')
        self.assertTrue(report['passed'])
        view = self.audit.read(slot/'reader.raw')
        def check():
            check_view(self.audit,view,report['target'],report['window']['hwnd'],'business')
        check()
        rows = view['rows']
        for obj,fields in [(view,dict(start=rows[8]['30000'])),(view,dict(rows=rows[:-1])),
                           (rows[5],{'30003':50020}),(rows[6],{'30005':'旧警告'}),
                           (rows[8],{'30010':False}),(rows[9],{'30005':'放弃更改'}),
                           (rows[8],{'30000':rows[9]['30000']}),(rows[0],{'30020':999})]:
            with patch.dict(obj,fields),self.assertRaises(ValueError):
                check()

    def test_order(self):
        seq = phases('discard')
        self.assertEqual(seq,[('discard-original','business',2),('discard-exit','exit',4)])
        self.assertEqual([following('discard',a) for a,_,_ in seq],['retained','closed'])
        for a,_,_ in seq:
            self.assertEqual(json.loads(arguments(a,77,88,(9,100)))[-6:],
                             ['--element-index','9','--mouse-button','left','--click-count','1'])
            self.assertEqual(grant(a,'fresh',dict(pid=77,birth=21),88,(9,100),22,23,24),
                             (a+':fresh:77:21:88:9:100:22:23:24').encode())
            with self.assertRaises(ValueError):
                arguments(a,77,88,(0,100))

    def test_links(self):
        qt = dict(phase='retained',main='1',firstOther='2',other='2',pid=3,thread=4,tracks=[],revision=3,gone=True,qpc=10)
        a = dict(qt=qt,stamp=1)
        b = dict(qt=dict(qt,phase='exit',other='5',qpc=11),stamp=1)
        check_link(a,b)
        for obj,key,value in [(a,'stamp',2),(qt,'gone',False),(qt,'other','5'),(qt,'qpc',12),
                              (qt,'phase','closed'),(qt,'pid',4),(qt,'thread',3),(qt,'revision',4),(qt,'main','7')]:
            with patch.dict(obj,{key:value}),self.assertRaises(ValueError):
                check_link(a,b)

    def test_host_comparison(self):
        from p2_plan import ROOT,DISCARD
        from discard_sample import reader_args
        from p2_discard import discard_binding
        read = self.audit.read
        slot = BASE/'ex030-d7760dee106640be93540857325fec98'
        trace = ROOT/slot.name/'trace'
        self.assertFalse(read(slot/'route.json')['passed'])
        self.assertFalse((trace/'request-3.raw').exists())
        with self.assertRaisesRegex(ValueError,'矩形不符'):
            discard_binding(self.audit,read(slot/'business.json')['before'],read(slot/'route.json')['target'],
                            slot/'A.PCB',read(slot/'business.reader.raw'),read(trace/'request-2.raw'),
                            read(trace/'response-2.raw'),read(slot/'business.cli.raw'),2)
        sample = FOLDER/'sample-host'
        a,b = (read(sample/f'{k}.raw') for k in ('reader','shell'))
        self.assertEqual(a['start'],b['start'])
        self.assertEqual([i for i,(x,y) in enumerate(zip(a['rows'],b['rows'],strict=True)) if x!=y],[1,2,3])
        for phase in ('business','exit'):
            from read_main import preload
            args = reader_args(DISCARD/'keys-read.exe',phase)
            with sp.Popen(args,stdin=sp.PIPE,stdout=sp.PIPE,stderr=sp.PIPE,bufsize=0,
                          creationflags=sp.CREATE_NO_WINDOW) as p:
                self.assertIn(b'query=false',preload(p,phase))
                actual = load_checks()[-1].inspect(p)['image']
                self.assertEqual(p.communicate(timeout=6),(b'',b''))
                self.assertEqual(p.returncode,24)
                self.assertEqual(actual,str(args[0]))

    def test_holder_identity(self):
        from discard_outer import command,verify_outer
        from discard_sample import holder_image
        api = load_checks()[-1]
        exe = command('offline','offline')[0]
        with sp.Popen([exe,'-B','-c','import sys;sys.stdin.buffer.read()'],stdin=sp.PIPE,
                      creationflags=sp.CREATE_NO_WINDOW) as proc:
            try:
                ident = api.inspect(proc)
            finally:
                proc.stdin.close()
                self.assertEqual(proc.wait(5),0)
        self.assertEqual(ident['image'],str(holder_image()))
        old = 'ex030-0c0167f4e2194a76be83df2ebf03ea24'
        report = self.audit.read(BASE/old/'route.json')
        self.assertEqual(report['target_wait'],0)
        self.assertEqual(self.audit.read(BASE/(old+'.wait.json'))['holder_wait'],0)
        with self.assertRaises(ValueError):
            verify_outer(self.audit,old,report['plan_hash'],report)

    def test_frame(self):
        script = """
const assert = require('node:assert/strict')
const ts = require('node:module').stripTypeScriptTypes(require('node:fs').readFileSync(process.argv[1],'utf8'))
const frame = new Function(ts+';return discardFrame')()
for(const n of [3,5]) {
  const element = {name:'放弃更改',automationId:process.argv[2],className:'QPushButton',isDisabled:false,
                   index:8,runtimeId:[42,n],actions:['Invoke']}
  const read = {requestId:n-1,windowId:100+n,app:'pid:9',tool:'get_app_state',noScreenshot:true,restoreWindow:false}
  const guard = {hwnd:read.windowId,target:'9',phase:n===3?'business':'exit'}
  assert(frame(read,guard,n-1))
  const op = {...read,requestId:n,tool:'click',element,click_count:1,mouse_button:'left',windowBounds:null}
  assert(!frame(op,guard,n))
  guard.phase = n===3?'discard-original':'discard-exit';guard.element = element
  assert(frame(op,guard,n))
  for(const change of [{windowId:42},{restoreWindow:true},{x:1},{key:'enter'},{click_count:2},
     {element:{...element,name:'取消'}},{element:{...element,runtimeId:[42,0]}},{requestId:8-n}])
    assert(!frame({...op,...change},guard,n))
  for(const k of ['EX030_CHAIN','EX030_SELECT','EX030_COMMIT','EX030_PROBE_ONLY','EX030_KEYS']) {
    process.env[k]='1';assert(!frame(op,guard,n));delete process.env[k]
  }
}
"""
        sp.run([VALUES/NODE_REL,'-e',script,HERE/'discard-frame.ts',BUTTON],timeout=10,check=True,
               creationflags=sp.CREATE_NO_WINDOW,stdin=sp.DEVNULL,
               env=dict(SystemRoot=os.environ['SystemRoot'],EX030_DISCARD='two-dialogs'))

    def test_root_rejection(self):
        from p2_plan import ROOT
        slot = BASE/'ex030-8154f7923d3442bd9edddc58a3c896cc'
        trace = ROOT/slot.name/'trace'
        report = self.audit.read(slot/'route.json')
        self.assertFalse(report['passed'])
        self.assertEqual(report['remaining'],0)
        self.assertEqual(self.audit.read(trace/'response-2.raw')['error'],'不是校准窗口')
        self.assertFalse((trace/'request-3.raw').exists())
        self.assertFalse((slot/'business.action.args').exists())
        code = discard_script().decode('utf-8-sig')
        self.assertIn("$path -cne 'QApplication.discardChangesDialog' -or $root.Current.ClassName -cne 'QMessageBox'",code)
        self.assertNotIn('QApplication.moveTrackDialog',code)
        self.assertNotIn('QApplication.mainWindow',code)

    def test_live_signals(self):
        from p2_plan import ROOT
        from p2_discard import check_log,check_step,check_guard
        slot = BASE/'ex030-5777ed996c484da2bc34d61ffb4ccd9a'
        folder = ROOT/slot.name/'trace'
        records = self.audit.marks((slot/'qt.jsonl').read_bytes())
        check_log(self.audit,records,slot,folder)
        target = self.audit.read(slot/'route.json')['target']
        for _,phase,_ in phases('discard'):
            item = self.audit.read(slot/(phase+'.json'))
            for key in ('pressed','released','clicked','finished','destroyed'):
                pos = next(i for i,r in enumerate(records) if r['event']==key and r['phase']==phase)
                with self.assertRaises(ValueError):
                    check_step(self.audit,records[:pos]+records[pos+1:],item,folder)
            for change in (dict(focus='discard'),dict(default='discard'),dict(undo=False),dict(tracks=[]),
                           dict(innerResult=True),dict(sameOriginal=False),dict(sameWorking=False),dict(lifetime=3)):
                with patch.dict(item['before']['qt'],change),self.assertRaises(ValueError):
                    check_guard(self.audit,phase,item['before'],target)
            with patch.dict(item['post'],dialog_exists=True),self.assertRaises(ValueError):
                check_step(self.audit,records,item,folder)

    def test_live_frame(self):
        from p2_plan import ROOT
        from p2_discard import check_frame
        slot = BASE/'ex030-5777ed996c484da2bc34d61ffb4ccd9a'
        folder = ROOT/slot.name/'trace'
        read = self.audit.read
        for _,phase,n in phases('discard'):
            snap = read(folder/f'response-{n}.raw')['snapshot']
            req = read(folder/f'request-{n+1}.raw')
            res = read(folder/f'response-{n+1}.raw')
            cli = read(slot/(phase+'.action.raw'))
            item = read(slot/(phase+'.json'))
            def check():
                check_frame(self.audit,snap,req,res,cli,cli['_meta']['runtimeId'],n+1,folder,item['issued'])
            check()
            for obj,change in [(req,dict(element=next(e for e in snap['elements'] if e['name']=='取消'))),
                               (req,dict(requestId=7-n)),(res['snapshot'],dict(snapshotId=snap['snapshotId'])),
                               (res['snapshot'],dict(windowId=int(item['before']['qt']['main']))),
                               (cli['result']['action'],dict(targetWindowId=1))]:
                with patch.dict(obj,change),self.assertRaises(ValueError):
                    check()

    def test_two_waits(self):
        from discard_outer import verify_outer
        name = 'ex030-5777ed996c484da2bc34d61ffb4ccd9a'
        sha = 'bbb202ea2ad09906c5fc51b722cca94325184e53d848e8125066ccdcd104c1b3'
        report = self.audit.read(BASE/name/'route.json')
        verify_outer(self.audit,name,sha,report)
        for obj,bad in [(report,dict(target_wait=1)),(report,dict(outer_pid=2)),(report['holder'],dict(birth=1)),
                        (report,dict(target_wait_ns=1)),(report,dict(job_owner=3))]:
            with patch.dict(obj,bad),self.assertRaises(ValueError):
                verify_outer(self.audit,name,sha,report)

    def test_provider(self):
        script = r'''$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'runtime.ps1') -Serve
$env:EX030_TARGET_PID='12'
$s = Get-Content (Join-Path $PSScriptRoot 'sample.json') -Raw -Encoding UTF8 | ConvertFrom-Json
$hello = Invoke-OrcaOperation ([pscustomobject]@{requestId=1;tool='handshake'})
foreach ($id in @(3,2,1)) {
    $denied=$false
    try { $null=Invoke-OrcaOperation ([pscustomobject]@{requestId=$id;tool='handshake'}) } catch { $denied=$true }
    if (!$denied -or $script:discardFrame -ne -1) { throw '越序后未封闭' }
}
foreach ($n in @(3,5)) {
    $op = [pscustomobject]@{app='pid:12';tool='click';requestId=$n;windowId=13;windowBounds=$null;
        noScreenshot=$true;restoreWindow=$false;click_count=1;mouse_button='left';element=$s.elements[0]}
    $cancel=Assert-DiscardRequest $op $s $n
    if ($cancel.name -cne '取消') { throw '缺取消' }
    foreach ($key in @('element','requestId','click_count','windowId','restoreWindow','extra')) {
        $bad=$op.PSObject.Copy()
        if ($key -eq 'element') { $bad.element = $s.elements[1] }
        elseif ($key -eq 'extra') { $bad | Add-Member x 1 }
        else { $bad.$key = $null }
        $denied=$false
        try { $null = Assert-DiscardRequest $bad $s $n } catch { $denied=$true }
        if (!$denied) { throw '应拒绝错误放弃请求' }
    }
}
Write-OrcaJson ([pscustomobject]@{ok=$true;requestId=1;capabilities=$hello.capabilities})
'''
        buttons = [dict(automationId=BUTTON,name=n,isDisabled=False,className='QPushButton',actions=['Invoke'],runtimeId=[42,i])
                   for i,n in enumerate(('放弃更改','取消'))]
        sample = dict(app=dict(pid=12),windowId=13,windowTitle=PROMPT,elements=buttons,
                      truncation=dict(truncated=False,maxDepthReached=False))
        with tempfile.TemporaryDirectory(dir=BASE) as tmp,patch.dict(os.environ,EX030_DISCARD='two-dialogs'):
            p = Path(tmp)
            (p/'runtime.ps1').write_bytes(discard_script())
            (p/'check.ps1').write_bytes(script.encode('utf-8-sig'))
            (p/'sample.json').write_bytes(json.dumps(sample).encode())
            native, = run(p,p/'check.ps1')
            cli = dict(ok=True,_meta=dict(runtimeId='test'),result=deepcopy(native['capabilities']))
            cli['result']['supports']['observation']['treeDiff'] = True
            caps(self.audit,'discard',cli,native,'test')
            with self.assertRaises(ValueError):
                caps(self.audit,'chain',cli,native,'test')


if __name__=='__main__':
    unittest.main()
