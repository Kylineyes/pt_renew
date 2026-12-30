"""只读统计本工作树的文件分配空间，硬链接按首次遇到的目录计入。"""
import argparse
from collections import Counter
import ctypes
from ctypes import wintypes
import json
import os
from pathlib import Path
import shutil
import stat

ROOT = Path(__file__).resolve().parents[1]
MIB = 1024**2


class FileStandardInfo(ctypes.Structure):
    _fields_ = [('allocation', ctypes.c_int64), ('size', ctypes.c_int64), ('links', wintypes.DWORD),
                ('deleting', ctypes.c_byte), ('directory', ctypes.c_byte)]


def windows_allocator():
    kernel = ctypes.WinDLL('kernel32', use_last_error=True)
    kernel.CreateFileW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD, wintypes.LPVOID,
                                   wintypes.DWORD, wintypes.DWORD, wintypes.HANDLE]
    kernel.CreateFileW.restype = wintypes.HANDLE
    kernel.GetFileInformationByHandleEx.argtypes = [wintypes.HANDLE, ctypes.c_int, wintypes.LPVOID, wintypes.DWORD]
    kernel.CloseHandle.argtypes = [wintypes.HANDLE]

    def allocation(path, _):
        # 只读文件属性、允许其它进程共享，打开重解析点本身而不是其目标。
        handle = kernel.CreateFileW(str(path), 0x80, 7, None, 3, 0x200000, None)
        if handle == wintypes.HANDLE(-1).value:
            raise ctypes.WinError(ctypes.get_last_error())
        try:
            info = FileStandardInfo()
            if not kernel.GetFileInformationByHandleEx(handle, 1, ctypes.byref(info), ctypes.sizeof(info)):
                raise ctypes.WinError(ctypes.get_last_error())
            if info.directory or info.deleting:
                raise OSError(f'扫描期间路径变化：{path}')
            return info.allocation
        finally:
            kernel.CloseHandle(handle)

    return allocation


def scan(root, depth=2):
    allocated = windows_allocator() if os.name == 'nt' else lambda _, s: s.st_blocks * 512
    totals = Counter()
    folders = Counter()
    seen = set()

    def visit(path):
        s = path.lstat()
        if stat.S_ISLNK(s.st_mode) or getattr(s, 'st_file_attributes', 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT:
            totals['跳过重解析点或链接'] += 1
        elif stat.S_ISDIR(s.st_mode):
            for child in sorted(path.iterdir()):
                visit(child)
        elif stat.S_ISREG(s.st_mode):
            key = (s.st_dev, s.st_ino)
            if not s.st_ino:
                raise OSError(f'无法识别文件身份：{path}')
            if key in seen:
                totals['重复硬链接'] += 1
                return
            seen.add(key)
            size = allocated(path, s)
            totals['分配字节'] += size
            totals['逻辑字节'] += s.st_size
            totals['文件数'] += 1
            parts = path.relative_to(root).parts
            if len(parts) == 1:
                folders['根文件'] += size
            for i in range(1, min(len(parts), depth + 1)):
                folders['/'.join(parts[:i])] += size
        else:
            totals['其它非常规文件'] += 1

    visit(root)
    return {'合计': dict(totals), '目录分配字节': dict(folders.most_common()), '所在卷可用字节': shutil.disk_usage(root).free}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--depth', type=int, choices=(1, 2, 3, 4), default=2, help='报告的目录层数')
    parser.add_argument('--json', action='store_true', help='输出完整统计，不写入工程')
    args = parser.parse_args()
    report = scan(ROOT, args.depth)
    if args.json:
        print(json.dumps(report, ensure_ascii=False, indent=2))
        return
    totals = report['合计']
    print('文件统计', totals)
    print(f"总分配 {totals.get('分配字节', 0) / MIB:.2f} MiB，卷可用 {report['所在卷可用字节'] / MIB:.2f} MiB")
    print('各目录含子目录，不重复相加；子目录仅列至少 30 MiB 的项。')
    for name, size in report['目录分配字节'].items():
        if '/' not in name or size >= 30 * MIB:
            print(f'{size / MIB:10.2f} MiB  {name}')


if __name__ == '__main__':
    main()
