"""只回放离屏主窗的 Qt 无障碍投影；不是 Windows UIA 或 CLI 放行工具。"""
from copy import deepcopy
import unittest

from h2_candidate import require
from test_cli_close_order import originals


ROLES={'mainWindow':9,'status':23,'fileInfoText':42,'file.open':12,'file.save_as':12,'file.close':12,
       'netlistOpen':43,'netlistClear':43,'netlistSource':46,'netlistStatus':41}
MENU={'file.open':'打开板图工作副本(L)','file.save_as':'另存为新 PCB（保留原件）(A)','file.close':'关闭板图(C)'}
LOADING='正在后台读取板图，当前工作副本仍保留；关闭板图可放弃本次载入。'
B_HASH='3677539b31be80cde5f84c7a027909f4b73fcc32494b72c71686949e4ffd9ff2'


def projection(rows):
    # 不用测试模式、内部文档或信号次数推断对外状态。
    result={}
    identity=None
    for row in rows:
        if 'tree' not in row:
            continue
        phase=row['phase']
        tree=row['tree']
        require(row['popup'] is True and phase not in result and tree,'没有唯一的展开样本')
        current=(tree['pid'],tree['root'])
        require(all(type(n) is int and n>0 for n in current) and identity in (None,current),'主窗或进程变化')
        identity=current
        fields=tree['fields']
        require(fields.keys()==ROLES.keys(),'投影字段缺失')
        for key,role in ROLES.items():
            node=fields[key]
            require(node['role']==role and type(node['enabled']) is bool and type(node['visible']) is bool,
                    '字段角色或类型错误')
            if not key.startswith('netlist'):
                require(node['visible'],'主窗证据不可见')
            if key in MENU:
                require(node['name']==MENU[key],'菜单项不符')
        result[phase]=fields
    required=['expanded','before-c','post-close','pre-b','post-b']
    require([p for p in result if p in required]==required,'关键阶段缺失或乱序')
    return result


def no_net(fields):
    return (all(fields[k]['visible'] for k in ROLES if k.startswith('netlist'))
            and fields['netlistOpen']['enabled'] and not fields['netlistClear']['enabled']
            and fields['netlistSource']['value']=='尚无网络来源'
            and fields['netlistStatus']['name']=='尚无网表。可打开外部 NET；载入含 NETDEF 的板图后自动查看内嵌网络。')


def menu(fields):
    return tuple(fields[k]['enabled'] for k in MENU)


def empty_board(fields):
    return (fields['fileInfoText']['text'].startswith('尚未打开文件。\n')
            and fields['mainWindow']['name']=='PT Renew · 工作副本编辑 · 另存为新文件')


def necessary(rows):
    fields=projection(rows)
    for phase in ('expanded','before-c'):
        view=fields[phase]
        require(view['status']['name']==LOADING and empty_board(view) and menu(view)==(False,False,True),
                '加载证据丢失')
    for phase in ('post-close','pre-b'):
        view=fields[phase]
        require(empty_board(view) and not view['status']['name'] and menu(view)==(True,False,False),'未见空板')
    require(no_net(fields['pre-b']),'网表非空或未知')
    view=fields['post-b']
    require(menu(view)==(True,True,True) and no_net(view)
            and view['mainWindow']['name']=='B.PCB · 工作副本 · 可另存为 · PT Renew','后继板图不符')
    text=view['fileInfoText']['text']
    require(text.startswith('当前工作副本：未修改或与最近另存为一致\n工作修订：3\n当前图元：2；走线：2\n')
            and text.count('工作修订：')==text.count('\n文件：')==1 and '最近另存为：' not in text
            and '/B.PCB\n格式：PCB FILE 4\n原输入大小：62 字节\n原输入 SHA-256：\n'+B_HASH+'\n' in text,
            '后继修订或内容不符')


class AccessibleOrder(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.batch=originals('v6')

    def test_traversal_failures(self):
        for version,expected in [('v3',0),('v4',37)]:
            for rows,code in originals(version).values():
                self.assertEqual(code,expected)
                with self.assertRaisesRegex(ValueError,'展开样本'):
                    necessary(rows)

    def test_observed_boundary(self):
        errors={'installed':'加载证据丢失','mapped':'加载证据丢失','notify':'未见空板','net-only':'网表非空'}
        for batch in (originals('v5'),self.batch,originals('v7')):
            for case,(rows,code) in batch.items():
                with self.subTest(case=case):
                    self.assertEqual((code,rows[-1]['phase']),(0,'verified'))
                    if case in errors:
                        with self.assertRaisesRegex(ValueError,errors[case]):
                            necessary(rows)
                    else:
                        necessary(rows)

    def test_menu_does_not_prove_net_empty(self):
        empty=projection(self.batch['queued'][0])
        residual=projection(self.batch['net-only'][0])
        self.assertFalse(no_net(empty['post-close']))  # 网表页未选中
        self.assertTrue(no_net(empty['pre-b']))
        for k in ROLES:
            if not k.startswith('netlist'):
                self.assertEqual(residual['pre-b'][k],empty['pre-b'][k])
        self.assertIn('/A.NET\n',residual['pre-b']['netlistStatus']['name'])
        self.assertFalse(no_net(residual['pre-b']))
        self.assertTrue(no_net(residual['post-b']))

    def test_same_fields_before_recovery(self):
        rows=self.batch['queued'][0]
        views=projection(rows)
        self.assertEqual(views['still-queued'],views['post-close'])
        self.assertEqual([r['watchers'] for r in rows if r['phase'] in ('still-queued','post-close')],[1,0])

    def test_delivery_order(self):
        for case in ('b-pending','b-first'):
            rows=self.batch[case][0]
            phases=[r['phase'] for r in rows]
            views=projection(rows)
            first_b=case=='b-first'
            self.assertEqual(phases.index('first-result')<phases.index('watcher-finished'),first_b)
            self.assertEqual(views['first-result'],views['post-b' if first_b else 'both-ready'])
            self.assertEqual(views['both-ready']['status']['name'],LOADING)
            self.assertEqual(menu(views['both-ready']),(False,False,True))
            self.assertEqual([r['watchers'] for r in rows if 'tree' in r],[1,1,1,1,2,2,0])
            self.assertEqual([rows[-1][k] for k in ('boards','nets','revision','commands')],[1,0,3,1])

    def test_reject_partial_or_changed_tree(self):
        data=self.batch['ready'][0]
        for key in ROLES:
            for change in ('absent','invisible','wrong-type'):
                rows=deepcopy(data)
                fields=next(r['tree']['fields'] for r in rows if r['phase']=='pre-b')
                if change=='absent':
                    del fields[key]
                elif change=='invisible':
                    fields[key]['visible']=False
                else:
                    fields[key]['enabled']=int(fields[key]['enabled'])
                with self.subTest(key=key,change=change),self.assertRaises(ValueError):
                    necessary(rows)
        for key in ('pid','root'):
            rows=deepcopy(data)
            next(r['tree'] for r in rows if r['phase']=='pre-b')[key]+=1
            with self.assertRaisesRegex(ValueError,'进程变化'):
                necessary(rows)

    def test_b_cannot_replace_empty_sample(self):
        rows=self.batch['queued'][0]
        for phase in ('pre-b','post-close','before-c'):
            with self.assertRaisesRegex(ValueError,'关键阶段'):
                necessary([r for r in rows if r['phase']!=phase])
        for token in ('工作修订：3',B_HASH):
            changed=deepcopy(rows)
            info=next(r['tree']['fields']['fileInfoText'] for r in changed if r['phase']=='post-b')
            info['text']=info['text'].replace(token,'未知')
            with self.assertRaisesRegex(ValueError,'后继修订'):
                necessary(changed)
