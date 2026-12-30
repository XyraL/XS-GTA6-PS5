"""Builds a small mod for the PC from one C file, with the tools of LLVM and without anything from Windows.

    python3 base/tools/build_pc_mod.py menu/samples/pc-mod/vexx-test.c menu/samples/pc-mod/vexx-test.asi

What it needs from other libraries is declared in the file: IMPORT(KERNEL32, void, Sleep, (uint32_t milliseconds));
A target that ends in .inc becomes the bytes as text, for a test to include.
"""

import os
import re
import shutil
import subprocess
import sys
import tempfile


def tool(name):
    for candidate in (name, f"{name}-18", f"{name}-19", f"{name}-20"):
        if shutil.which(candidate):
            return candidate
    sys.exit(f"{name} is missing: install LLVM")


def write_bytes(source, target):
    with open(source, "rb") as file:
        data = file.read()
    rows = [", ".join(str(byte) for byte in data[i : i + 32]) for i in range(0, len(data), 32)]
    with open(target, "w", encoding="utf-8", newline="\n") as file:
        file.write("/* Made by base/tools/build_pc_mod.py */\n" + ",\n".join(rows) + "\n")


def main(source, target):
    with open(source, encoding="utf-8") as file:
        imports = re.findall(r"^IMPORT\((\w+), [^,]+, (\w+),", file.read(), re.MULTILINE)
    libraries = {}
    for library, name in imports:
        libraries.setdefault(library, []).append(name)
    with tempfile.TemporaryDirectory() as folder:
        made = []
        for library, names in libraries.items():
            definition = os.path.join(folder, f"{library}.def")
            with open(definition, "w", encoding="utf-8") as file:
                file.write(f"LIBRARY {library}.dll\nEXPORTS\n" + "".join(f"    {name}\n" for name in names))
            made.append(os.path.join(folder, f"{library}.lib"))
            subprocess.run([tool("llvm-dlltool"), "-m", "i386:x86-64", "-d", definition, "-l", made[-1]], check=True)
        code = os.path.join(folder, "mod.obj")
        made_mod = os.path.join(folder, "mod.dll")
        subprocess.run([tool("clang"), "--target=x86_64-pc-windows-msvc", "-std=c11", "-O2", "-Wall", "-Wextra",
                        "-ffreestanding", "-fno-stack-protector", "-mno-stack-arg-probe", "-c", source, "-o", code],
                       check=True)
        subprocess.run([tool("lld-link"), "/dll", "/entry:DllMain", "/nodefaultlib", "/noimplib", "/Brepro",
                        "/dynamicbase", f"/out:{made_mod}", code, *made], check=True)
        if target.endswith(".inc"):
            write_bytes(made_mod, target)
        else:
            shutil.copyfile(made_mod, target)
        print(f"{target}: {os.path.getsize(made_mod)} bytes of a mod")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2])
