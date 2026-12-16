"""画布辅助说明只读回放。不能代替读屏器朗读或真实客户端验收。"""
from copy import deepcopy
from unittest.mock import MagicMock, Mock, patch
import unittest

from test_cli_priority_windows import BASE, digest, events, phases
from test_cli_cold_uia import common, sample
from test_cli_library_dialog import inventory
from h2_ownership import same, verify_wait
import priority_windows as host
from priority_projection import match_runtime
from priority_uia import CANVAS_CASES, PASSIVE_CASES, HELP_CASES, check_canvas_focus, check_click, observe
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


HELP_FOLDER = 'v41/windows-help'
HELP_SIZES = {
    'uia-read-help-wide': ([1440,850],742,-1),
    'uia-read-help-narrow': ([1100,760],402,-1),
    'uia-read-help-large': ([1058,760],360,20),
}


def check_empty_cycle(data, qt, mode):
    main = qt['ready']['main']
    title = 'PT Renew · 工作副本编辑 · 另存为新文件'
    exact(qt['ready'], front=main, passive=True, title=title)
    exact(data['native'],front=0,focus=0,passive=True)
    check(data['same'] is True and len(data['rounds'])==2 and same(*data['rounds']), '空板双轮不符')
    tree, = data['rounds'][0]['windows']
    native, = data['native']['windows']
    gaps = set()
    window(native,tree,int(main),0,title,MAIN,'pt::MainWindow',False,True,gaps)
    check(not gaps,'窗口状态不符')
    initial = qt['empty']['projection']['boardCanvas']
    size, width, pixels = HELP_SIZES[mode]
    check(initial['rect'][2]-initial['rect'][0]==width, '画布宽度不符')
    for revision,(key,filename,text) in enumerate([('empty','',''),('loaded','B.PCB',BOARD),
                                                 ('swapped','MIXED.PCB',SWAPPED),('canvas','','')],1):
        frame = qt[key]
        exact(frame,hwnd=main,focus='')
        if key!='canvas':
            exact(frame,window=size,pixels=pixels)
        state = frame['projection']
        exact(state,revision=revision,mainTitle=filename+' · 工作副本 · 可另存为 · PT Renew' if filename else title)
        area = state['boardCanvas']
        check_widget(area,text,host.PINS[filename] if filename else '')
        exact(area,id=initial['id'],rect=initial['rect'])
    check_node(tree,initial,MAIN+'.boardCanvas')


@unittest.skipUnless((BASE/HELP_FOLDER).is_dir(), '本机空画布帮助原件')
class EmptyCanvasHelp(unittest.TestCase):
    def test_empty_load_swap_close(self):
        exe = common(self,'v41',HELP_FOLDER,list(HELP_CASES),
                     '5ea7f6b5024c9944980c3796f44095604e686741b314bcaec2f57181a1b93cbb',
                     '23c22b6940b6aaefde1457a4de6746c43c073630ebd62728bc2972ad2f600d1f',
                     operator=OPERATOR,coordinator=COORDINATOR)
        report = BASE/'v41/comparison.json'
        self.assertEqual(digest(report),'e3ec99e24dd161ff262ccc46c2c7b5ccc2da680a6731115b8a41a6539e55f000')
        self.assertEqual(host.load(BASE/HELP_FOLDER/'permit.json')['comparison'],digest(report))
        self.assertEqual(host.load(report)['current'],'c6204ed00b633a7c5448465120775c083ab94c42')
        for mode in HELP_CASES:
            with self.subTest(mode=mode):
                data,qt = sample(self,exe,HELP_FOLDER,mode,['empty','loaded','swapped','canvas','ready','observed'])
                check_empty_cycle(data,qt,mode)

    def test_stale_content_shift_or_foreground_claim(self):
        mode = 'uia-read-help-narrow'
        path = HELP_FOLDER+'/'+mode
        for stage,changes in [('empty',dict(description=BOARD)),('swapped',dict(hash=host.PINS['B.PCB'])),
                              ('canvas',dict(rect=[1,2,403,708])),('canvas',dict(notice=SWAPPED))]:
            qt = phases(path)
            qt[stage]['projection']['boardCanvas'].update(changes)
            with self.subTest(stage=stage,changes=changes), self.assertRaises(ValueError):
                check_empty_cycle(host.load(BASE/path/'uia.json'),qt,mode)
        data = host.load(BASE/path/'uia.json')
        data['native']['passive'] = False
        with self.assertRaises(ValueError):
            check_empty_cycle(data,phases(path),mode)


class CanvasEvidence(unittest.TestCase):
    @unittest.skipUnless((BASE/'v44/windows-rdp').is_dir(), '本机 RDP 自然前景原件')
    def test_windows_foreground_and_clicks(self):
        folder = 'v44/windows-rdp'
        exe = common(self,'v44',folder,list(CANVAS_CASES),
                     '2be6c99873f5de469362e4ddc7dce39cb482c180b4ee1fc20cc6dcc8daf65332',
                     '84a80dee4c0285d4c9fd81d4135d8561562ef457501430f2ac6f688898f8c9fb',
                     operator=OPERATOR,coordinator=COORDINATOR)
        report = BASE/'v44/comparison.json'
        self.assertEqual(digest(report),'e79c8b6129b9e1743baf357028c46b49bcdee8f3ad7cf3f5f2948ef58528dea8')
        self.assertEqual(host.load(BASE/folder/'permit.json')['comparison'],digest(report))
        self.assertEqual(host.load(report)['current'],'c6204ed00b633a7c5448465120775c083ab94c42')
        for mode in CANVAS_CASES:
            with self.subTest(mode=mode):
                stages = [] if mode=='uia-canvas-board' else ['before']
                if mode=='uia-canvas-libclear':
                    stages.append('loaded')
                data, qt = sample(self,exe,folder,mode,stages+['canvas','ready','observed'])
                exact(qt['ready'],passive=False)
                state = qt['canvas']['projection']
                board = state['boardCanvas']
                swapped,cleared = mode=='uia-canvas-swap',mode=='uia-canvas-clear'
                text = '' if cleared else SWAPPED if swapped else BOARD
                sha = '' if cleared else host.PINS['MIXED.PCB' if swapped else 'B.PCB']
                exact(state,revision=3 if swapped or cleared else 2)
                library = mode in ('uia-canvas-lib','uia-canvas-libclear')
                exact(board,description=text,hash=sha,hit=not cleared,visible=True,enabled=True,focus=not library)
                trees = data['rounds'][0]['windows']
                check_node(trees[0],board,MAIN+'.boardCanvas')
                if 'before' in qt:
                    exact(qt['before']['projection']['boardCanvas'],id=board['id'],rect=board['rect'],
                          hash=host.PINS['B.PCB'],description=BOARD,hit=True,focus=True)
                if library:
                    exact(data['native']['windows'][1],owner=trees[0]['hwnd'],hwnd=trees[1]['hwnd'],enabled=True)
                    area = state['libraryPreview']
                    identifier = 'QApplication.libraryBrowser.QSplitter.QSplitter.libraryPreview'
                    if mode=='uia-canvas-lib':
                        exact(area,description=LIBRARY,hash=host.PINS['OWN.LIB'],hit=True,focus=True)
                        check_node(trees[1],area,identifier)
                    else:
                        exact(qt['loaded']['projection']['libraryPreview'],id=area['id'],description=LIBRARY,
                              hash=host.PINS['OWN.LIB'],hit=True,focus=True)
                        check_widget(area,'','',visible=False)
                        self.assertFalse(any(n['id']==identifier or n.get('description')==LIBRARY
                                             for t in trees for n in t['nodes']))
                        focus = data['rounds'][0]['focus']
                        search, = [n for n in trees[1]['nodes'] if n['runtime']==focus]
                        exact(search,id='QApplication.libraryBrowser.QSplitter.QWidget.librarySearch')

    @unittest.skipUnless((BASE/'v43/offline-events').is_dir(), '本机离屏事件原件')
    def test_offscreen_delivery(self):
        folder = 'v43/offline-events'
        self.assertEqual(inventory(folder),'ad49fa8b2ff0ced436df31632e7989db45afa411afdb0ded0b1edb3ffbf221b3')
        exe = host.ROOT/'build/priority-one/v43/priority.exe'
        for mode in host.NOTICES:
            path = folder+'/'+mode
            host.audit(BASE/path,mode,exe,'9d2444a4f76f5de0088f08ebaee2ff5fcff74cc5fda4e66faa66e53b2a4d407a',False)
            qt = phases(path)
            clicks = [r for r in events(path) if 'clickTarget' in r]
            for row,stage,target in zip(clicks,('board','library'),('boardCanvas','libraryPreview'),strict=True):
                first,hit = qt[stage],qt[stage+'-hit']
                check_click(row,target,first['hwnd'],first['hash'])
                self.assertTrue(first['tick']<row['tick']<hit['tick'])
                self.assertEqual([row['x']+first['area'][0],row['y']+first['area'][1]],first['point'])
                for changed in (row['events'][::-1],row['events'][:1],row['events']*2,
                                [row['events'][0],dict(row['events'][1],x=row['x']+1)]):
                    with self.assertRaises(ValueError):
                        check_click(dict(row,events=changed),target,first['hwnd'],first['hash'])

    def test_focus_and_click_must_belong_to_same_window(self):
        # 纯合成对照，不修改或拼接 Windows 与离屏原件。
        def guard(stage,tick):
            return dict(foregroundCheck=stage,tick=tick,pid=10,hwnd='17',thread=11,exposed=True,owned=True,
                        unchanged=True,hasFront=True,frontMatches=True,nativeActive=True,nativeFocus=True,
                        qtActive=True,qtWait=True,qtFocus='boardCanvas')
        click = dict(clickTarget='boardCanvas',pid=10,hwnd='17',tick=4,hash='B',hit=True,focus=True,x=5,y=6,
                     events=[dict(press=p,release=not p,left=True,guard=True,x=5,y=6) for p in (True,False)])
        area = dict(hit=True,focus=True,id=2**32-9,rect=[1,2,30,40],description=BOARD,hash='B')
        frame = dict(phase='canvas',pid=10,hwnd='17',tick=6,focus='boardCanvas',projection={'boardCanvas':area})
        rows = [guard('activation',1),guard('settled',2),guard('beforeClick',3),click,guard('afterClick',5),frame]
        node = dict(runtime=[42,17,4,-9],id=MAIN+'.boardCanvas',type=50026,rect=area['rect'],description=BOARD,
                    focus=True,enabled=True,offscreen=False)
        view = dict(focus=node['runtime'],after=node['runtime'],windows=[dict(hwnd=17,nodes=[node])])
        data = dict(pid=10,thread=11,native=dict(front=17,focus=17,windows=[dict(hwnd=17)]),rounds=[view,deepcopy(view)])
        check_canvas_focus('uia-canvas-board',rows,data,frame)
        for i,changes in [(0,dict(frontMatches=False)),(1,dict(unchanged=False)),(2,dict(hwnd='18')),
                          (3,dict(hit=False)),(3,dict(hash='A')),(4,dict(qtFocus='libraryPreview'))]:
            with self.subTest(i=i,changes=changes), self.assertRaises(ValueError):
                check_canvas_focus('uia-canvas-board',rows[:i]+[dict(rows[i],**changes)]+rows[i+1:],data,frame)
        data['rounds'][1]['after'] = [42,17,4,-8]
        with self.assertRaises(ValueError):
            check_canvas_focus('uia-canvas-board',rows,data,frame)

    def test_exit_before_ready_is_not_a_timeout(self):
        # 父端只能解释窗口未声明的原因，不能补发声明或启动观察进程。
        proc = Mock()
        slot = MagicMock()
        slot.__truediv__.return_value.exists.return_value = False
        for code,elapsed,message in [(9,1,'窗口声明前目标已退出：9'), (0,2,'窗口声明前目标已退出：0'),
                                     (None,3*host.HZ,'目标未按时声明窗口')]:
            proc.poll.return_value = code
            with self.subTest(code=code), patch('priority_uia.tick',side_effect=[100+elapsed]), \
                 patch('priority_uia.create') as create, self.assertRaisesRegex(ValueError,message):
                observe(slot,None,{'start':100},None,proc,None,None)
            create.assert_not_called()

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
