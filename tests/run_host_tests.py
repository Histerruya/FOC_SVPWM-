#!/usr/bin/env python3
"""在电脑上用 gcc/cc 测试真实 motor.c、as5600.c；不会连接或驱动电机。

运行：python3 tests/run_host_tests.py
依赖：Python 3、宿主机 GCC。可用 HOST_CC 环境变量选择编译器。
默认开启 UBSan；编译器不支持时可加 --no-sanitize。
临时头文件和本机可执行文件均放在系统临时目录，测试后自动删除。
"""
import argparse
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile


def checked_run(command):
    result = subprocess.run(command, text=True, capture_output=True)
    if result.stdout:
        print(result.stdout.strip())
    if result.stderr:
        print(result.stderr.strip())
    if result.returncode:
        raise SystemExit(result.returncode)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--no-sanitize", action="store_true")
    args = parser.parse_args()
    tests = Path(__file__).resolve().parent
    root = tests.parent
    compiler = shlex.split(os.environ.get("HOST_CC", "gcc"))
    flags = ["-std=c99", "-Wall", "-Wextra", "-Werror"]
    if not args.no_sanitize:
        flags += ["-fsanitize=undefined", "-fno-sanitize-recover=undefined"]
    flags += ["-I" + str(tests / "mock"), "-I" + str(root / "Board"),
              "-I" + str(root / "Core/Inc")]
    with tempfile.TemporaryDirectory(prefix="foc_host_tests_") as tmp:
        tmp = Path(tmp)
        for label, saved in [("calibrate", -1), ("saved_1234", 1234), ("saved_zero", 0)]:
            config_flags = ["-DMOTOR_SAVED_ZERO_RAW=%d" % saved]
            binary = tmp / label
            checked_run(compiler + flags + config_flags + [
                        str(root / "Board/motor.c"), str(root / "Board/voltage_foc.c"),
                        str(tests / "test_motor.c"),
                        "-lm", "-o", str(binary)])
            checked_run([str(binary)])
        binary = tmp / "math"
        checked_run(compiler + flags + [str(root / "Board/voltage_foc.c"),
                    str(tests / "test_voltage_foc.c"), "-lm", "-o", str(binary)])
        checked_run([str(binary)])
        binary = tmp / "as5600"
        checked_run(compiler + flags + [str(root / "Board/as5600.c"),
                    str(tests / "test_as5600.c"), "-o", str(binary)])
        checked_run([str(binary)])
    print("All host checks passed. These mocks do not replace on-board verification.")


if __name__ == "__main__":
    main()
