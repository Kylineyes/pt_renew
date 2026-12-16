"""画布辅助说明只读回放。不能代替读屏器朗读或真实客户端验收。"""
from copy import deepcopy
import unittest

from test_cli_priority_windows import BASE, digest, phases
from test_cli_cold_uia import common, sample
from test_cli_library_dialog import inventory
from h2_ownership import same, verify_wait
import priority_windows as host
from priority_projection import match_runtime
from priority_uia import CANVAS_CASES, PASSIVE_CASES
from priority_uia_fields import MAIN, QT_CLASS, check, exact, inside, runtime, window

OPERATOR = '01a2801a-284f-7188-830d-2a982323e27c'
COORDINATOR = '01a28015-3b7f-7188-830d-2a97b1b47f4c'


# 文案独立于产品的拼接函数。换行只影响绘制，不改变辅助技术读到的句子。
BOARD = '当前工作副本 · 5 个图元 · 可另存为新 PCB · 轮廓近似，不可用于生产输出'
SWAPPED = '当前工作副本 · 3 个图元 · 可另存为新 PCB · 轮廓近似，不可用于生产输出'
LIBRARY = 'LIB 只读预览 · 1 个图元 · 未放置到板图，不支持编辑或保存'


def check_widget(widget, text, source, visible=True):
    exact(widget, description=text, hash=source, enabled=True, visible=visible, focus=False, hit=False)
    check(widget['notice'].replace('\n',' · ')==text, '实绘文字和文档限制不符')


def check_node(tree, widget, identifier):
    node = match_runtime(tree, widget)
    exact(node, id=identifier, name='板图工作区', type=50026, description=widget['description'],
          value='', legacyValue='', help='', **{'class':'pt::BoardCanvas'})
    check(sum(n['id']==identifier for n in tree['nodes'])==1, '画布标识不唯一')
    return node


def compare_canvas(data, qt, mode):
    check(mode in PASSIVE_CASES and data['same'] is True and len(data['rounds'])==2
          and same(*data['rounds']), '场景或双轮不符')
    swapped = mode=='uia-read-swap'
    cleared = mode=='uia-read-clear'
    library = mode in ('uia-read-lib','uia-read-libclear')
    hidden = mode=='uia-read-libclear'
    frame = qt['canvas']
    state = frame['projection']
    board = state['boardCanvas']
    ready = qt['ready']
    main, front = int(ready['main']), int(ready['front'])
    view = data['rounds'][0]
    trees = view['windows']
    native = data['native']['windows']
    check(len(native)==len(trees)==1+int(library) and (main!=front)==library, '窗口数量或归属不符')
    exact(data['native'], front=0, focus=0, passive=True)
    title = 'PT Renew · 工作副本编辑 · 另存为新文件' if cleared else (
        ('MIXED.PCB' if swapped else 'B.PCB')+' · 工作副本 · 可另存为 · PT Renew')
    exact(ready, passive=True, title=title, pid=data['pid'], thread=data['thread'])
    exact(state, mainTitle=title, revision=3 if swapped or cleared else 2)
    gaps = set()
    window(native[0], trees[0], main, 0, title, MAIN, 'pt::MainWindow', False, True, gaps)
    check(not gaps, '主窗口状态冲突')
    check_widget(board, '' if cleared else SWAPPED if swapped else BOARD,
                 '' if cleared else host.PINS['MIXED.PCB' if swapped else 'B.PCB'])
    check_node(trees[0],board,MAIN+'.boardCanvas')
    if mode!='uia-read-board':
        before = qt['before']
        exact(before, hwnd=str(main), focus='')
        initial = before['projection']['boardCanvas']
        check_widget(initial,BOARD,host.PINS['B.PCB'])
        exact(initial,id=board['id'],rect=board['rect'])
    exact(frame, hwnd=str(front), focus='')
    if not library:
        exact(frame,title=title)
        return
    # 非模态库窗有 owner，但主窗不禁用。主窗树中还会出现同一库预览节点。
    root = trees[1]['nodes'][0]
    label = 'LIB 封装库只读浏览'
    exact(frame,title=label)
    exact(native[1], hwnd=front, owner=main, enabled=True, name=label, dpi=96, **{'class':QT_CLASS})
    exact(trees[1],hwnd=front)
    exact(root, hwnd=front, name=label, depth=0, id='QApplication.libraryBrowser', type=50032,
          enabled=True, modal=False, offscreen=False, **{'class':'pt::LibraryBrowser'})
    check(runtime(root['runtime'])==(42,front), '库窗身份不符')
    inside(root['rect'],native[1]['rect'])
    preview = state['libraryPreview']
    identifier = 'QApplication.libraryBrowser.QSplitter.QSplitter.libraryPreview'
    if hidden:
        loaded = qt['loaded']
        exact(loaded, hwnd=str(front), focus='')
        previous = loaded['projection']['libraryPreview']
        check_widget(previous,LIBRARY,host.PINS['OWN.LIB'])
        check_widget(preview,'','',visible=False)
        exact(preview,id=previous['id'],rect=[0,0,0,0])
        check(not any(n['id']==identifier or n.get('description')==LIBRARY for t in trees for n in t['nodes']),
              '清空后仍有旧预览或说明')
    else:
        check_widget(preview,LIBRARY,host.PINS['OWN.LIB'])
        node = check_node(trees[1],preview,identifier)
        alias, = [n for n in trees[0]['nodes'] if n['id']==identifier]
        check(same(alias,dict(node,depth=node['depth']+1)), '两棵树中的同一库控件不一致')


FOLDER = 'v39/windows-passive'


@unittest.skipUnless((BASE/FOLDER).is_dir(), '本机无输入画布原件')
class PassiveCanvas(unittest.TestCase):
    def test_projection_and_receipts(self):
        exe = common(self,'v39',FOLDER,list(PASSIVE_CASES),
                     'f17c4b3f66b9494961450ef6d68e46bfca5b9835539ac21fde20a847b180f0c1',
                     '4390dc92930d749b3a4fa707f2ce51244582511abb1849eeb8688929d0898d30',
                     operator=OPERATOR, coordinator=COORDINATOR)
        report = BASE/'v39/comparison.json'
        self.assertEqual(digest(report),'a7ce20b822a05a0b429e5840f8439922503092562323b4b38b157a9ef7c94cdb')
        self.assertEqual(host.load(BASE/FOLDER/'permit.json')['comparison'],digest(report))
        for name in PASSIVE_CASES:
            with self.subTest(mode=name):
                stages = [] if name=='uia-read-board' else ['before']
                if name=='uia-read-libclear':
                    stages.append('loaded')
                data,qt = sample(self,exe,FOLDER,name,stages+['canvas','ready','observed'])
                compare_canvas(data,qt,name)

    def test_both_rounds_can_still_be_stale(self):
        for name in PASSIVE_CASES:
            path = FOLDER+'/'+name
            qt = deepcopy(phases(path))
            data = host.load(BASE/path/'uia.json')
            for view in data['rounds']:
                tree = view['windows'][0]
                node, = [n for n in tree['nodes'] if n['id']==MAIN+'.boardCanvas']
                if name=='uia-read-lib':
                    alias, = [n for n in tree['nodes'] if (n['id'] or '').endswith('.libraryPreview')]
                    alias['description'] = BOARD
                elif name=='uia-read-libclear':
                    tree['nodes'].append(dict(node,id='QApplication.libraryBrowser.QSplitter.QSplitter.libraryPreview',
                                              description=LIBRARY,runtime=[42,tree['hwnd'],4,-8]))
                    tree['count'] += 1
                else:
                    stale = SWAPPED if name=='uia-read-board' else BOARD
                    node['description'] = stale
                    qt['canvas']['projection']['boardCanvas'].update(description=stale,notice=stale)
            with self.subTest(name=name), self.assertRaises(ValueError):
                compare_canvas(data,qt,name)


class CanvasEvidence(unittest.TestCase):
    @unittest.skipUnless((BASE/'v40/offline-notice').is_dir(), '本机离屏点选原件')
    def test_offscreen_click_and_focus(self):
        folder = 'v40/offline-notice'
        self.assertEqual(inventory(folder),'2b9ca2622b73fb44ea0bd3278532b0df8b987dcaf4fa0636316040f97ba41bd0')
        exe = host.ROOT/'build/priority-one/v40/priority.exe'
        for name in host.NOTICES:
            host.audit(BASE/folder/name,name,exe,'c577d3b7a93e8e7b24412596dec2c13631c3b3ea5e5152ff72d53aafe476adab',False)
            qt = phases(folder+'/'+name)
            for phase,widget in [('board-hit','boardCanvas'),('library-hit','libraryPreview')]:
                exact(qt[phase],focus=widget,track=True)

    @unittest.skipUnless((BASE/'v37/windows-canvas').is_dir(), '本机首次拒绝原件')
    def test_exposure_failure_is_not_a_read(self):
        self.reject_exposure('v37','windows-canvas','3c6749d7fb37e1bcba4075cdc03cc860d6762c99462ac22410c6c7d6c987a83c',
                             'a7dd57b0741e3eb0c85318ea79aa6054eb865906f8a3c219aa5d3d623789e64f',
                             'ours(&w) && QApplication::focusWidget()==canvas')

    @unittest.skipUnless((BASE/'v38/windows-active').is_dir(), '本机自然激活拒绝原件')
    def test_active_is_not_foreground(self):
        self.reject_exposure('v38','windows-active','f59c35220120ee79de5ecb2c9f7478d28d5966060f096641a5eeca65259b58b9',
                             '493f9abe1c057550c82e5f6694f919b968b04cb6b5c84f73060b47bcacf5d877','ours(&w)')

    def reject_exposure(self,version,batch,materials,pin,condition):
        folder = version+'/'+batch
        exe = common(self, version, folder, list(CANVAS_CASES), materials, pin,
                     operator=OPERATOR, coordinator=COORDINATOR)
        slot = BASE/folder/'uia-canvas-board'
        req = host.load(slot/'request.json')
        args = [str(exe),slot.name,req['nonce'],str(host.input_file('A.PCB'))]
        verify_wait(slot,'target',args,req,req['start']+12*host.HZ,9)
        rows = [host.parse(line) for line in host.read(slot/'events.jsonl').splitlines()]
        self.assertEqual(rows[1]['条件'],condition)
        self.assertIs(rows[-1]['closed'],False)
        self.assertFalse(any((slot/key).exists() for key in ('ready','observer-created.json','uia.json')))

    def test_help_or_name_does_not_replace_description(self):
        widget = dict(id=2**31+1, rect=[10,20,300,420], enabled=True, focus=True, description=BOARD)
        node = dict(widget, id=MAIN+'.boardCanvas', name='板图工作区', type=50026, hwnd=0, offscreen=False,
                    value='', legacyValue='', help='', runtime=[42,17,4,1-2**31], **{'class':'pt::BoardCanvas'})
        tree = dict(hwnd=17,nodes=[dict(id=MAIN,rect=[0,0,500,500],runtime=[42,17],**{'class':'pt::MainWindow'}),node])
        check_node(tree,widget,node['id'])
        for changes in (dict(description=None),dict(description='',help=BOARD),dict(description=SWAPPED),
                        dict(name=BOARD),dict(type=50033),dict(focus=False)):
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                check_node(dict(tree,nodes=[tree['nodes'][0],dict(node,**changes)]), widget, node['id'])
