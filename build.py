#!/usr/bin/env python3
import argparse
import os
from pathlib import Path
import subprocess
import zipfile


def add_file(archive, source, name, executable=False):
    entry = zipfile.ZipInfo(name)
    entry.create_system = 3
    entry.external_attr = (0o100755 if executable else 0o100644) << 16
    entry.compress_type = zipfile.ZIP_DEFLATED
    archive.writestr(entry, source.read_bytes())


def main():
    parser = argparse.ArgumentParser(description="Build the x86_64 Magisk Action demo.")
    parser.add_argument(
        "--ndk",
        type=Path,
        default=Path(os.environ.get("ANDROID_NDK_HOME", Path.home() / "Android/Sdk/ndk/magisk")),
        help="Android NDK directory (defaults to ANDROID_NDK_HOME or ~/Android/Sdk/ndk/magisk)",
    )
    args = parser.parse_args()
    compiler = args.ndk / "toolchains/llvm/prebuilt/linux-x86_64/bin/x86_64-linux-android26-clang"
    if not compiler.is_file():
        parser.error(f"Compiler not found: {compiler}. Pass --ndk or set ANDROID_NDK_HOME.")

    root = Path(__file__).resolve().parent
    output = root / "out"
    output.mkdir(exist_ok=True)
    binary = output / "demo"
    subprocess.run(
        [str(compiler), "-O2", "-Wall", "-Wextra", "-Werror", str(root / "demo.c"), "-o", str(binary)],
        check=True,
    )

    package = output / "action-input-demo.zip"
    with zipfile.ZipFile(package, "w") as archive:
        for name in ("module.prop", "action.sh", "customize.sh", "demo.c", "README.md"):
            add_file(archive, root / name, name, executable=name == "action.sh")
        add_file(archive, binary, "demo", executable=True)
        for name in ("update-binary", "updater-script"):
            add_file(
                archive,
                root / "installer" / name,
                "META-INF/com/google/android/" + name,
                executable=name == "update-binary",
            )
    print(package)


if __name__ == "__main__":
    main()
