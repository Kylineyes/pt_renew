"""只读复核离屏启动关板对照，不启动程序，不把修订或状态栏单独当作成功证据。"""
from copy import deepcopy
from pathlib import Path
import subprocess
import unittest

from guest_runtime import inventory
from h2_candidate import ROOT, WAVE, parse, pinned, read, require, sha
from h2_entry_check import compact

BASE=WAVE/'ex030-orca/pve/p2/transition/cli-close-order'
CASES=('queued','ready','installed','mapped','notify')
PINS={'v1':'d8834cc773287f4b676edf843c5c24168d6e5bf559e0a0b59ac7634b2e417a78',
      'v2':'f42de081e209d73f9b66a0cdea747f5692b8df6495ff7acad1185b9f001c7938',
      'v3':'856e93b926f4e906ebac3558bc21a191f661eb67136a7f2bfe375008bd44c78e',
      'v4':'62d533a4c9ba0910b2dc80ec9f3237e3b0190354aeb7c0c8c559b08e770feb51',
      'v5':'3d6158dd3e19fae103b10900ef91bd13b2b26e0d31b85cb3e6e32fc0754e4287',
      'v6':'7391f9de3654ca23fb37439916faca0b57ac6d1cf771fef10fee6bf3a37c6584',
      'v7':'46d9b12af6a89e9e11b569f79d3f7d077c7028a430c52ad9e3845801f769e0c0'}


def originals(version):
    folder=BASE/version
    files=inventory(folder)
    require(sha(compact(files))==PINS[version],'离屏原件集合变化')
    cases=CASES
    if version not in ('v1','v2'):
        cases+=('net-only',)
    if version in ('v6','v7'):
        cases+=('b-pending','b-first')
    archived={'v2':'cc0d088','v3':'92581ef','v4':'92581ef','v5':'92581ef','v6':'3e0340f','v7':'b181b6d'}.get(version)
    check_files(folder,archived)
    return {case:([parse(line) for line in read(folder/(case+'.jsonl')).splitlines()],
                  int(read(folder/(case+'.exit')))) for case in cases}


def check_files(folder,archived):
    version=folder.name
    for entry in parse(read(folder/'files.json')):
        path=Path(entry['Path'])
        expected=entry['Hash'].lower()
        if folder.parent==BASE and version in ('v3','v4') and path.suffix=='.cpp':
            pinned(BASE/(version+'.cpp'),expected)
        elif archived and path.parent==ROOT/'tools/ex030_provider':
            # 两份检查器源码已演进；从原提交复核 LF 原字节，不回写工作树。
            original=subprocess.check_output(['git','show',archived+':'+path.relative_to(ROOT).as_posix()],cwd=ROOT)
            require(sha(original)==expected,'旧版关板检查器源码不符')
        elif folder!=BASE/'v1' or path.parent==ROOT/'build/ex030-target':
            pinned(path,expected)


def observed(rows):
    # 标签只防跨用例拼接，不参与分类；不看线程池、watcher、进程内信号次数或 A 的隐藏修订。
    # 仅比较本试验已核菜单、空板和后继信息；不是正式外部通道的放行判据。
    require(len({r['mode'] for r in rows})==1 and [r['seq'] for r in rows]==list(range(1,len(rows)+1)),
            '跨用例或非连续记录')
    require(all(type(r.get(k)) is bool for r in rows for k in ('popup','hint','net','netPending','open','save','close')),
            '动作或显示状态类型错误')
    phases=[r['phase'] for r in rows]
    required=('expanded','before-c','after-c','settled','b-settled','verified')
    require([v for v in phases if v in required]==list(required),'缺项、重复或阶段错序')
    expanded,before,after,settled,b,final=[rows[phases.index(k)] for k in required]
    def flags(row):
        return [row[k] for k in ('open','save','close')]
    def pending(row):
        return row['popup'] is row['hint'] is True and flags(row)==[False,False,True] and row['source']==''
    def empty(row):
        return row['popup'] is row['net'] is False and row['source']=='' and flags(row)==[True,False,False]
    require(pending(expanded),'未观察到加载中展开')
    require(all(row['source']=='B.PCB' and row['net'] is False and flags(row)==[True]*3 and
                type(row['revision']) is int for row in (b,final)) and b['revision']==final['revision'],
            '后继状态或修订不稳定')
    if not pending(before):
        return '发出前已失去加载证据'
    if not empty(after) or not empty(settled) or settled['netPending'] is not False:
        return '没有空板后验'
    return '符合先作废的必要条件' if b['revision']==3 else '修订不符'


class Order(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.data=originals('v2')

    def test_initial_rejections(self):
        original=originals('v1')
        for case,(rows,code) in original.items():
            self.assertEqual(code,17 if case=='notify' else 26)
            self.assertNotIn('verified',[r['phase'] for r in rows])
            with self.assertRaises(ValueError):
                observed(rows)

    def test_internal_order(self):
        for case,(rows,code) in self.data.items():
            with self.subTest(case=case):
                self.assertEqual(code,0)
                self.assertEqual([r['seq'] for r in rows],list(range(1,len(rows)+1)))
                self.assertTrue(all(r['mode']==case for r in rows))
                stages={r['phase']:r for r in rows}
                self.assertEqual(len(stages),len(rows))
                self.assertEqual(rows[-1]['phase'],'verified')
                self.assertEqual(stages['initial']['revision'],1)
                events=['expanded','before-c','hiding','command','after-c','settled','b-settled','verified']
                self.assertEqual([r['phase'] for r in rows if r['phase'] in events],events)
                self.assertEqual([r['commands'] for r in rows],[int(r['seq']>=stages['command']['seq']) for r in rows])
                early=case in ('queued','ready')
                self.assertEqual(stages['after-c']['seq']<stages['watcher-finished']['seq'],early)
                self.assertEqual(stages['settled']['boards'],int(not early))
                self.assertEqual(stages['settled']['nets'],int(case in ('mapped','notify')))
                self.assertEqual(stages['settled']['watchers'],0)
                self.assertEqual(stages['settled']['source'],'A.PCB' if case=='notify' else '')
                self.assertEqual(rows[-1]['boards'],1+int(not early))
                self.assertEqual(rows[-1]['watchers'],0)
                self.assertEqual(rows[-1]['revision'],4 if case in ('installed','mapped') else 3)
                if not early:
                    p=stages['a-published']
                    self.assertEqual((p['source'],p['revision'],p['netPending']),('A.PCB',2,True))
                    self.assertEqual(p['seq']<stages['before-c']['seq'],case!='notify')
                if case=='ready':
                    self.assertLess(stages['worker-drained']['seq'],stages['expanded']['seq'])

    def test_hint_disappears_before_command(self):
        for case in ('queued','ready','notify'):
            states={r['phase']:r for r in self.data[case][0]}
            cleared=states['hint-cleared-while-disabled']
            self.assertLess(states['before-c']['seq'],cleared['seq'])
            self.assertLess(cleared['seq'],states['command']['seq'])
            self.assertFalse(cleared['open'] or cleared['save'] or cleared['hint'])
            self.assertEqual((cleared['boards'],cleared['watchers'],cleared['revision']),(0,1,1))

    def test_revision_collision(self):
        for case in ('queued','ready','notify'):
            rows=self.data[case][0]
            self.assertEqual(rows[-1]['revision'],3)
            self.assertEqual(observed(rows),'没有空板后验' if case=='notify' else '符合先作废的必要条件')
        for case in ('installed','mapped'):
            self.assertEqual(observed(self.data[case][0]),'发出前已失去加载证据')

    def test_missing_or_mixed(self):
        rows=self.data['ready'][0]
        for phase in ('expanded','before-c','after-c','settled','b-settled','verified'):
            with self.subTest(phase=phase),self.assertRaises(ValueError):
                observed([r for r in rows if r['phase']!=phase])
        for k in ('after-c','settled'):
            changed=deepcopy(rows)
            next(r for r in changed if r['phase']==k)['source']='A.PCB'
            self.assertEqual(observed(changed),'没有空板后验')
        late=deepcopy(rows)
        late[-2]['revision']=late[-1]['revision']=4
        self.assertEqual(observed(late),'修订不符')
        for flag in (None,0,1,'false'):
            with self.assertRaisesRegex(ValueError,'类型错误'):
                observed([dict(rows[0],hint=flag),*rows[1:]])
        for other in ('installed','notify'):
            with self.assertRaisesRegex(ValueError,'跨用例'):
                observed(rows[:-2]+self.data[other][0][-2:])
