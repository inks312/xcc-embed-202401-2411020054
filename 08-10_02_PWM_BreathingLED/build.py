from pathlib import Path
import subprocess
import shutil
import sys
variant = sys.argv[1] if len(sys.argv) > 1 else "base"
options = {"base": [], "arr": ["-DLAB3_PROFILE=ARR_TEST"], "fast": ["-DLAB3_PROFILE=FAST_BLINK"]}
if variant not in options: raise SystemExit("build.py [base|arr|fast]")
p = Path(__file__).resolve().parent
gcc = shutil.which("arm-none-eabi-gcc")
if not gcc:
    gcc = str(next(Path("C:/ST").rglob("arm-none-eabi-gcc.exe")))
tools = Path(gcc).parent
out = p / "Debug" if variant == "base" else p / "Variants" / variant
out.mkdir(exist_ok=True, parents=True)
flags = ["-mcpu=cortex-m4", "-mthumb", "-mfpu=fpv4-sp-d16", "-mfloat-abi=hard", "-g3", "-O0", "-ffunction-sections", "-fdata-sections", "-DUSE_HAL_DRIVER", "-DSTM32F407xx"]
for d in ["Core/Inc", "Drivers/STM32F4xx_HAL_Driver/Inc", "Drivers/CMSIS/Include", "Drivers/CMSIS/Device/ST/STM32F4xx/Include"]:
    flags += ["-I", str(p / d)]
flags += options[variant]
objects = []
startup = p / "Core/Startup"
if not startup.exists():
    startup = p / "Startup"
sources = list((p / "Core/Src").glob("*.c")) + list((p / "Drivers/STM32F4xx_HAL_Driver/Src").glob("*.c")) + list(startup.glob("*.s"))
for src in sources:
    obj = out / (src.stem + ".o")
    subprocess.run([gcc, *flags, "-Wall", "-Wextra", "-c", str(src), "-o", str(obj)], check=True)
    objects.append(str(obj))
elf = out / "实验三.elf"
subprocess.run([gcc, *flags, *objects, "-T", str(p / "STM32F407ZETX_FLASH.ld"), "--specs=nano.specs", "--specs=nosys.specs", "-Wl,--gc-sections", "-Wl,-Map=" + str(out / "实验三.map"), "-o", str(elf)], check=True)
for fmt, ext in [("ihex", "hex"), ("binary", "bin")]:
    subprocess.run([str(tools / "arm-none-eabi-objcopy.exe"), "-O", fmt, str(elf), str(out / ("实验三." + ext))], check=True)
subprocess.run([str(tools / "arm-none-eabi-size.exe"), str(elf)], check=True)
