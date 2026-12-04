# intelgigabit.device

A SANA-II Ethernet driver for Intel gigabit controllers on AmigaOS 3.x, using
pcie.library. One driver is meant to cover the whole family: the 8254x PCI
cards, the 8257x/82583 PCI Express cards, chipset LAN from the 82566 to the
I219, and the 82575 to I211 server and desktop controllers.

Install `intelgigabit.device` in `DEVS:Networks/` and copy `NetInterfaces/IntelGigabit`
to `DEVS:NetInterfaces/` for DHCP. `IntelGigabitInfo` lists each Intel Ethernet
controller with its type, MAC address and link state when the driver is not running.
Build with the m68k-amigaos toolchain using `cmake -S . -B build` and
`cmake --build build`. See [sources and licensing](SOURCES.md).

In QEMU add, for example, `-device e1000,netdev=net0 -netdev user,id=net0`
(also `e1000e` and `igb`).

## Testing

| Controllers | Tested |
|---|---|
| 8254x PCI (QEMU `e1000`, `8086:100e`) | Emulation only |
| 8257x/82583 PCI Express (QEMU `e1000e`, `8086:10d3`) | Emulation only |
| 82575 to I211 (QEMU `igb`, `8086:10c9`) | Emulation only |
| Chipset LAN, 82566 to I218 | **Not tested** |
| I219-LM4 (`8086:15d7`) | HP EliteBook 840 G5, Emu68 x86_64 |

On the EliteBook, `intelgigabit.device` brought up the onboard I219-LM4
under Roadshow. DHCP assigned an address, and a 256 KiB SFTP upload and
download matched the original SHA-256 checksum.

On the negotiated 100 Mb/s link, three eight-second single-stream TCP tests
with SockBench measured a median of 93.2 Mb/s receive and 53.0 Mb/s transmit.

The emulated tests ran on Emu68 (q35, x86_64) under QEMU 10.0, on all three emulated
controllers:

- sana2loop's SanaInfo, SanaConform, SanaSend and SanaDump, with an ARP exchange with
  QEMU's gateway before and after closing the device.
- `SanaStress` (`tests/sanastress.c`): 600 pings of up to 1514-byte frames with every reply
  checked, across three offline/online cycles, and a check that pending reads complete in order.
- Expunging the driver and loading it again, with the `ColdReboot()` vector restored
  (tried on `e1000e`).
- `ColdReboot()` with the device still online: QEMU's trace shows bus mastering being turned
  off before the machine restarts.

With Roadshow 1.15, on all three: DHCP, pings of 56 and 1472 data bytes, a 32 MB HTTP
download and upload with matching SHA-256 sums, then `NetShutdown`, `AddNetInterface` and a
second matching download.

## Development

Written with the help of Claude (Anthropic), under review by the maintainer.
