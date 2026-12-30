"""只使用合成工具消息验证回执边界。"""
import base64
import hashlib
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import qa_evidence as evidence


class EvidenceTests(unittest.TestCase):
    def setUp(self):
        self.commands = {'run': ['passed'], 'audit': ['verified']}
        self.shots = {evidence.ROOT / 'move/input.png': hashlib.sha256(b'move').hexdigest(),
                      evidence.ROOT / 'keys/input.png': hashlib.sha256(b'keys').hexdigest()}
        self.messages = [{'role': 'user'}]
        self.add('bash', {'command': 'run'}, {'type': 'text', 'text': 'passed'})
        self.add('bash', {'command': 'audit'}, {'type': 'text', 'text': 'verified'})
        for scene in ('move', 'keys'):
            self.add('read', {'path': scene + '/input.png'}, {'type': 'image', 'mimeType': 'image/png',
                     'data': base64.b64encode(scene.encode()).decode()})
        self.messages.append(self.assistant([], 'stop'))

    @staticmethod
    def assistant(content, reason):
        return dict(role='assistant', provider=evidence.MODEL[0], model=evidence.MODEL[1],
                    content=content, stopReason=reason)

    def add(self, name, args, result):
        key = str(len(self.messages))
        call = dict(type='toolCall', name=name, id=key, arguments=args)
        self.messages.append(self.assistant([call], 'toolUse'))
        self.messages.append(dict(role='toolResult', toolCallId=key, toolName=name, content=[result], isError=False))

    def check(self):
        evidence.returns(self.messages, self.commands, self.shots)

    def test_accept_complete_readbacks(self):
        self.check()

    def test_same_filename_different_scene(self):
        self.messages[8]['content'] = self.messages[6]['content']
        with self.assertRaisesRegex(ValueError, '截图与回执不符'):
            self.check()

    def test_text_is_not_an_image(self):
        self.messages[6]['content'] = [{'type': 'text', 'text': '已读'}]
        with self.assertRaisesRegex(ValueError, '全部截图'):
            self.check()

    def test_failed_or_unpaired_result(self):
        self.messages[2]['isError'] = True
        with self.assertRaisesRegex(ValueError, '失败返回'):
            self.check()
        self.messages.pop(2)
        with self.assertRaisesRegex(ValueError, '缺少返回'):
            self.check()

    def test_wrong_model_or_unfinished_turn(self):
        self.messages[3]['model'] = 'wrong'
        with self.assertRaisesRegex(ValueError, '模型变化'):
            self.check()
        self.messages.pop()
        with self.assertRaisesRegex(ValueError, '窗口不完整'):
            self.check()

    def test_wrong_order_or_wrong_result(self):
        self.messages[1:5] = self.messages[3:5] + self.messages[1:3]
        with self.assertRaisesRegex(ValueError, '顺序错误'):
            self.check()
        self.messages[2]['content'][0]['text'] = 'other'
        with self.assertRaisesRegex(ValueError, '预期结果'):
            self.check()
