"""只读回放开发版 Qt 与独立冷读端；与客户端的精确字段相比较，不授权输入。"""
from copy import deepcopy
from types import SimpleNamespace
from unittest.mock import patch
import unittest

from test_cli_priority_windows import BASE, ROOT, digest, phases
from test_cli_library_dialog import inventory
import priority_windows as host
from priority_uia import audit_reader
from priority_uia_fields import field_conflicts, modal_focus, BUTTON
from h2_candidate import require
from async_product_client.commands import COMMANDS
from async_product_client.native import ReadOnlyUia
from async_product_client.core import Context
from async_product_client.product import QT_CLASS


def projection(data):
    rounds=data['rounds']
    require(len(rounds)==2 and rounds[0]==rounds[1], '双轮窗口投影漂移')
    view=rounds[0]
    require(view['focus'] and view['focus']==view['after'], '焦点 RuntimeId 缺失或漂移')
    windows=view['windows']
    require(len(windows)==len(data['native']['windows']), '窗口数量不同')
    for native,tree in zip(data['native']['windows'],windows):
        root=tree['nodes'][0]
        require(root['depth']==0 and root['hwnd']==tree['hwnd']==native['hwnd']
                and root['name']==native['name'] and root['enabled'] is native['enabled'], '根与原生窗口不符')
    matches=[n for n in windows[-1]['nodes'] if n['runtime']==view['focus']]
    require(len(matches)==1 and matches[0]['focus'] is True and matches[0]['enabled'] is True
            and matches[0]['offscreen'] is False,'实际焦点未在目标树唯一匹配')
    return windows,matches[0]


def common(test,version,folder,cases,materials,pin, *, operator='01a27d2f-33f5-725b-ab59-ef7c4cd33792',
           coordinator='01a27b48-773c-7673-ae9d-8f79067e6016'):
    base=BASE/folder
    test.assertEqual(inventory(folder),pin)
    permit=host.load(base/'permit.json')
    used=host.load(base/'consumed.json')
    test.assertNotEqual(operator,coordinator)
    test.assertEqual(permit['operator'],operator)
    test.assertEqual(permit['coordinator'],coordinator)
    test.assertEqual((permit['task'],permit['batch']),('priority-one',base.name))
    test.assertEqual(permit['cases'],cases)
    test.assertEqual(permit['materials'],materials)
    test.assertEqual(used['pin'],digest(base/'permit.json'))
    test.assertTrue(permit['issued']<=used['at']<permit['until']<=permit['issued']+120_000_000_000)
    exe=ROOT/'build/priority-one'/version/'priority.exe'
    for name,info in [('priority.exe','image.txt'),('observe.exe','observer.txt')]:
        test.assertEqual(digest(exe.with_name(name)),(BASE/version/info).read_text().strip().lower())
    return exe


def sample(test,exe,folder,mode,names):
    path=folder+'/'+mode
    slot=BASE/path
    req=host.load(slot/'request.json')
    used=host.load(slot.parent/'consumed.json')
    test.assertEqual(req['stamp'],used['stamp'])
    pin=host.load(slot.parent/'permit.json')['materials']
    test.assertEqual(host.audit(slot,mode,exe,pin,True),names)
    data=audit_reader(slot,exe,req)
    original=host.load(slot/'observer-exit.json')
    if 'timings' in data:
        steps=data['timings']
        test.assertEqual([s['hwnd'] for s in steps],[w['hwnd'] for w in data['native']['windows']]*2)
        stamps=[data['started']]+[s[k] for s in steps for k in ('begin','cached','walked')]+[data['finished']]
        test.assertEqual(stamps,sorted(set(stamps)))
    qt=phases(path)
    test.assertLess(original['end'],qt['observed']['tick'])
    for k in ('main','front'):
        test.assertEqual(qt['ready'][k],qt['observed'][k])
    for name in ('ready','observed'):
        test.assertEqual((slot/name).read_bytes(),req['nonce'].encode('ascii'))
    return data,qt


def conflicts(data):
    """只比较可独立否决的精确字段，不返回通过凭据。"""
    rows=data['rounds'][0]['windows']
    nodes=rows[0]['nodes']
    root=nodes[0]
    failed=set()
    if root['id']!='mainWindow': failed.add('root-id')
    if root['type']!=50032: failed.add('root-type')
    if root['class']!=QT_CLASS: failed.add('root-class')
    if root['modal'] is not False: failed.add('root-modal')
    if len(rows)==1:
        runtime=data['rounds'][0]['focus']
        focus=[n for n in nodes if runtime and n['runtime']==runtime and n['focus'] is True]
        if len(focus)!=1 or (focus[0]['id'],focus[0]['name'],focus[0]['type'])!=('boardCanvas','板图工作区',50033):
            failed.add('canvas')
        for key,name in COMMANDS.items():
            exact=[n for n in nodes if n['id']==key and n['name']==name and n['type']==50000]
            if len(exact)!=1: failed.add(key)
    return failed


def defaults(nodes):
    buttons=[n for n in nodes if n['type']==50000 and n['name'] in ('放弃更改','取消')]
    require(len(buttons)==2 and {n['name'] for n in buttons}=={'放弃更改','取消'},'模态按钮不唯一')
    require(all(type(n['state']) is int for n in buttons), '默认状态缺失')
    return [n['name'] for n in buttons if n['state']&0x100]


class PolicyTests(unittest.TestCase):
    def test_historical_model_is_not_current(self):
        with self.assertRaisesRegex(ValueError,'指定模型'):
            Context('test','test','test','test',provider='cyxbmw',model='gpt-6.2-sol',thinking='high')

    def test_unknown_offscreen_is_not_negative_evidence(self):
        # 合成输入揭示旧桥接的转换损失；不证明原 Python 包在真实机器上会返回 None。
        root=ROOT/'tools'
        module=SimpleNamespace(__file__=str(root/'windows_mcp/uia/__init__.py'))
        legacy=ReadOnlyUia(module,package_root=root)
        control=SimpleNamespace(ProcessId=1,NativeWindowHandle=2,Name='文件名(N):',ClassName='Edit',
                                AutomationId='1148',ControlType=50004,IsEnabled=True,IsOffscreen=None)
        self.assertIs(legacy.element(control)['offscreen'],False)
        self.assertIsNone(control.IsOffscreen)

    def test_effective_default_evidence(self):
        # 焦点和显式设置不能补齐 Legacy 默认位；按钮同 ID，按精确的树、类型、名称区分。
        def button(name, index, state):
            return dict(id=BUTTON, type=50000, name=name, hwnd=0, enabled=True, offscreen=False,
                        focus=index == 2, runtime=[42, 10, 4, index], state=state,
                        rect=[index * 10, 0, index * 10 + 9, 10], **{'class':'QPushButton'})
        close = dict(id=None, type=50000, name='关闭', state=0, focus=False, **{'class':None})
        for left, right, issues in [(0, 260, set()), (0, 4, {'未证实唯一默认取消'}),
                                    (256, 260, {'未证实唯一默认取消'}), (256, 4, {'未证实唯一默认取消'}),
                                    (0, None, {'默认位未知', '取消状态未知'})]:
            with self.subTest(discard=left, cancel=right):
                cancel = button('取消', 2, right)
                nodes = [dict(rect=[0,0,30,20]), close, cancel, button('放弃更改', 1, left)]
                found = set()
                tree = dict(nodes=nodes, hwnd=10)
                self.assertIs(modal_focus(tree, found), cancel)
                self.assertEqual(found, issues)
                # Tab 模式只描述另一焦点，不能从当前焦点推断默认或消除原有冲突。
                after_tab = set()
                with self.assertRaisesRegex(ValueError, '焦点与场景'):
                    modal_focus(tree, after_tab, tab=True)
                cancel.update(focus=False, state=None if right is None else right & ~4)
                nodes[-1].update(focus=True, state=left | 4)
                self.assertIs(modal_focus(tree, after_tab, tab=True), nodes[-1])
                self.assertEqual(after_tab, issues | {'焦点已移至放弃更改'})

    def test_unknown_default(self):
        nodes=[dict(type=50000,name='放弃更改',state=0),dict(type=50000,name='取消',state=256)]
        self.assertEqual(defaults(nodes),['取消'])
        nodes[0]['state']=None
        with self.assertRaises(ValueError):
            defaults(nodes)
        nodes[0]['state']=256
        self.assertNotEqual(defaults(nodes),['取消'])
        with self.assertRaises(ValueError):
            defaults(nodes+nodes[:1])


@unittest.skipUnless((BASE/'v25/windows-cold').is_dir(),'本机保留的原件')
class ColdUia(unittest.TestCase):
    def test_initial_pair(self):
        folder='v25/windows-cold'
        exe=common(self,'v25',folder,['uia-main','uia-dirty'],
                   '0aec9ba8db9baf923a5958f24d5b4fd108be6e81bff50a98c660884a8f99bcfe',
                   'ac19806b1407470ac5f529dba0dc2aa9c5cf8e11f292f65b8491b2a7e0fdcf8e')
        data,qt=sample(self,exe,folder,'uia-main',['canvas','ready','observed'])
        self.assertEqual(field_conflicts('uia-main', data, qt['ready']), set())
        windows,focus=projection(data)
        self.assertEqual(conflicts(data),{'root-id','root-class','canvas','netlistOpen','copperAnalyze'})
        self.assertEqual(qt['canvas']['focus'],'boardCanvas')
        self.assertEqual((focus['id'],focus['class'],focus['name'],focus['type']),
                         ('QApplication.mainWindow.boardCanvas','pt::BoardCanvas','板图工作区',50026))
        root=windows[0]['nodes'][0]
        self.assertEqual((root['id'],root['class'],root['type']),('QApplication.mainWindow','pt::MainWindow',50032))
        self.assertEqual(data['native']['windows'][0]['class'],QT_CLASS)
        for key,name in COMMANDS.items():
            identifier='QApplication.mainWindow.netlistDock.QWidget.'+key
            button,=[n for n in windows[0]['nodes'] if n['id']==identifier]
            self.assertEqual((button['name'],button['type'],button['enabled']),(name,50000,key=='netlistOpen'))
        # 多处焦点标志为真，不能把它们都当成当前输入目标。
        self.assertGreater(sum(n['focus'] is True for n in windows[0]['nodes']),1)
        for field,value in [('focus',None),('after',[42])]:
            broken=deepcopy(data)
            for view in broken['rounds']:
                view[field]=value
            with self.assertRaises(ValueError):
                projection(broken)

    def test_modal(self):
        folder='v26/windows-modal'
        exe=common(self,'v26',folder,['uia-dirty'],
                   '658bfb4c3be7659df96b59dd10de3be0e2c6a9d26b7a1e4710296ede401f2ccd',
                   '20545165433b52a427d9397a56512e041ba701257a9775634e8a28f7dca92237')
        data,qt=sample(self,exe,folder,'uia-dirty',['dialog','ready','observed','preserved'])
        self.assertEqual(field_conflicts('uia-dirty', data, qt['ready']),
                         {'主窗启用状态冲突', '未证实唯一默认取消'})
        self.assertEqual(qt['dialog']['default'],'取消')
        self.assertTrue(qt['dialog']['focusIsDefault'])
        self.assertEqual(qt['preserved']['revision'],3)
        self.assertTrue(qt['preserved']['dirty'] and qt['preserved']['undo'])
        main,modal=data['native']['windows']
        self.assertEqual(modal['owner'],main['hwnd'])
        self.assertFalse(main['enabled'])
        self.assertEqual(modal['name'],'放弃工作副本更改？')
        view=data['rounds'][0]
        primary,dialog=view['windows']
        self.assertIs(primary['nodes'][0]['enabled'],True)
        self.assertIs(dialog['nodes'][0]['modal'],True)
        self.assertEqual(view['focus'],view['after'])
        focused,=[n for n in dialog['nodes'] if n['runtime']==view['focus']]
        self.assertTrue(focused['focus'])
        self.assertEqual(focused['name'],'取消')
        self.assertEqual(focused['state'],1048580)
        self.assertEqual(qt['preserved']['focus'],'boardCanvas')
        self.assertIn('当前图元：4；走线：2',qt['preserved']['file'])
        self.assertEqual(defaults(dialog['nodes']),[])
        with self.assertRaisesRegex(ValueError,'根与原生窗口不符'):
            projection(data)

    def test_file_dialog(self):
        folder='v26/windows-netdialog'
        exe=common(self,'v26',folder,['native-uia-net'],
                   '658bfb4c3be7659df96b59dd10de3be0e2c6a9d26b7a1e4710296ede401f2ccd',
                   '0ae39ef08c967106c68a8fcaf364debe261439e9f4451143549e15072622ce44')
        data,qt=sample(self,exe,folder,'native-uia-net',['before-file','ready','observed','cancelled'])
        self.assertEqual(field_conflicts('native-uia-net', data, qt['ready']),
                         {'主窗启用状态冲突', '窗口根可见性未知', '文件名(N):可见性未知'})
        self.assertEqual(qt['cancelled']['loaded'],0)
        self.assertEqual(qt['before-file']['file'],qt['cancelled']['file'])
        self.assertEqual(qt['cancelled']['revision'],2)
        self.assertFalse(qt['cancelled']['dirty'])
        main,dialog=data['native']['windows']
        self.assertEqual((dialog['class'],dialog['name'],dialog['owner']),('#32770','只读载入 Protel 网表',main['hwnd']))
        self.assertFalse(main['enabled'])
        self.assertEqual(data['native']['focus'],qt['ready']['edit'])
        view=data['rounds'][0]
        shell=view['windows'][1]
        self.assertLessEqual(shell['count'],256)
        self.assertLessEqual(shell['depth'],8)
        self.assertEqual(view['focus'],view['after'])
        fields=shell['nodes'][1:]
        self.assertEqual(len(fields),3)
        table={n['id']:n for n in fields}
        self.assertEqual(set(table),{'1','2','1148'})
        self.assertEqual(table['1148']['runtime'],view['focus'])
        self.assertEqual(table['1148']['value'],'')
        self.assertIs(table['1148']['readOnly'],False)
        self.assertEqual(table['2']['name'],'取消')
        self.assertEqual(table['1']['name'],'打开(O)')
        self.assertTrue(shell['nodes'][0]['modal'])
        self.assertEqual((table['1148']['class'],table['1148']['type']),('Edit',50004))
        self.assertEqual(table['1148']['hwnd'],data['native']['focus'])
        self.assertIsNone(table['1148']['offscreen'])
        self.assertTrue(all(table[key]['offscreen'] is False for key in ('1','2')))
        self.assertEqual(qt['cancelled']['focus'],'boardCanvas')
        self.assertEqual({n['type'] for n in view['windows'][0]['nodes'] if n['id']=='1148'},{50004,50033})
        with self.assertRaisesRegex(ValueError,'根与原生窗口不符'):
            projection(data)

    def test_identity_not_suffix_or_focus_flag(self):
        folder = 'v25/windows-cold/uia-main'
        original = host.load(BASE/folder/'uia.json')
        ready = phases(folder)['ready']
        for change in (dict(id='boardCanvas'), dict(type=50033), dict(rect=[0,0,4,4]),
                       dict(runtime=[42,3,4,1]), dict(enabled=1), dict(state=False), dict(focus=False)):
            broken = deepcopy(original)
            for view in broken['rounds']:
                canvas, = [n for n in view['windows'][0]['nodes'] if n['class'] == 'pt::BoardCanvas']
                canvas.update(change)
            with self.subTest(change=change), self.assertRaises(ValueError):
                field_conflicts('uia-main', broken, ready)
        broken = deepcopy(original)
        broken['rounds'][1]['windows'][0]['nodes'][0]['offscreen'] = 0
        with self.assertRaisesRegex(ValueError, '双轮'):
            field_conflicts('uia-main', broken, ready)

    def test_owned_window_and_focus_must_match(self):
        for folder, mode in [('v26/windows-modal/uia-dirty','uia-dirty'),
                             ('v26/windows-netdialog/native-uia-net','native-uia-net')]:
            data = host.load(BASE/folder/'uia.json')
            ready = phases(folder)['ready']
            for field, value in [('owner',0), ('dpi',120), ('enabled',False)]:
                broken = deepcopy(data)
                broken['native']['windows'][1][field] = value
                with self.subTest(mode=mode, field=field), self.assertRaises(ValueError):
                    field_conflicts(mode, broken, ready)
            for problem in ('重复', '焦点漂移', '焦点错误', '背景状态'):
                broken = deepcopy(data)
                for view in broken['rounds']:
                    main, dialog = view['windows']
                    if problem == '重复':
                        dialog['nodes'].append(deepcopy(dialog['nodes'][-1]))
                    elif problem == '焦点漂移':
                        view['after'] = [42, dialog['hwnd']]
                    elif problem == '焦点错误':
                        view['after'] = view['focus'] = [42, dialog['hwnd']]
                    else:
                        main['nodes'][0]['state'] &= ~1
                with self.subTest(mode=mode, problem=problem), self.assertRaises(ValueError):
                    field_conflicts(mode, broken, ready)

    def test_file_edit_unknown_is_not_false(self):
        folder = 'v26/windows-netdialog/native-uia-net'
        ready = phases(folder)['ready']
        original = host.load(BASE/folder/'uia.json')
        for change in (dict(offscreen=0), dict(offscreen=True), dict(readOnly=None),
                       dict(type=50033), dict(value='A.NET'), dict(hwnd=0)):
            broken = deepcopy(original)
            for view in broken['rounds']:
                edit, = [n for n in view['windows'][1]['nodes'] if n['id'] == '1148']
                edit.update(change)
            with self.subTest(change=change), self.assertRaises(ValueError):
                field_conflicts('native-uia-net', broken, ready)

    def test_observer_binding(self):
        slot=BASE/'v26/windows-modal/uia-dirty'
        exe=ROOT/'build/priority-one/v26/priority.exe'
        req=host.load(slot/'request.json')
        data=host.load(slot/'uia.json')
        for key,bad in [('restored',False),('uninitialized',False),('birth','0'),('reader',0),
                        ('nonce','0'*32),('finished',data['deadline']),('same',False),('rounds',data['rounds'][:1])]:
            def altered(path):
                return dict(data,**{key:bad}) if path.name=='uia.json' else host.load(path)
            with self.subTest(field=key),patch('priority_uia.load',side_effect=altered),self.assertRaises(ValueError):
                audit_reader(slot,exe,req)

    def test_dirty_timeout(self):
        folder='v25/windows-cold/uia-dirty'
        slot=BASE/folder
        data=host.load(slot/'uia.json')
        receipt=host.load(slot/'observer-exit.json')
        with self.assertRaisesRegex(ValueError, '双轮'):
            field_conflicts('uia-dirty', data, phases(folder)['ready'])
        self.assertTrue(receipt['late'])
        self.assertIsNone(receipt['original_wait'])
        self.assertGreater(data['finished'],data['deadline'])
        self.assertEqual(len(data['rounds']),1)
        self.assertEqual(host.load(slot/'target-exit.json')['original_wait'],9)
        self.assertFalse((slot/'observed').exists())
        self.assertNotIn('preserved',phases(folder))
        with self.assertRaises(ValueError):
            projection(data)
