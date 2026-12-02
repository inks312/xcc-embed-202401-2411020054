"""Host-side build of the ClockMonitor firmware with the STM32CubeIDE toolchain.

CubeIDE builds the same sources through Debug/makefile; this script exists so the
firmware can be compiled and verified on a machine without the IDE GUI.
Outputs: Debug/ClockMonitor.elf, .hex, .bin, .map plus a size report.
"""
from pathlib import Path
import shutil
import subprocess
import sys

p = Path(__file__).resolve().parent
gcc = shutil.which("arm-none-eabi-gcc")
if not gcc:
    candidates = sorted(Path("C:/ST").rglob("arm-none-eabi-gcc.exe"))
    if not candidates:
        raise SystemExit("arm-none-eabi-gcc not found")
    gcc = str(candidates[-1])
tools = Path(gcc).parent

out = p / "Debug"
out.mkdir(parents=True, exist_ok=True)
objdir = out / "obj"
objdir.mkdir(exist_ok=True)

flags = ["-mcpu=cortex-m4", "-mthumb", "-mfpu=fpv4-sp-d16", "-mfloat-abi=hard",
         "-g3", "-O0", "-ffunction-sections", "-fdata-sections",
         "-DUSE_HAL_DRIVER", "-DSTM32F407xx"]
for d in ("Core/Inc", "Drivers/STM32F4xx_HAL_Driver/Inc",
          "Drivers/STM32F4xx_HAL_Driver/Inc/Legacy",
          "Drivers/CMSIS/Device/ST/STM32F4xx/Include", "Drivers/CMSIS/Include"):
    flags += ["-I", str(p / d)]

startup = p / "Core/Startup"
sources = (sorted((p / "Core/Src").glob("*.c"))
           + sorted((p / "Drivers/STM32F4xx_HAL_Driver/Src").glob("*.c"))
           + sorted(startup.glob("*.s")))

objects, failed = [], []
for src in sources:
    rel = src.relative_to(p).with_suffix("")
    obj = objdir / (str(rel).replace("/", "_").replace("\\", "_") + ".o")
    cmd = [gcc, *flags, "-Wall", "-c", str(src), "-o", str(obj)]
    done = subprocess.run(cmd, capture_output=True, text=True)
    if done.stdout.strip() or done.stderr.strip():
        print(f"[{src.relative_to(p)}]")
        print((done.stdout + done.stderr).strip())
    if done.returncode:
        failed.append(src.relative_to(p))
    objects.append(str(obj))
if failed:
    raise SystemExit("compile failed: " + ", ".join(map(str, failed)))

elf = out / "ClockMonitor.elf"
subprocess.run([gcc, *flags, *objects, "-T", str(p / "STM32F407ZETX_FLASH.ld"),
                "--specs=nano.specs", "--specs=nosys.specs", "-Wl,--gc-sections",
                "-Wl,-Map=" + str(out / "ClockMonitor.map"), "-o", str(elf)], check=True)
for fmt, ext in (("ihex", "hex"), ("binary", "bin")):
    subprocess.run([str(tools / "arm-none-eabi-objcopy.exe"), "-O", fmt, str(elf),
                    str(out / ("ClockMonitor." + ext))], check=True)
subprocess.run([str(tools / "arm-none-eabi-size.exe"), str(elf)], check=True)
print("built", elf)
