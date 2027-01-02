"""合成板与离屏验收的隔离及回执契约，不启动历史程序。"""
import hashlib
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import qa_gui as gui


class GuiHarnessTests(unittest.TestCase):
    def setUp(self):
        tmp = self.enterContext(tempfile.TemporaryDirectory())
        self.root = Path(tmp).resolve()
        self.enterContext(patch.object(gui, 'EVIDENCE', self.root))

    def test_original_board_bytes(self):
        # 两个摘要来自 0.164 gui-b 和 0.165 gui-a；不把截图像素当作 PCB 真值。
        for scenario, expected in [('move', '794a95bdb7a9eaf725832400a7d685741c79cee8fe29500bb92c453c6b3cd96c'),
                                   ('keys', '7aedffd46ca078f5213e3bb18e64da88aa1ca422516a2806407f8e5bfaf11886')]:
            rows = {k + '.pcb': hashlib.sha256(data).hexdigest() for k, data in gui.boards(scenario).items()}
            self.assertEqual(gui.fingerprint(rows), expected)

    def test_manual_route_outputs_require_exact_bytes_and_confirmation_event(self):
        old=gui.boards('keys','0.179.0-dev')
        version='0.180.0-dev';rows=gui.boards('keys',version)
        self.assertEqual({key:rows[key] for key in old},old)
        self.assertEqual(len([key for key in rows if not key.startswith('sequence-')])-len(old),5)
        source=rows['manual-cancel'];final=rows['manual-committed']
        addition=(b'FT\r\n300 500 300 250 12 1\r\nFT\r\n300 250 900 250 12 1\r\nFT\r\n900 250 900 500 12 1\r\n')
        self.assertEqual(final,source.replace(b'ENDPCB',addition+b'ENDPCB'))
        self.assertEqual(rows['manual-undo'],source)
        self.assertEqual(rows['manual-redo'],final);self.assertEqual(rows['manual-reopened'],final)
        for key,body in rows.items():gui.write(self.root/(key+'.pcb'),body)
        for shot in gui.SHOTS['keys']:gui.write(self.root/(shot+'.png'),b'\x89PNG\r\n\x1a\n')
        for name in ('stdout.txt','stderr.txt'):gui.write(self.root/name,b'')
        event='manual-route:default-cancel,menu-confirm,12mil,atomic,undo,redo,save,reopen,NET-reload,remaining-2-to-1,bytes'
        steps=[version,'keys',*gui.SHOTS['keys'],
               'width-key:45->48->12','current-land:95->96x80,60/51->60/50','silk-place:125x40,70/12/9,defaults=16/64',
               'land-pointer:800,600+1300,800','silk-pointer:reject,450,400+900,400+1500,800/19',
               'pointer-move:reject,fill=950,425+line=500,100,undo,redo,reopen','mixed-restore:cancel,UE2->3,undo,redo,reopen',
               'mixed-block:12,reject,dy=50,undo,redo,reopen','mixed-copy:pad+fill,reject,2x-225,repeat1,undo,redo,reopen',
               'net-identify:canvas-key,no-source,seven-field-unknown,clear,readonly',
               'route-preview:space,axis+45,grid,target,zero-write,reverse-reject,back,exact-complete',
               'route-rules:12mil,full-segment,legal,third-group-reject,back-corrected,readonly',
               'pad-pair:menu,key,follow,same-net-targets,reject-other,readonly,escape,focus,bytes',event,
               'manual-sequence:Enter,NQ,no-reopen-between,A+B,undo2,redo2,save,reopen,NET-reload,bytes','PASS']
        events=self.root/'events.txt';gui.write(events,'\n'.join(steps).encode())
        gui.inspect(self.root,'keys',version=version)
        target=self.root/'manual-committed.pcb';target.write_bytes(final.replace(b'12 1',b'13 1',1))
        with self.assertRaisesRegex(ValueError,'字节'):gui.inspect(self.root,'keys',version=version)
        target.write_bytes(final)
        for name in (key for key in rows if key.startswith('sequence-')):
            target=self.root/(name+'.pcb');target.write_bytes(rows[name]+b' ')
            with self.subTest(name=name),self.assertRaisesRegex(ValueError,'字节'):gui.inspect(self.root,'keys',version=version)
            target.write_bytes(rows[name])
        events.write_bytes('\n'.join(steps[:-2]+['PASS']).encode())
        with self.assertRaisesRegex(ValueError,'事件'):gui.inspect(self.root,'keys',version=version)

    def test_manual_sequence_preserves_prior_outputs_and_each_history_state(self):
        rows=gui.boards('keys','0.180.0-dev');source=rows['manual-cancel'];tail=b'ENDPCB\r\n\x1a'
        first=source.removesuffix(tail)+b'FT\r\n300 500 900 500 12 1\r\n'+tail
        both=first.removesuffix(tail)+b'FT\r\n900 1000 1500 1000 12 1\r\n'+tail
        expected={'sequence-two':both,'sequence-undo-one':first,'sequence-undo-all':source,
                  'sequence-redo-one':first,'sequence-redo-two':both,'sequence-reopened':both}
        self.assertEqual({k:v for k,v in rows.items() if k.startswith('sequence-')},expected)
        self.assertEqual(len(rows)+len(gui.boards('move')),38)
        self.assertEqual(len([k for k in rows if not k.startswith('sequence-')])+len(gui.boards('move')),32)

    def test_track_continue_exact_bytes_events_and_180_baseline(self):
        old=gui.boards('keys','0.180.0-dev');version='0.181.0-dev';rows=gui.boards('keys',version)
        self.assertEqual({k:rows[k] for k in old},old)
        self.assertEqual(len(rows)-len(old),9)
        source=rows['continue-cancel'];tail=b'ENDPCB\r\n\x1a'
        first=source.removesuffix(tail)+b'FT\r\n600 500 900 500 12 1\r\n'+tail
        both=first.removesuffix(tail)+b'FT\r\n900 1000 1500 1000 12 1\r\n'+tail
        self.assertEqual(rows['continue-reject'],source);self.assertEqual(rows['continue-undo-all'],source)
        self.assertEqual(rows['continue-undo-one'],first);self.assertEqual(rows['continue-redo-one'],first)
        for key in ('continue-two','continue-redo-two','continue-reopened'):self.assertEqual(rows[key],both)
        for key,body in rows.items():gui.write(self.root/(key+'.pcb'),body)
        for shot in gui.SHOTS['keys']:gui.write(self.root/(shot+'.png'),b'\x89PNG\r\n\x1a\n')
        for name in ('stdout.txt','stderr.txt'):gui.write(self.root/name,b'\xff\xfeQt')
        steps=[version,'keys',*gui.SHOTS['keys'],
               'width-key:45->48->12','current-land:95->96x80,60/51->60/50','silk-place:125x40,70/12/9,defaults=16/64',
               'land-pointer:800,600+1300,800','silk-pointer:reject,450,400+900,400+1500,800/19',
               'pointer-move:reject,fill=950,425+line=500,100,undo,redo,reopen','mixed-restore:cancel,UE2->3,undo,redo,reopen',
               'mixed-block:12,reject,dy=50,undo,redo,reopen','mixed-copy:pad+fill,reject,2x-225,repeat1,undo,redo,reopen',
               'net-identify:canvas-key,no-source,seven-field-unknown,clear,readonly',
               'route-preview:space,axis+45,grid,target,zero-write,reverse-reject,back,exact-complete',
               'route-rules:12mil,full-segment,legal,third-group-reject,back-corrected,readonly',
               'pad-pair:menu,key,follow,same-net-targets,reject-other,readonly,escape,focus,bytes',
               'manual-route:default-cancel,menu-confirm,12mil,atomic,undo,redo,save,reopen,NET-reload,remaining-2-to-1,bytes',
               'manual-sequence:Enter,NQ,no-reopen-between,A+B,undo2,redo2,save,reopen,NET-reload,bytes',
               'track-continue:unique-end,pad-reverse,NW,12mil,same-layer,joint-only,reject-middle+back,default-cancel,back,snap,history2,undo2,redo2,reopen,NET-reload,bytes','PASS']
        events=self.root/'events.txt';gui.write(events,'\n'.join(steps).encode())
        gui.inspect(self.root,'keys',version=version)
        for key in (k for k in rows if k.startswith('continue-')):
            target=self.root/(key+'.pcb');target.write_bytes(rows[key]+b' ')
            with self.subTest(key=key),self.assertRaisesRegex(ValueError,'字节'):gui.inspect(self.root,'keys',version=version)
            target.write_bytes(rows[key])
        events.write_bytes('\n'.join(steps[:-2]+['PASS']).encode())
        with self.assertRaisesRegex(ValueError,'事件'):gui.inspect(self.root,'keys',version=version)

    def test_batch_boundary_and_no_reuse(self):
        for name in ('', 'a/b', '../old', 'D:', 'con', 'com1', 'a.', 'A', 'a' * 32):
            with self.assertRaises(ValueError):
                gui.batch(name)
        with patch.object(gui, 'identity', return_value={}), patch.object(gui, 'exercise') as exercise:
            gui.batch('used').mkdir()
            with self.assertRaises(FileExistsError):
                gui.run('used', 'driver')
            exercise.assert_not_called()

    def test_driver_hash_required_before_launch(self):
        with patch.object(gui, 'driver_id', return_value='different'), patch.object(gui, 'exercise') as exercise:
            with self.assertRaisesRegex(ValueError, '指定的验收驱动'):
                gui.run('new', 'bound')
            self.assertFalse(gui.batch('new').exists())
            exercise.assert_not_called()

    def test_isolated_environment(self):
        with patch.dict(gui.os.environ, QT_QPA_PLATFORM='windows', QT_PLUGIN_PATH='unknown',
                        QT_QPA_PLATFORM_PLUGIN_PATH='other', PT_TEST_SCREENSHOT_DIR='old', SystemRoot='C:/Windows'):
            env = gui.environment(self.root, 'move')
        self.assertEqual(env['QT_QPA_PLATFORM'], 'offscreen')
        self.assertEqual(env['TEMP'], str(self.root))
        self.assertNotIn('PT_TEST_SCREENSHOT_DIR', env)
        self.assertNotIn('QT_QPA_PLATFORM_PLUGIN_PATH', env)
        self.assertNotIn('unknown', env['QT_PLUGIN_PATH'])

    def test_timeout_keeps_failure_without_success(self):
        with patch.object(gui, 'identity', return_value={'driver': 'bound'}), \
                patch.object(subprocess, 'run', side_effect=subprocess.TimeoutExpired('test', 60, stderr=b'failed')):
            with self.assertRaises(subprocess.TimeoutExpired):
                gui.run('timeout', 'bound')
        root = gui.batch('timeout')
        self.assertEqual((root / 'move/stderr.txt').read_bytes(), b'failed')
        self.assertIs(gui.json.loads((root / 'receipt.json').read_bytes())['passed'], False)

    def test_audit_binds_receipt_and_output_set(self):
        def fake(out, scene):
            out.mkdir()
            for key, value in gui.boards(scene).items():
                gui.write(out / (key + '.pcb'), value)
            for name in gui.SHOTS[scene]:
                gui.write(out / (name + '.png'), b'\x89PNG\r\n\x1a\n')
            for name in ('stdout.txt', 'stderr.txt'):
                gui.write(out / name, b'')
            lines = ['0.165.0-alpha', scene, *gui.SHOTS[scene], 'PASS']
            gui.write(out / 'events.txt', '\n'.join(lines).encode())
            return gui.inspect(out, scene)

        with patch.object(gui, 'identity', return_value={'driver': 'bound'}), patch.object(gui, 'exercise', fake):
            gui.run('case', 'bound')
            root = gui.batch('case')
            receipt = gui.sha(root / 'receipt.json')
            gui.audit('case', receipt)
            with self.assertRaisesRegex(ValueError, '版本'):
                gui.inspect(root / 'move', 'move', version='0.166.0-alpha')
            events = root / 'move/events.txt'
            original = events.read_bytes()
            events.write_bytes(original.replace(b'0.165.0-alpha', b'0.166.0-alpha'))
            gui.inspect(root / 'move', 'move', version='0.166.0-alpha')
            with self.assertRaisesRegex(ValueError, '版本'):
                gui.inspect(root / 'move', 'move')
            events.write_bytes(original)
            keys = root / 'keys/events.txt'
            earlier = keys.read_bytes()
            for version in ('0.167.0-dev', '0.167.0-alpha', '0.168.0-dev', '0.168.0-alpha',
                            '0.169.0-dev', '0.169.0-alpha', '0.170.0-dev', '0.170.0-alpha',
                            '0.171.0-dev', '0.171.0-alpha', '0.172.0-dev', '0.172.0-alpha',
                            '0.173.0-dev', '0.173.0-alpha', '0.174.0-dev', '0.174.0-alpha', '0.175.0-dev', '0.175.0-alpha',
                            '0.176.0-dev', '0.176.0-alpha', '0.177.0-dev', '0.177.0-alpha', '0.178.0-dev', '0.178.0-alpha',
                            '0.179.0-dev', '0.179.0-alpha'):
                rules = version.startswith('0.179.')
                route = rules or version.startswith('0.178.')
                pair = route or version.startswith('0.177.')
                identify = pair or version.startswith('0.176.')
                copying = identify or version.startswith('0.175.')
                block = copying or version.startswith('0.174.')
                restore = block or version.startswith('0.173.')
                move = restore or version.startswith('0.172.')
                silk_pointer = move or version.startswith('0.171.')
                pointer = silk_pointer or version.startswith('0.170.')
                silk = pointer or version.startswith('0.169.')
                geometry = root / 'keys/geometry.pcb'
                if silk:
                    with self.assertRaisesRegex(ValueError, '输出集合'):
                        gui.inspect(root / 'keys', 'keys', version=version)
                    data = gui.boards('keys', version)['geometry']
                    self.assertTrue(data.endswith(b'FF\r\n700 950 825 990 7\r\nFA\r\n1200 950 70 9 12 8\r\nENDPCB\r\n\x1a'))
                    gui.write(geometry, data)
                board = root / 'keys/pointer.pcb'
                if pointer:
                    with self.assertRaisesRegex(ValueError, '输出集合'):
                        gui.inspect(root / 'keys', 'keys', version=version)
                    placed = gui.boards('keys', version)['pointer']
                    self.assertEqual(placed, data.removesuffix(b'ENDPCB\r\n\x1a') +
                                     b'FP\r\n800 600 96 80 1 30 0 13\r\nP\r\nFV\r\n1300 800 60 50\r\nENDPCB\r\n\x1a')
                    gui.write(board, placed)
                if silk_pointer:
                    final = root / 'keys/silk-pointer.pcb'
                    undo = root / 'keys/silk-pointer-undo.pcb'
                    tail = b'ENDPCB\r\n\x1a'
                    prefix = (placed.removesuffix(tail) + b'FA\r\n450 400 70 9 12 8\r\n'
                              b'FF\r\n900 400 1020 440 7\r\n')
                    result = prefix + b'FS\r\n1500 800 64 19 6 8\r\na+ <F1>|:\r\n' + tail
                    for path, content in ((final, result), (undo, prefix + tail)):
                        with self.assertRaisesRegex(ValueError, '输出集合'):
                            gui.inspect(root / 'keys', 'keys', version=version)
                        gui.write(path, content)
                if move:
                    fill = result.replace(b'900 400 1020 440 7', b'950 425 1070 465 7')
                    line = fill.replace(b'100 100 1000 100 012 1 0', b'500 100 1400 100 012 1 0')
                    moved = {root / 'keys/moved-fill.pcb': fill, root / 'keys/moved-line.pcb': line}
                    for path, content in moved.items():
                        with self.assertRaisesRegex(ValueError, '输出集合'):
                            gui.inspect(root / 'keys', 'keys', version=version)
                        gui.write(path, content)
                if restore:
                    restored = line.removesuffix(tail).replace(b'950 425 1070 465 7', b'975 425 1095 465 7')
                    restored += b'FV\r\n1650 300 60 20\r\n' + tail
                    stripped = restored.replace(b'FT\r\n500 100 1400 100 012 1 0\r\n', b'')
                    stripped = stripped.replace(b'FP\r\n800 600 96 80 1 30 0 13\r\nP\r\n', b'')
                    stripped = stripped.replace(b'FA\r\n450 400 70 9 12 8\r\n', b'')
                    recovered = {root / 'keys/restored.pcb': restored, root / 'keys/restore-cancel.pcb': stripped,
                                 root / 'keys/restore-undo.pcb': stripped}
                    for path, content in recovered.items():
                        with self.assertRaisesRegex(ValueError, '输出集合'):
                            gui.inspect(root / 'keys', 'keys', version=version)
                        gui.write(path, content)
                if block:
                    shifted = restored
                    for before, after in ((b'500 100 1400 100', b'500 150 1400 150'), (b'80 1100', b'80 1150'),
                                          (b'500  +0800', b'500  850'), (b'1300 500', b'1300 550'),
                                          (b'700 950 825 990', b'700 1000 825 1040'), (b'1200 950', b'1200 1000'),
                                          (b'800 600', b'800 650'), (b'1300 800', b'1300 850'), (b'450 400', b'450 450'),
                                          (b'975 425 1095 465', b'975 475 1095 515'), (b'1500 800', b'1500 850'),
                                          (b'1650 300', b'1650 350')):
                        self.assertEqual(shifted.count(before), 1)
                        shifted = shifted.replace(before, after)
                    batch = {root / 'keys/block-moved.pcb': shifted, root / 'keys/block-undo.pcb': restored}
                    for path, content in batch.items():
                        with self.assertRaisesRegex(ValueError, '输出集合'):
                            gui.inspect(root / 'keys', 'keys', version=version)
                        gui.write(path, content)
                if copying:
                    copies = {}
                    candidate = shifted.removesuffix(tail)
                    for i in range(1, 4):
                        dx = -225 * i
                        candidate += (f'FP\r\n{800+dx} 650 96 80 1 30 0 13\r\nP\r\n'
                                      f'FF\r\n{975+dx} 475 {1095+dx} 515 7\r\n').encode()
                        if i > 1:
                            path = root / 'keys' / ('copy-array.pcb' if i == 2 else 'copy-repeat.pcb')
                            with self.assertRaisesRegex(ValueError, '输出集合'):
                                gui.inspect(root / 'keys', 'keys', version=version)
                            copies[path] = candidate + tail
                            gui.write(path, copies[path])
                revised = earlier.replace(b'0.165.0-alpha', version.encode())
                keys.write_bytes(revised)
                with self.assertRaisesRegex(ValueError, '事件'):
                    gui.inspect(root / 'keys', 'keys', version=version)
                width = revised.replace(b'PASS', b'width-key:45->48->12\nPASS')
                keys.write_bytes(width)
                if not version.startswith('0.167.'):
                    with self.assertRaisesRegex(ValueError, '事件'):
                        gui.inspect(root / 'keys', 'keys', version=version)
                    event = b'current-land:95->96x80,60/51->60/50\n'
                    for invalid in (revised.replace(b'PASS', event + b'PASS'), width.replace(b'PASS', event * 2 + b'PASS'),
                                    width.replace(b'width-key:', event + b'width-key:')):
                        keys.write_bytes(invalid)
                        with self.assertRaisesRegex(ValueError, '事件'):
                            gui.inspect(root / 'keys', 'keys', version=version)
                    keys.write_bytes(width.replace(b'PASS', event + b'PASS'))
                if silk:
                    old = keys.read_bytes()
                    event = b'silk-place:125x40,70/12/9,defaults=16/64\n'
                    for invalid in (old, old.replace(b'PASS', event * 2 + b'PASS'), old.replace(b'width-key:', event + b'width-key:')):
                        keys.write_bytes(invalid)
                        with self.assertRaisesRegex(ValueError, '事件'):
                            gui.inspect(root / 'keys', 'keys', version=version)
                    keys.write_bytes(old.replace(b'PASS', event + b'PASS'))
                if pointer:
                    old = keys.read_bytes()
                    event = b'land-pointer:800,600+1300,800\n'
                    for invalid in (old, old.replace(b'PASS', event * 2 + b'PASS'), old.replace(b'silk-place:', event + b'silk-place:')):
                        keys.write_bytes(invalid)
                        with self.assertRaisesRegex(ValueError, '事件'):
                            gui.inspect(root / 'keys', 'keys', version=version)
                    keys.write_bytes(old.replace(b'PASS', event + b'PASS'))
                    board.write_bytes(placed.replace(b'800 600', b'795 595'))
                    with self.assertRaisesRegex(ValueError, '板图字节'):
                        gui.inspect(root / 'keys', 'keys', version=version)
                    board.write_bytes(placed)
                if silk_pointer:
                    old = keys.read_bytes()
                    event = b'silk-pointer:reject,450,400+900,400+1500,800/19\n'
                    for invalid in (old, old.replace(b'PASS', event * 2 + b'PASS'), old.replace(b'land-pointer:', event + b'land-pointer:')):
                        keys.write_bytes(invalid)
                        with self.assertRaisesRegex(ValueError, '事件'):
                            gui.inspect(root / 'keys', 'keys', version=version)
                    keys.write_bytes(old.replace(b'PASS', event + b'PASS'))
                    for path, original, wrong in ((final, result, result.replace(b'64 19', b'64 3')),
                                                  (undo, prefix + tail, result)):
                        path.write_bytes(wrong)
                        with self.assertRaisesRegex(ValueError, '板图字节'):
                            gui.inspect(root / 'keys', 'keys', version=version)
                        path.write_bytes(original)
                if move:
                    old = keys.read_bytes()
                    event = b'pointer-move:reject,fill=950,425+line=500,100,undo,redo,reopen\n'
                    for invalid in (old, old.replace(b'PASS', event * 2 + b'PASS'), old.replace(b'silk-pointer:', event + b'silk-pointer:')):
                        keys.write_bytes(invalid)
                        with self.assertRaisesRegex(ValueError, '事件'):
                            gui.inspect(root / 'keys', 'keys', version=version)
                    keys.write_bytes(old.replace(b'PASS', event + b'PASS'))
                    for path, content in moved.items():
                        path.write_bytes(result)
                        with self.assertRaisesRegex(ValueError, '板图字节'):
                            gui.inspect(root / 'keys', 'keys', version=version)
                        path.write_bytes(content)
                if restore:
                    old = keys.read_bytes()
                    event = b'mixed-restore:cancel,UE2->3,undo,redo,reopen\n'
                    for invalid in (old, old.replace(b'PASS', event * 2 + b'PASS'), old.replace(b'pointer-move:', event + b'pointer-move:')):
                        keys.write_bytes(invalid)
                        with self.assertRaisesRegex(ValueError, '事件'):
                            gui.inspect(root / 'keys', 'keys', version=version)
                    keys.write_bytes(old.replace(b'PASS', event + b'PASS'))
                    for path, content in recovered.items():
                        path.write_bytes(line)
                        with self.assertRaisesRegex(ValueError, '板图字节'):
                            gui.inspect(root / 'keys', 'keys', version=version)
                        path.write_bytes(content)
                if block:
                    old = keys.read_bytes()
                    event = b'mixed-block:12,reject,dy=50,undo,redo,reopen\n'
                    for invalid in (old, old.replace(b'PASS', event * 2 + b'PASS'), old.replace(b'mixed-restore:', event + b'mixed-restore:')):
                        keys.write_bytes(invalid)
                        with self.assertRaisesRegex(ValueError, '事件'):
                            gui.inspect(root / 'keys', 'keys', version=version)
                    keys.write_bytes(old.replace(b'PASS', event + b'PASS'))
                    for path, content in batch.items():
                        path.write_bytes(content.replace(b'96 80 1 30', b'96 80 1 31'))
                        with self.assertRaisesRegex(ValueError, '板图字节'):
                            gui.inspect(root / 'keys', 'keys', version=version)
                        path.write_bytes(content)
                if copying:
                    old = keys.read_bytes()
                    event = b'mixed-copy:pad+fill,reject,2x-225,repeat1,undo,redo,reopen\n'
                    for invalid in (old, old.replace(b'PASS', event * 2 + b'PASS'), old.replace(b'mixed-block:', event + b'mixed-block:')):
                        keys.write_bytes(invalid)
                        with self.assertRaisesRegex(ValueError, '事件'):
                            gui.inspect(root / 'keys', 'keys', version=version)
                    keys.write_bytes(old.replace(b'PASS', event + b'PASS'))
                    for path, content in copies.items():
                        path.write_bytes(content.replace(b'575 650', b'576 650'))
                        with self.assertRaisesRegex(ValueError, '板图字节'):
                            gui.inspect(root / 'keys', 'keys', version=version)
                        path.write_bytes(content)
                for enabled, event in ((identify, b'net-identify:canvas-key,no-source,seven-field-unknown,clear,readonly\n'),
                                       (route, b'route-preview:space,axis+45,grid,target,zero-write,reverse-reject,back,exact-complete\n'),
                                       (rules, b'route-rules:12mil,full-segment,legal,third-group-reject,back-corrected,readonly\n'),
                                       (pair, b'pad-pair:menu,key,follow,same-net-targets,reject-other,readonly,escape,focus,bytes\n')):
                    if enabled:
                        old = keys.read_bytes()
                        for invalid in (old, old.replace(b'PASS', event * 2 + b'PASS'),
                                        old.replace(b'mixed-copy:', event + b'mixed-copy:')):
                            keys.write_bytes(invalid)
                            with self.assertRaisesRegex(ValueError, '事件'):
                                gui.inspect(root / 'keys', 'keys', version=version)
                        keys.write_bytes(old.replace(b'PASS', event + b'PASS'))
                gui.inspect(root / 'keys', 'keys', version=version)
                if silk:
                    geometry.write_bytes(data.replace(b'70 9 12', b'70 1 12'))
                    with self.assertRaisesRegex(ValueError, '板图字节'):
                        gui.inspect(root / 'keys', 'keys', version=version)
                    geometry.unlink()
                if copying:
                    for path in copies:
                        path.unlink()
                if block:
                    for path in batch:
                        path.unlink()
                if restore:
                    for path in recovered:
                        path.unlink()
                if move:
                    for path in moved:
                        path.unlink()
                if silk_pointer:
                    final.unlink()
                    undo.unlink()
                if pointer:
                    board.unlink()
            keys.write_bytes(earlier)
            with self.assertRaisesRegex(ValueError, '外部摘要'):
                gui.audit('case', 'wrong')
            gui.write(root / 'keys/extra', b'')
            with self.assertRaisesRegex(ValueError, '输出集合'):
                gui.audit('case', receipt)
            (root / 'keys/extra').unlink()
            (root / 'move/cancel.pcb').write_bytes(b'changed')
            with self.assertRaisesRegex(ValueError, '板图字节'):
                gui.audit('case', receipt)
