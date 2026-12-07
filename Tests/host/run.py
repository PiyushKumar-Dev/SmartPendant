"""Build fresh sanitizer binaries from actual firmware sources with HAL/RTOS stubs."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
TESTS = ROOT / "Tests/host"
BUILD = ROOT / "build/host-tests"
BUILD.mkdir(parents=True, exist_ok=True)
stage = Path(tempfile.mkdtemp(prefix="p1-", dir=BUILD))
compiler = os.environ.get("CXX", "/usr/bin/g++")

for stub in (TESTS / "stubs").glob("*.h"):
    shutil.copy(stub, stage)
for path in ["Application/Little-C.cpp", "Application/Little-C.h",
             "Application/GrblComm.cpp", "Application/GrblComm.h",
             "Application/FramedUart.cpp", "Application/FramedUart.h",
             "DevCore/Framework/Result.h", "DevCore/Interfaces/IUart.h",
             "DevCore/Math/Decimal32.h", "Application/Version.h"]:
    text = (ROOT / path).read_text()
    # Expose state to fault injection only in the isolated host build.
    if path.endswith("GrblComm.h"):
        text = text.replace("private:", "public:")
    (stage / Path(path).name).write_text(text)

flags = [compiler, "-std=c++17", "-g", "-O1", "-fno-omit-frame-pointer",
         "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-Wno-register", "-Wno-format",
         "-I", str(stage)]
sources = [str(stage / name) for name in ["Little-C.cpp", "GrblComm.cpp", "FramedUart.cpp"]]
# Compile the complete streaming timer against minimal UI/SD doubles; no
# streaming decisions are reimplemented in the harness.
sender = (ROOT / "Application/ProgramSender.cpp").read_text()
timer = sender[sender.index("Result ProgramSender::TimerExpired("):
               sender.index("Result ProgramSender::ProcessSpeedFeed(")]
(stage / "sender_timer.cpp").write_text('#include "sender.h"\n' + timer)
shutil.copy(TESTS / "sender.h", stage)
binary = stage / "regression"
subprocess.run(flags + sources + [str(stage / "sender_timer.cpp"), str(TESTS / "regression.cpp"),
                                  "-o", str(binary)], check=True)
env = dict(os.environ, ASAN_OPTIONS="detect_leaks=1", UBSAN_OPTIONS="halt_on_error=1")
subprocess.run([str(binary)], check=True, timeout=30, env=env)

# Settings storage: the real NVM.cpp over a simulated EEPROM with power loss
# and bus error injection. Own stage and own doubles: stubs/NVM.h used above
# replaces the class this test is about. NVM_SEED and NVM_SEEDS set the first
# seed and the number of seeds of the random part.
nvm_stage = stage / "nvm"
nvm_stage.mkdir()
for stub in (TESTS / "stubs_nvm").glob("*.h"):
    shutil.copy(stub, nvm_stage)
for path in ["Application/NVM.cpp", "Application/NVM.h", "Application/Version.h",
             "DevCore/Framework/Result.h", "DevCore/Math/Crc32.cpp", "DevCore/Math/Crc32.h"]:
    text = (ROOT / path).read_text()
    # The test resets NVM::data[] at every simulated power on
    if path.endswith("NVM.h"):
        text = text.replace("private:", "public:")
    (nvm_stage / Path(path).name).write_text(text)
nvm_binary = nvm_stage / "nvm"
subprocess.run(flags[:-2] + ["-I", str(nvm_stage), str(nvm_stage / "NVM.cpp"), str(nvm_stage / "Crc32.cpp"),
                             str(TESTS / "nvm.cpp"), "-o", str(nvm_binary)], check=True)
subprocess.run([str(nvm_binary), os.environ.get("NVM_SEED", "1"), os.environ.get("NVM_SEEDS", "3000")],
               check=True, timeout=600, env=env)

# USB CDC interface: the real UsbCdcUart.cpp over a simulated CDC class driver
# and host. Own stage and doubles(stubs_usb/), like the settings storage test.
usb_stage = stage / "usb"
usb_stage.mkdir()
for stub in (TESTS / "stubs_usb").glob("*.h"):
    shutil.copy(stub, usb_stage)
for path in ["Application/UsbCdcUart.cpp", "Application/UsbCdcUart.h",
             "DevCore/Framework/Result.h", "DevCore/Interfaces/IUart.h"]:
    shutil.copy(ROOT / path, usb_stage)
usb_binary = usb_stage / "usb_cdc_uart"
subprocess.run(flags[:-2] + ["-I", str(usb_stage), str(usb_stage / "UsbCdcUart.cpp"),
                             str(TESTS / "usb_cdc_uart.cpp"), "-o", str(usb_binary)], check=True)
subprocess.run([str(usb_binary)], check=True, timeout=60, env=env)

# Operator panel link codec: Application/PanelProtocol.h, shared with PanelMCU
# (plain C there). One test source, compiled as C11 like the panel firmware and
# as C++17 like the pendant, with warnings as errors. PANEL_SEED sets the seed.
panel_stage = stage / "panel"
panel_stage.mkdir()
shutil.copy(ROOT / "Application/PanelProtocol.h", panel_stage)
panel_flags = ["-g", "-O1", "-fno-omit-frame-pointer", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
               "-Wall", "-Wextra", "-Wpedantic", "-Wconversion", "-Wsign-conversion", "-Wshadow", "-Werror"]
c_compiler = os.environ.get("CC", "/usr/bin/gcc")
for name, language in [("c11", [c_compiler, "-std=c11", "-x", "c"]), ("cxx17", [compiler, "-std=c++17", "-x", "c++"])]:
    panel_binary = panel_stage / f"panel_protocol_{name}"
    subprocess.run(language + panel_flags + ["-I", str(panel_stage), str(TESTS / "panel_protocol.c"),
                                             "-o", str(panel_binary)], check=True)
    subprocess.run([str(panel_binary), os.environ.get("PANEL_SEED", "1")], check=True, timeout=60, env=env)

# Operator panel link state: the real PanelLinkCore.cpp(no RTOS, no HAL), C++17
# with the same strict flags. PANEL_SEED sets the seed of the random part.
for path in ["Application/PanelLinkCore.cpp", "Application/PanelLinkCore.h"]:
    shutil.copy(ROOT / path, panel_stage)
link_binary = panel_stage / "panel_link"
subprocess.run([compiler, "-std=c++17"] + panel_flags + ["-I", str(panel_stage), str(panel_stage / "PanelLinkCore.cpp"),
                                                         str(TESTS / "panel_link.cpp"), "-o", str(link_binary)], check=True)
subprocess.run([str(link_binary), os.environ.get("PANEL_SEED", "1")], check=True, timeout=120, env=env)

# Operator panel behaviour(docs/MODES.md, M5): the real PanelCtrl.cpp against a
# simulated grblHAL controller(no GrblComm), C++17, same strict flags.
for path in ["Application/PanelCtrl.cpp", "Application/PanelCtrl.h", "Application/IPanelMachine.h"]:
    shutil.copy(ROOT / path, panel_stage)
ctrl_binary = panel_stage / "panel_ctrl"
subprocess.run([compiler, "-std=c++17"] + panel_flags + ["-I", str(panel_stage), str(panel_stage / "PanelCtrl.cpp"),
                                                         str(TESTS / "panel_ctrl.cpp"), "-o", str(ctrl_binary)], check=True)
subprocess.run([str(ctrl_binary), os.environ.get("PANEL_SEED", "1")], check=True, timeout=300, env=env)

# Compare stock script output with the version before this fix batch. Override
# BASELINE_REF when rerunning after committing the fixes.
baseline_ref = os.environ.get("BASELINE_REF", "HEAD")
baseline = stage / "baseline"
baseline.mkdir()
for name in ["Little-C.cpp", "Little-C.h"]:
    content = subprocess.check_output(["git", "show", f"{baseline_ref}:Application/{name}"], cwd=ROOT)
    (baseline / name).write_bytes(content)
old_binary = baseline / "scripts"
new_binary = stage / "scripts"
common = [str(stage / "GrblComm.cpp"), str(stage / "FramedUart.cpp"), str(TESTS / "scripts.cpp")]
subprocess.run(flags[:-2] + ["-I", str(baseline), "-I", str(stage), str(baseline / "Little-C.cpp")] + common
               + ["-o", str(old_binary)], check=True)
subprocess.run(flags + [str(stage / "Little-C.cpp")] + common + ["-o", str(new_binary)], check=True)
for script in sorted((ROOT / "Scripts").iterdir()):
    if script.suffix not in [".ms", ".ls"]:
        continue
    old = subprocess.check_output([str(old_binary), str(script)], timeout=30, env=env)
    new = subprocess.check_output([str(new_binary), str(script)], timeout=30, env=env)
    assert old == new, f"Generated output changed: {script.name}"
    print(f"Unchanged script output: {script.name} ({len(new)} bytes)", flush=True)
print("All P1 host checks passed", flush=True)
