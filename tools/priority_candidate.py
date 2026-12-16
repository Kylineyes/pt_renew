"""当前诊断与旧冻结的只读比较。不能派发、更新候选或签发资格。"""
from pathlib import Path

from h2_candidate import ROOT, SCOPES, git, identity, parse, pinned, read, require, scope, sha
from h2_ownership import compact

REFERENCE = '6100ef8ce42110247d00b9b7f946748401050240'
CURRENT = 'a5c85ac0670b4c9471e96cd63add90dbcba13762'
MANIFEST = '82aec28997fc244c41674afaa899d953c481c168e2d8e52076872ad3938b64d2'
FROZEN = '3df5a7d0f71ee4b2f3713b7110474ba654e4ea5de5f9aa804f0bf82efdbdf0a9'
CHANGED = {'src/ui/BoardCanvas.cpp', 'src/ui/BoardCanvas.h', 'src/ui/NetlistBrowser.cpp',
           'tests/NavigationTests.cpp', 'tests/NetlistTests.cpp'}


def difference(old, new, names):
    require(set(old) == set(new), '冻结和当前输入集合不同')
    delta = {n: {'before': old[n], 'after': new[n]} for n in sorted(old) if old[n] != new[n]}
    require(set(delta) == CHANGED == set(names), '落盘差异或 Git 差异超出已核对范围')
    return delta


def snapshot(exe, materials):
    # 旧链仍按自己的指定检出判定，不能把当前 Git 版本传给旧链冒充同批。
    base = ROOT/'.local-analysis/priority-one/h2'
    original = parse(pinned(base/'renew1/manifest.json', MANIFEST))
    frozen = parse(pinned(base/'readiness'/f'cohort-{FROZEN}.json', FROZEN))
    require(original['dispatch_allowed'] is False and frozen['dispatch_allowed'] is False
            and frozen['candidate'] == MANIFEST and original['inputs']['reference'] == REFERENCE,
            '冻结身份不符')
    require(len(frozen['files']) == 147, '冻结来源数量不符')
    for filename, digest in frozen['files'].items():
        path = Path(filename)
        require(path.resolve() == path, '冻结来源重定向')
        pinned(path, digest)
    current = scope(CURRENT)
    git('merge-base', '--is-ancestor', CURRENT, current['head'])
    for target in (current['head'], '--cached'):
        require(not git('diff', '--name-only', CURRENT, target, '--', *SCOPES), '提交或索引偏离当前基线')
    names = git('diff', '--name-only', REFERENCE, CURRENT, '--', *SCOPES).decode().splitlines()
    files = current['files']
    delta = difference(original['inputs']['files'], files, names)
    product = ROOT/'build/priority-one/product/pt-renew.exe'
    images = {p.name: identity(read(p)) for p in (product, exe, exe.with_name('observe.exe'))}
    return dict(schema='priority-current-v1', reference=REFERENCE, current=CURRENT,
                source_count=len(files), source_digest=sha(compact(files)), changes=delta,
                frozen=FROZEN, manifest=MANIFEST, frozen_files=len(frozen['files']),
                images=images, materials=materials, comparison=sha(read(Path(__file__))),
                dispatch_allowed=False, ready_for_live=False)


def verify(path, expected, exe, materials):
    require(path.resolve() == path and pinned(path, expected) == compact(snapshot(exe, materials)),
            '源码、冻结材料、诊断映像或比对报告发生变化')
