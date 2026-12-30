"""从主工程独立核验或恢复已退役的评审、构建和驱动材料；现场原位检查须显式选择。"""
import argparse
import json
import os
from pathlib import Path
import shutil
import sys
import tempfile
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from build_archive import WORK
from history_audit import LOCAL, ROOT, sha, fingerprint
from pve_offline import check_root, plain, publish, require, walk
from qa_archives import archived_member
from qa_cache import COHORT
from qa_fixtures import isolated_priority

ARCHIVES = {
    'orca-retired-v1.zip': 'f2a5605fe84ac7c4f3780557f28dfa24a0bc32f312775c3710e027140bd039a9',
    'orca-reviews-v1.zip': 'a7b7b2608add2cd8f212fcfd98ee0bdf5e9dedbae9554fd5d70bee0af0874f4c',
}
LIVE = {
    'review-tools-20261210': '5b0db14702e9e5a282982cd64a0e4685bab7b3e1f1c40b10f1b0bf62b5d57041',
    'ex030-h2-runner-resume': '59a7842cd392c124637ae7f3bbe6a3a1af5c2b73a630d60207b71fc8656430c6',
}


def inventory(folder):
    check_root(folder)
    return {p.relative_to(folder).as_posix(): [plain(p), sha(p)] for p in walk(folder)}


def audit_site():
    path = LOCAL / f'priority-one/h2/readiness/cohort-{COHORT}.json'
    require(sha(path) == COHORT, 'H2 清单变化')
    files = json.loads(path.read_bytes())['files']
    require(len(files) == 147 and all(sha(Path(p)) == v for p, v in files.items()), 'H2 冻结文件变化')
    base = Path.home() / 'orca/workspaces/pt_renew'
    for name, pin in LIVE.items():
        rows = {'.local-analysis/' + k: v for k, v in inventory(base / name / '.local-analysis').items()}
        require(fingerprint(rows) == pin, f'现场专项原件变化：{name}')
        print(name, len(rows), '项')
    print('H2 冻结原件 147 项一致，未执行现场动作')


def unpack(archive, pin, folder):
    require(sha(archive) == pin, f'归档身份变化：{archive.name}')
    check_root(folder)
    with zipfile.ZipFile(archive) as z:
        index = json.loads(z.read('index.json'))
        items = index['stored']
        require(sorted(z.namelist()) == sorted(['index.json', *items]), '归档成员集合不符')
        expected = items.copy()
        sources = index.get('existing_in_main', {})
        for key, (name, size, value) in sources.items():
            require(key not in expected, '交付引用与归档成员重叠')
            expected[key] = [size, value]
        for key in expected:
            require('\\' not in key and ':' not in key and all(s not in ('', '.', '..') for s in key.split('/')),
                    '非工作树相对路径')
            path = folder / key
            path.parent.mkdir(parents=True, exist_ok=True)
            check_root(path.parent)
            source = archived_member(sources[key][0]) if key in sources else z.open(key)
            with source as src, path.open('xb') as stream:
                shutil.copyfileobj(src, stream)
            require([plain(path), sha(path)] == expected[key], '交付引用或归档成员字节不符')
    return expected


def restore(dest=None):
    check_root(WORK)
    require(shutil.disk_usage(WORK).free > 2**31 + 128 * 1024**2, '隔离恢复空间不足')
    require(dest is None or (dest == WORK / 'orca-restored' and not os.path.lexists(dest)), '拒绝覆盖或越界恢复')
    with tempfile.TemporaryDirectory(dir=WORK) as tmp:
        folder = Path(tmp) / 'trees'
        folder.mkdir()
        rows = {}
        for name, pin in ARCHIVES.items():
            rows.update(unpack(WORK / name, pin, folder))
        require(len(rows) == 724 and inventory(folder) == rows, '恢复后文件集合、长度或摘要不符')
        if dest is not None:
            publish(folder, dest)
        print('六棵退役树独立恢复核验通过：724 项（含主工程已有部署 10 项）')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=['drill', 'restore', 'site', 'inputs'])
    action = parser.parse_args().action
    if action == 'site':
        audit_site()
    elif action == 'inputs':
        from priority_windows import PINS
        with isolated_priority(WORK, PINS) as sample:
            print('不依赖 Orca 的离屏合成输入核验通过：', len(inventory(sample)))
    else:
        restore(WORK / 'orca-restored' if action == 'restore' else None)
