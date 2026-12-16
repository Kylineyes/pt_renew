"""开发版工作线程事件和客户区截图的只读回放，不派发输入或执行放行。"""
from copy import deepcopy
import unittest
from unittest.mock import patch

from test_cli_priority_windows import BASE, ROOT, digest, events
from test_cli_library_dialog import inventory
import priority_windows as host
from h2_candidate import require

MATERIALS='362dfb9c1aa931c0d8d6385c864ec6c86744ea4bf78945ecf40e11956a2a7e06'
OFFLINE='v24/offline-gates'


def verify(mode,records,slot):
    kind,action=mode.split('-')
    copper,edit=kind=='copper',action=='delete'
    phases=[r for r in records if 'phase' in r]
    names=['request',kind+'-entered','gate-ready','waiting']
    if edit:
        names+=['document-published','published']
    callback=kind+('-discarded' if edit else '-accepted')
    names+=['diagnostic-release',kind+'-returned',callback,'settled','checked']
    require([r['phase'] for r in phases]==names, '工作线程未完成、重复或乱序')
    rows=dict(zip(names,phases))
    times=[r['tick'] for r in phases]
    require(times==sorted(set(times)) and rows['diagnostic-release']['tick']-rows['gate-ready']['tick']<4*host.HZ,
            '门内时间错误')
    gui,worker=rows['request']['tid'],rows[kind+'-entered']['tid']
    require(worker>0 and gui>0 and worker!=gui, '工作线程不独立')
    for r in phases:
        background=r['phase'] in (kind+'-entered','gate-ready',kind+'-returned')
        require(r['tid']==(worker if background else gui), '事件线程错误')
    require(rows['request']['value']==2 and rows[kind+'-returned']['value']==1
            and rows[callback]['value']==((6 if copper else 1) if edit else 0)
            and rows['checked']['value']==(4 if edit else 2),'请求、返回、回调或收尾修订不符')
    keys=[r for r in records if 'key' in r]
    require([(k['key'],k['modifiers']) for k in keys]==([(0x01000007,0),(ord('Z'),0x04000000)] if edit else [])
            and all(k['tid']==gui and k['active'] and not k['popup'] and k['focus']=='boardCanvas' for k in keys),
            '输入焦点或命令数量不符')
    waiting,end=rows['waiting'],rows['settled']
    require(waiting['analyzing'] is copper and waiting['open'] is copper
            and ('正在后台执行' in waiting['details'] if copper else '正在后台读取网表' in waiting['status']),
            '门内未观察到原请求')
    require(end['open'] and not end['analyzing'], '回调后未恢复')
    for r in [waiting,end]+([rows['published']] if edit else []):
        final=r is end
        changed=edit and r is not waiting
        accepted=final and not edit
        source='B' if accepted and not copper else 'A'
        name=source+'.NET'
        require(r['hwnd']==waiting['hwnd'] and r['boards']==0 and r['resolved']==2
                and r['path']==(slot/name).as_posix() and r['hash']==host.WORKER_PINS[name]
                and r['net'].startswith('SOURCE_'+source) and 'SOURCE_'+source in r['details'], '网表归属错误')
        require(r['revision']==2+int(changed) and r['tracks']==1-int(changed) and r['commands']==int(changed)
                and r['dirty'] is changed and r['undo'] is changed and not r['redo']
                and host.WORKER_PINS['ONE.PCB'] in r['file'], '板图历史错误')
        require(r['netSignals']==int(accepted and not copper) and r['copperSignals']==int(accepted and copper)
                and r['coverage'] is (accepted and copper) and r['issues']==int(accepted and copper)
                and ('当前工作文档修订：2' in r['details'])==(accepted and copper), '信号、报告或覆盖错误')
    if edit:
        require(waiting['tick']<keys[0]['tick']<rows['document-published']['tick']
                and end['tick']<keys[1]['tick']<rows['checked']['tick'], '删除不在门内或撤销过早')
        mid=rows['published']
        require(rows['document-published']['value']==3 and mid['open'] is copper and mid['analyzing'] is copper
                and mid['focus']=='netlistSearch' and mid['query']=='SOURCE_A'
                and all(mid[k]==end[k] for k in ('query','status','details','focus','file')),
                '删除时工作线程未等待或旧回调改变当前筛选、详情、焦点或文档')


class WorkerIsolation(unittest.TestCase):
    def test_reject_mixed_cases_before_consumption(self):
        # 纯内存许可夹具，任何失败都不得查询用户输入或写消费记录。
        with patch.object(host,'check_machine'), patch.object(host,'active') as active, \
                patch.object(host,'claim') as claim, patch.object(host.time,'time_ns',return_value=2), \
                patch.dict(host.os.environ,PI_PROVIDER='cyxbmw',PI_MODEL='gpt-6.2-sol',
                           PI_REASONING_LEVEL='high',PI_SESSION_ID='test-only'):
            for worker,cases in [(False,['net-control']), (True,['placement']),
                                 (True,['placement','net-delete']), (True,['net-control','net-control']),
                                 (True,['copper-delete','net-delete']), (True,['session-clean'])]:
                raw=host.compact(dict(task='priority-one',batch='windows-test',operator='test-only',issued=1,
                                      coordinator='other',until=3,materials=MATERIALS,cases=cases))
                with self.subTest(worker=worker,cases=cases),patch.object(host,'read',return_value=raw), \
                        self.assertRaisesRegex(ValueError,'操作者、许可或期限不符'):
                    host.approve(BASE,'windows-test',host.sha(raw),MATERIALS,worker)
            active.assert_not_called()
            claim.assert_not_called()


@unittest.skipUnless((BASE/OFFLINE).is_dir(),'仅在保留原件的本机回放')
class WorkerWindow(unittest.TestCase):
    def check_batch(self,batch,live):
        exe=ROOT/'build/priority-one/v24/priority.exe'
        self.assertEqual(digest(exe),'9e7e20e457f4bab7514a956af84f49f41639050541b1295a1ec8c7e9375197d5')
        owner=previous=None
        for mode in host.WORKER_CASES:
            with self.subTest(mode=mode):
                slot=BASE/batch/mode
                host.audit(slot,mode,exe,MATERIALS,live)
                created=host.load(slot/'target-created.json')
                if owner is not None:
                    self.assertEqual(created['owner'],owner)
                owner=created['owner']
                self.assertLess(previous or 0,created['start'])
                previous=host.load(slot/'target-exit.json')['end']
                verify(mode,events(batch+'/'+mode),slot)

    def test_offline(self):
        self.assertEqual(inventory(OFFLINE),'1918bfb950d19e996ed4c6640e886c46fd256d4bcbb90e3b9c92b69e064bc845')
        self.check_batch(OFFLINE,False)

    def test_windows(self):
        batch='v24/windows-gates'
        base=BASE/batch
        self.assertEqual(inventory(batch),'9f10ffe4ac582f46434f123aaea911db9aae0b62afaa43629d8a4e8a859a09f5')
        permit=host.load(base/'permit.json')
        consumed=host.load(base/'consumed.json')
        self.assertEqual(permit['operator'],'01a27d2f-33f5-725b-ab59-ef7c4cd33792')
        self.assertEqual(permit['coordinator'],'01a27b48-773c-7673-ae9d-8f79067e6016')
        self.assertEqual(permit['materials'],MATERIALS)
        self.assertEqual(permit['cases'],list(host.WORKER_CASES))
        self.assertEqual(consumed['pin'],digest(base/'permit.json'))
        self.assertTrue(permit['issued']<=consumed['at']<permit['until']<=permit['issued']+120_000_000_000)
        for mode in host.WORKER_CASES:
            self.assertEqual(host.load(base/mode/'request.json')['stamp'],consumed['stamp'])
            expected={'waiting','settled'}
            if mode.endswith('-delete'):
                expected.add('published')
            self.assertEqual({p.stem for p in (base/mode).glob('*.png')},expected)
        self.check_batch(batch,True)

    def test_rejected(self):
        for kind in ('net','copper'):
            mode=kind+'-delete'
            original=events(OFFLINE+'/'+mode)
            for stage,key,value in [('diagnostic-release','phase','cancel'), ('published','tick',0),
                                    ('gate-ready','tid',0), (kind+'-returned','value',0),
                                    (kind+'-discarded','value',0), ('settled','query',''),
                                    ('settled','issues',1), ('settled','net','SOURCE_B')]:
                bad=deepcopy(original)
                next(r for r in bad if r.get('phase')==stage)[key]=value
                with self.subTest(mode=mode,key=key),self.assertRaises(ValueError):
                    verify(mode,bad,BASE/OFFLINE/mode)
