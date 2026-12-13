"""仅由已校验的本机上游文本生成独立只读校准候选；不下载、不启动、不修改安装。"""
from hashlib import sha256
from pathlib import Path


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
BASE = ROOT / '.local-analysis/acceptance-wave/ex030-orca'
TARGET = ROOT / 'build/ex030-cache/batch.exe'
UPSTREAM_SHA = 'd21c505f9912c08e6a4d55f8cd0b795633b7fb93b105aeef1bfa8ffee4d9afc2'
TARGET_SHA = '835ff58b9c0765b947147cce61e08a6a80626a25c539dec2065b59b522fbdf83'


def checked(path, expected):
    if path.resolve() != path or not path.is_file():
        raise ValueError(f'缺少普通文件或路径有重定向：{path}')
    data = path.read_bytes()
    if sha256(data).hexdigest() != expected:
        raise ValueError(f'摘要与本批不符：{path}')
    return data


def replace_once(text, source, new):
    if text.count(source) != 1:
        raise ValueError(f'上游锚点不唯一：{source}')
    return text.replace(source, new)


def generate():
    source = checked(BASE / 'upstream.ps1', UPSTREAM_SHA).decode('utf-8')
    checked(TARGET, TARGET_SHA)
    extension = (HERE / 'cache.ps1').read_text(encoding='utf-8')
    extension = replace_once(extension, '@@READER@@', (HERE / 'Node.cs').read_text(encoding='utf-8'))
    extension = replace_once(extension, '@@EXE@@', str(TARGET).replace("'", "''"))
    extension = replace_once(extension, '@@SHA@@', TARGET_SHA)
    # 限定查询入口，不替换官方权限、动作、截图、定位或格式化函数。
    header = 'function Invoke-OrcaOperation($Operation) {'
    source = replace_once(source, header, extension + '\n' + header + '\n    Assert-CalibrationRequest $Operation')
    start = '    $process = Find-OrcaProcess $Query\n    $handle = Resolve-OrcaTargetWindow $process $WindowId $WindowIndex'
    source = replace_once(source, start, start.replace('Find-OrcaProcess', 'Get-CalibrationProcess'))
    source = replace_once(source, '    $tree = Render-OrcaTree $walkRoot $windowFrame (Test-OrcaBrowserProcess $process)',
                          '    $tree = Read-CalibrationTree $process $handle $walkRoot $windowFrame')
    # 只读候选不宣称可发送动作或读取其它应用。
    source = replace_once(source, 'capabilities = Get-OrcaHandshake', 'capabilities = Get-CalibrationHandshake')
    return source.encode('utf-8-sig')


def main():
    data = generate()
    out = BASE / 'provider/runtime.ps1'
    if out.resolve() != out:
        raise ValueError('输出路径有重定向')
    out.parent.mkdir(exist_ok=True)
    if out.exists():
        checked(out, sha256(data).hexdigest())
    else:
        with out.open('xb') as f:
            f.write(data)
    print(f'只读候选：{out}，SHA-256：{sha256(data).hexdigest()}')


if __name__ == '__main__':
    main()
