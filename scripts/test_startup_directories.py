"""编译真实目录 helper，覆盖新建、已存在、文件占用与拒绝写入路径。"""

from pathlib import Path
import os
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def visual_studio_environment():
    """返回 (VS 安装目录, 已注入 cl.exe 所需环境变量的副本)。"""
    vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
    installation = Path(subprocess.check_output([
        str(vswhere), "-latest", "-products", "*",
        "-requires", "Microsoft.VisualStudio.Component.VC.Tools.x86.x64",
        "-property", "installationPath",
    ], text=True).strip())

    # 借 VsDevCmd 把 INCLUDE/LIB/LIBPATH 一次性导入当前环境
    setup = installation / "Common7/Tools/VsDevCmd.bat"
    output = subprocess.check_output(
        f'cmd.exe /d /s /c ""{setup}" -no_logo -arch=x64 >nul && set"',
        text=True, errors="replace",
    )
    environment = dict(os.environ)
    for line in output.splitlines():
        key, separator, value = line.partition("=")
        if separator and key:
            environment[key] = value
    return installation, environment


def version_key(compiler):
    """按数字版本排序，避免 "14.4" 与 "14.51" 之类的字符串比较选错工具链。"""
    return tuple(int(part) for part in compiler.parents[3].name.split("."))


def main():
    installation, environment = visual_studio_environment()
    compiler = max(
        (installation / "VC/Tools/MSVC").glob("*/bin/Hostx64/x64/cl.exe"),
        key=version_key,
    )

    with tempfile.TemporaryDirectory(prefix="cm-directory-tests-") as directory:
        temporary = Path(directory)
        sandbox = temporary / "sandbox"
        locked = sandbox / "locked"
        locked.mkdir(parents=True)
        account = os.environ["USERNAME"]

        # 拒绝当前用户写入该目录，验证 helper 的属性兜底分支（目录仍可读可用）
        subprocess.run(["icacls", str(locked), "/deny", f"{account}:(W)"],
                       check=True, stdout=subprocess.DEVNULL)
        try:
            subprocess.run([
                str(compiler), "/nologo", "/std:c++20", "/EHsc", "/utf-8", "/W4", "/WX", "/DUNICODE",
                "/I" + str(ROOT / "include"), str(ROOT / "scripts/tests/directory_test.cpp"),
                str(ROOT / "src/Utils.cpp"), "/Fedirectory_tests.exe",
                "/link", "winmm.lib",
            ], cwd=directory, env=environment, check=True, timeout=300)
            subprocess.run([str(temporary / "directory_tests.exe"), str(sandbox)],
                           check=True, timeout=10)
        finally:
            subprocess.run(["icacls", str(locked), "/remove:d", account],
                           check=False, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


if __name__ == "__main__":
    main()
