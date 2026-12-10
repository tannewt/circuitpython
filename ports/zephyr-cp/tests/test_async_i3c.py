# SPDX-FileCopyrightText: 2026 Adafruit Industries LLC
# SPDX-License-Identifier: MIT

"""async_i3c and the emulated LPS28DFW on native_sim."""

from pathlib import Path

import pytest
from perfetto.trace_processor import TraceProcessor

FROZEN = Path(__file__).resolve().parents[3] / "frozen"
ASYNCIO_LIB = {
    f"lib/asyncio/{path.name}": path.read_text()
    for path in (FROZEN / "Adafruit_CircuitPython_asyncio" / "asyncio").glob("*.py")
}
ASYNCIO_LIB["lib/adafruit_ticks.py"] = (
    FROZEN / "Adafruit_CircuitPython_Ticks" / "adafruit_ticks.py"
).read_text()

LPS28DFW_CODE = """\
import asyncio
import async_i3c
import microcontroller


async def main():
    i3c = async_i3c.Controller(microcontroller.pin.P_02, microcontroller.pin.P_03)
    async with i3c.lock:
        targets = await i3c.assign_dynamic_addresses()
        print("targets", len(targets))
        target = targets[0]
        address = target.dynamic_address
        print("address", hex(address))
        print("pid", hex(target.pid))

        who_am_i = bytearray(1)
        await i3c.writeto_then_readfrom(address, b"\\x0f", who_am_i)
        print("who am i", hex(who_am_i[0]))

        sample = bytearray(5)
        await i3c.writeto_then_readfrom(address, b"\\x28", sample)
        print("sample", sample.hex())

        # Check a writable register and the self-clearing software-reset bit.
        control = bytearray(1)
        await i3c.writeto(address, b"\\x10\\x47")
        await i3c.writeto_then_readfrom(address, b"\\x10", control)
        print("control", hex(control[0]))
        await i3c.writeto(address, b"\\x11\\x04")
        await i3c.writeto_then_readfrom(address, b"\\x10", control)
        print("after reset", hex(control[0]))

        bcr = bytearray(1)
        await i3c.ccc_readinto(0x8e, bcr, address=address)
        print("bcr", hex(bcr[0]))
    i3c.deinit()
    print("done")


asyncio.run(main())
"""


def _track_values(trace_file, track_name: str) -> list[int]:
    tp = TraceProcessor(file_path=str(trace_file))
    result = tp.query(
        f'''
        SELECT c.value
        FROM counter c
        JOIN track t ON c.track_id = t.id
        WHERE t.name = "{track_name}"
        ORDER BY c.ts
        '''
    )
    return [int(row.value) for row in result]


@pytest.mark.duration(15.0)
@pytest.mark.circuitpy_drive({"code.py": LPS28DFW_CODE, **ASYNCIO_LIB})
def test_async_i3c_lps28dfw(circuitpython):
    """Register access, CCCs and both digital trace tracks work."""
    circuitpython.wait_until_done()
    output = circuitpython.serial.all_output
    assert "targets 1" in output
    assert "address 0x5c" in output
    assert "pid 0x10428df0001" in output
    assert "who am i 0xb4" in output
    assert "sample 00803ec409" in output
    assert "control 0x47" in output
    assert "after reset 0x0" in output
    assert "bcr 0x0" in output
    assert "done" in output

    for track_name in ("i3c.scl", "i3c.sda"):
        values = _track_values(circuitpython.trace_file, track_name)
        assert values[0] == 1
        assert values[-1] == 1
        assert 0 in values
        assert 1 in values[1:]
