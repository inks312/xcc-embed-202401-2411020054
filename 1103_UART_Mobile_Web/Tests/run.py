"""Compile the firmware logic natively and run it.

The production parser, clock, decoder, fonts, LCD renderer and telemetry sender
are compiled unchanged; only the panel and the UART are substituted, so the
tests exercise the same code that ships in the firmware.

    py Tests/run.py                 # auto-detect a host compiler
    py Tests/run.py --gcc gcc       # force native GCC
    py Tests/run.py --msvc          # force MSVC (cl.exe)
    py Tests/run.py --image out.ppm # keep the rendered LCD frame
"""
import argparse
from pathlib import Path
import shutil
import subprocess
import tempfile

TESTS = {
    "offline": ("clock_protocol", "dht_decode", "display", "font16", "font24", "telemetry"),
    "sensor_schedule": ("sensor", "dht_decode"),
}
VCVARS = [
    r"D:\VS\产品\VC\Auxiliary\Build\vcvars64.bat",
    r"C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat",
    r"C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat",
]


def find_vcvars():
    for path in VCVARS:
        if Path(path).is_file():
            return path
    return None


def run_gcc(gcc, name, files, project, exe, image):
    cmd = [gcc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-ITests/Mock", "-ICore/Inc",
           f"Tests/{name}.c", *(f"Core/Src/{file}.c" for file in files), "-o", str(exe)]
    subprocess.run(cmd, cwd=project, check=True)
    subprocess.run([str(exe), *([str(image)] if name == "offline" else [])], check=True)


def run_msvc(vcvars, name, files, project, exe, image, objdir):
    objdir.mkdir(parents=True, exist_ok=True)
    sources = [f"Tests/{name}.c", *(f"Core/Src/{file}.c" for file in files)]
    steps = ["chcp 65001>nul", f'call "{vcvars}" >nul']
    objects = []
    for src in sources:
        obj = objdir / (Path(src).stem + ".obj")
        objects.append(obj)
        steps.append(f'cl /nologo /c /std:c11 /W4 /D_CRT_SECURE_NO_WARNINGS /ITests\\Mock /ICore\\Inc '
                     f'{Path(src).as_posix().replace("/", "\\")} /Fo"{obj}"')
    steps.append('cl /nologo ' + " ".join(f'"{o}"' for o in objects) + f' /Fe"{exe}"')
    done = subprocess.run('cmd /c "' + " && ".join(steps) + '"', cwd=project,
                          capture_output=True, text=True, encoding="utf-8", errors="replace")
    for line in (done.stdout + done.stderr).splitlines():
        if line.strip():
            print(f"  {line}")
    if done.returncode:
        raise SystemExit(f"compilation of {name} failed")
    subprocess.run([str(exe), *([str(image)] if name == "offline" else [])], check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--gcc", help="path to a native gcc")
    parser.add_argument("--msvc", action="store_true", help="force MSVC")
    parser.add_argument("--image", type=Path, help="write the LCD framebuffer as a PPM")
    args = parser.parse_args()

    project = Path(__file__).resolve().parents[1]
    gcc = args.gcc or (None if args.msvc else shutil.which("gcc"))
    vcvars = None if gcc else find_vcvars()
    if not gcc and not vcvars:
        raise SystemExit("no host compiler: install gcc or run from a Visual Studio prompt")
    backend = "gcc" if gcc else "msvc"
    print(f"host compiler: {backend}")

    with tempfile.TemporaryDirectory(dir=project / "Tests") as tmp:
        for name, files in TESTS.items():
            print(f"== {name} ==")
            exe = Path(tmp) / (name + ".exe")
            image = (args.image or Path(tmp) / "panel.ppm").resolve()
            if gcc:
                run_gcc(gcc, name, files, project, exe, image)
            else:
                run_msvc(vcvars, name, files, project, exe, image, Path(tmp) / "obj")
        if args.image:
            print(f"panel image: {args.image.resolve()}")


if __name__ == "__main__":
    main()
