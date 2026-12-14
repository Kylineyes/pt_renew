"""只读构建的非现场回归，不启动 GUI、运行时、命令行客户端或提供方。"""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

from build import BASE, HERE, replace_once
from read_build import BATCH, READ, ROOT, inputs, read_script
from verify import PHASES, check_tree, load_samples, run as run_script
from read_main import PIN, load_checks, run
from pve_probe import cli_cache
from read_route import stage, trace, verify_build


class ReadTests(unittest.TestCase):
    def test_artifacts(self):
        data = verify_build(PIN)
        self.assertEqual(len(data['slot']),301)
        self.assertIn(str(BATCH),(READ/'runtime.ps1').read_text('utf-8-sig'))
        changes = inputs(data['clock'],data['script'])
        self.assertEqual(len(changes),6)
        entry = changes['src/main/orcad/host-runtime/pipe-entry.ts']
        self.assertLess(entry.index('createOrcadProfileStateStartup(profile)'),entry.index('initCohortClassifier(store)'))
        self.assertLess(entry.index('initCohortClassifier(store)'),entry.index('await rpc.start()'))
        self.assertIn('enableWebSocket:false',entry)
        side = changes['src/main/computer/sidecar-transport/sidecar-client.ts']
        self.assertIn("receipt === 'provider-closed\\n'",side)
        self.assertNotIn('EX030_PROBE_ONLY',side)
        admission = changes['src/main/runtime/rpc/server/runtime-rpc-request-admission.ts']
        self.assertIn('EX030_PROBE_ONLY',admission)
        self.assertNotIn('computer.click',admission)
        self.assertIn('computer.getAppState',admission)
        self.assertIn("request.method === 'worktree.list'",admission)
        self.assertIn("request.method === 'folderWorkspace.list'",admission)
        self.assertIn('rows.length !== 0',admission)
        self.assertIn("callerScope.kind !== 'owner'",admission)
        self.assertNotIn('projectGroup.list',admission)
        self.assertNotIn('repo.list',admission)
        self.assertTrue(all(load_checks()[0].preflight().values()))

    def test_chrome(self):
        samples = load_samples()
        with tempfile.TemporaryDirectory(dir=BASE) as tmp:
            root = Path(tmp)
            (root/'runtime.ps1').write_bytes(read_script())
            folder = root/'offline'
            folder.mkdir()
            replay = (HERE/'replay.ps1').read_text('utf8')
            replay = replace_once(replay,'function Assert-Synthetic {',
                                  (HERE/'test-chrome.ps1').read_text('utf8')+'function Assert-Synthetic {')
            replay = replace_once(replay,'    $d[30019] = $false', '''    if ($d[30011] -cnotin @('TitleBar','SystemMenuBar','Item 1','Close','Minimize','Maximize')) {
        $d[30019] = $false
    }''')
            replay = replace_once(replay,'    $d[30048] = $true','    if ($d[30033]) { $d[30048] = $true }')
            replay = replace_once(replay,'    $result = Render-OrcaTree',
                                  '    $stack[0].CheckChrome()\n    $result = Render-OrcaTree')
            replay = replace_once(replay,'    Write-OrcaJson ([pscustomobject]@{ phase=$phase; tree=$result })', '''
    $fast = $stack[0].Render($frame.x,$frame.y)
    Write-OrcaJson ([pscustomobject]@{ phase=$phase; tree=$result; fast=$fast })''')
            script = folder/'replay.ps1'
            script.write_bytes(replay.encode('utf-8-sig'))
            records = run_script(folder,script)
            for phase,record in zip(PHASES,records,strict=True):
                check_tree(record,phase,samples)
                self.assertEqual(record['fast'],record['tree'],phase)

    def test_fixture_events(self):
        # 用独立进程绑定匿名作业，以免测试运行器本身或其它用例成为其成员。
        code = """
from read_main import *
from tempfile import TemporaryDirectory
_,prepare,*_ = load_checks()
with TemporaryDirectory(dir=ROOT) as tmp, ExitStack() as stack:
    job = bind_job()
    events = JobEvents(stack,job)
    prepare(Path(tmp)/'fixture','offscreen')
    events.drain()
    counts = (w.DWORD*12)()
    need(events.api.QueryInformationJobObject(events.job,1,counts,ct.sizeof(counts),None),'无法取得作业统计')
    starts = [pid for code,pid,_ in events.events if code==6 and pid!=os.getpid()]
    ends = [pid for code,pid,_ in events.events if code==7]
    need(counts[10:]==[1,0] and counts[9]-1==len(starts)>0 and sorted(starts)==sorted(ends),
         '夹具准备阶段事件差额')
"""
        subprocess.run([sys.executable,'-B','-c',code],cwd=Path(__file__).resolve().parent,
                       timeout=30,check=True,creationflags=subprocess.CREATE_NO_WINDOW)

    def test_cache_scope(self):
        with tempfile.TemporaryDirectory(dir=ROOT) as tmp:
            root = Path(tmp)
            (root/'cache').mkdir()
            for inherited in ('NODE_OPTIONS','node_compile_cache'):
                with self.assertRaisesRegex(ValueError,'继承'):
                    cli_cache(root,{inherited:'extra'})
            parent = {'EX030_READ':'1'}
            child = cli_cache(root,parent)
            self.assertNotIn('NODE_COMPILE_CACHE',parent)
            self.assertEqual(Path(child['NODE_COMPILE_CACHE']),root/'cache/cli-compile')
            with self.assertRaisesRegex(ValueError,'非新建'):
                cli_cache(root,parent)

    def test_wrong_approval(self):
        with self.assertRaisesRegex(ValueError,'未核准'):
            verify_build('0'*64)
        with self.assertRaisesRegex(ValueError,'非全新'):
            stage(READ,{},None)
        with patch.dict('os.environ',{'PI_MODEL':'unapproved'}), self.assertRaisesRegex(ValueError,'操作者'):
            run(PIN)

    def test_frames(self):
        with tempfile.TemporaryDirectory(dir=ROOT) as temp:
            root = Path(temp)
            folder = root/'trace'
            folder.mkdir()
            record = dict(server=5,identities={'provider':{'pid':7},'sidecar':{'pid':6}})
            cli = {'id':'id-1'}
            rpc = dict(runtimePid=5,cliId='id-1',method='computer.getAppState',runtime_received=20)
            sent = dict(providerPid=7,sidecarPid=6,provider_sent=35)
            recv = dict(providerPid=7,sidecarPid=6,provider_received=55)
            def check(a=rpc,b=sent,c=recv,req=1,ok=True):
                for name,row in [('rpc',a),('sent',b),('received',c)]:
                    (folder/f'{name}-2.json').write_text(json.dumps(row))
                (folder/'request-2.raw').write_text(json.dumps(dict(requestId=1)))
                (folder/'response-2.raw').write_text(json.dumps(dict(requestId=req,ok=ok)))
                return trace(root,2,record,cli,'computer.getAppState',10,60)
            self.assertEqual(list(check()[0].values()),[20,35,55])
            for change in [dict(a=rpc|dict(cliId='old')),dict(a=rpc|dict(runtimePid=99)),
                           dict(a=rpc|dict(method='computer.capabilities')),dict(b=sent|dict(providerPid=9)),
                           dict(c=recv|dict(sidecarPid=9)),dict(c=recv|dict(provider_received=61)),
                           dict(b=sent|dict(provider_sent=18)),dict(req=0),dict(ok=False)]:
                with self.subTest(change=change), self.assertRaises(ValueError):
                    check(**change)


if __name__=='__main__':
    unittest.main()
