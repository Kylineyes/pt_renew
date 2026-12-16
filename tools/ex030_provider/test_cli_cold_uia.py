"""只读回放开发版 Qt 与独立冷读端；与客户端的精确字段相比较，不授权输入。"""
from copy import deepcopy
import unittest

from test_cli_priority_windows import BASE, ROOT, digest, phases
from test_cli_library_dialog import inventory
import priority_windows as host
from priority_uia import audit_reader
from h2_candidate import require
from async_product_client.commands import COMMANDS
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


def common(test,version,folder,cases,materials,pin):
    base=BASE/folder
    test.assertEqual(inventory(folder),pin)
    permit=host.load(base/'permit.json')
    used=host.load(base/'consumed.json')
    test.assertEqual(permit['operator'],'01a27d2f-33f5-725b-ab59-ef7c4cd33792')
    test.assertEqual(permit['coordinator'],'01a27b48-773c-7673-ae9d-8f79067e6016')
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
        focus=[n for n in nodes if n['focus'] is True]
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

    def test_dirty_timeout(self):
        folder='v25/windows-cold/uia-dirty'
        slot=BASE/folder
        data=host.load(slot/'uia.json')
        receipt=host.load(slot/'observer-exit.json')
        self.assertTrue(receipt['late'])
        self.assertIsNone(receipt['original_wait'])
        self.assertGreater(data['finished'],data['deadline'])
        self.assertEqual(len(data['rounds']),1)
        self.assertEqual(host.load(slot/'target-exit.json')['original_wait'],9)
        self.assertFalse((slot/'observed').exists())
        self.assertNotIn('preserved',phases(folder))
        with self.assertRaises(ValueError):
            projection(data)
