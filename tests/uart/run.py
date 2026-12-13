import os
from pathlib import Path
import select
import subprocess
import sys
import tempfile


PAYLOAD = bytes((0, 0x7F, 0x80, 0xFF))
EXPECTED = b"ready" + PAYLOAD + b"done"


def check_cmsdk(elf):
    command = ["qemu-system-arm", "-M", "mps2-an385", "-display", "none",
               "-monitor", "none", "-serial", "stdio", "-kernel", elf]
    with subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE) as proc:
        try:
            output = bytearray()
            while len(output) < len(EXPECTED):
                if not select.select([proc.stdout], [], [], 3)[0]:
                    raise TimeoutError(f"CMSDK stopped at {output!r}")
                chunk = os.read(proc.stdout.fileno(), 64)
                if not chunk:
                    raise RuntimeError(f"QEMU exited at {output!r}")
                output.extend(chunk)
                if output == b"ready":
                    proc.stdin.write(PAYLOAD)
                    proc.stdin.flush()
        finally:
            proc.terminate()
    if output != EXPECTED:
        raise AssertionError(output)
    print("QEMU CMSDK:", bytes(output))


def check_easydma(elf, root):
    # Use just the CPU, memory and EasyDMA UART, without a network SVD download.
    board = root / "uart.repl"
    board.write_text('''nvic: IRQControllers.NVIC @ sysbus 0xE000E000
    -> cpu@0
cpu: CPU.CortexM @ sysbus
    cpuType: "cortex-m4"
    nvic: nvic
flash: Memory.MappedMemory @ sysbus 0x0
    size: 0x100000
ram: Memory.MappedMemory @ sysbus 0x20000000
    size: 0x40000
uart0: UART.NRF52840_UART @ sysbus 0x40002000
    easyDMA: true
    -> nvic@2
''')
    log = root / "uart.bin"
    script = root / "probe.resc"
    inject = "\n".join(f"uart0 WriteChar {b}" for b in PAYLOAD)
    script.write_text(f'''mach create
machine LoadPlatformDescription @{board}
sysbus LoadELF @{elf}
uart0 CreateFileBackend @{log}
emulation RunFor "0.005"
{inject}
emulation RunFor "0.005"
uart0 WriteChar 0x42
emulation RunFor "0.005"
uart0 WriteChar 0x43
emulation RunFor "0.005"
sysbus ReadDoubleWord 0x40002500
''')
    result = subprocess.run(["renode", "--disable-xwt", "--plain", "--console", "-e",
                             f"include @{script}; quit"], stdin=subprocess.DEVNULL,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=20,
                            env={**os.environ, "HOME": str(root), "XDG_CONFIG_HOME": str(root)})
    output = log.read_bytes() if log.exists() else None
    disabled = b"0x00000000" in result.stdout.splitlines()
    if result.returncode or output != b"ready" + PAYLOAD + b"canceldone" or not disabled:
        raise RuntimeError(f"EasyDMA returned {output!r}\n{result.stdout.decode(errors='replace')}")
    print("Renode nRF52840 EasyDMA:", output)


if __name__ == "__main__":
    check_cmsdk(sys.argv[1])
    with tempfile.TemporaryDirectory() as directory:
        check_easydma(Path(sys.argv[2]).resolve(), Path(directory))
