# intelgigabit.device: handoff plan

Skeleton, transport and first review fixes written 2026-12-04. The repository is AmigaPorts/intelgigabit.device.

## Goal

One SANA-II driver for every Intel gigabit controller, so users do not have to
know their chip. It should replace i219.device once proven (that is the
AmigaPorts maintainers' call; ask before removing anything there).

## Rules

- MPL-2.0. No GPL code. BSD-licensed FreeBSD/OpenBSD code may be used with its
  notice kept and the source recorded in `SOURCES.md`.
- All PCI access through pcie.library. No emulator changes.
- ROM-able module: `ldscript.lds` forbids `.data` and `.bss`, so every table
  must be `static const`.
- Commit or push only when the maintainer asks. Public attribution uses the
  GitHub noreply address already set in this repo's git config.
- Report only what was actually run.

## State

`src/transport.c` is implemented and passes under QEMU on `e1000`, `e1000e` and `igb`
(see the README's testing section). All families use legacy descriptors except receive on
`INTEL_IGB`, which uses advanced one-buffer descriptors: QEMU's igb always writes back
that format. On families without a chipset PHY, auto-negotiation is restarted through
MDIC when there is no link at start; QEMU's igb has no link without this.

The controller is not reset. It is quiesced when a unit opens, before bus mastering is
enabled, and a `ColdReboot()` hook (`src/reset.c`) stops it and turns bus mastering off on
the way into a reboot. The build command is virtionet.device's.

## Testing

Test in QEMU on copies of the Workbench disk, never the original: boot with `-vga std`,
log to a file on disk, never write to `SER:`. The build also produces `SanaStress`; see the
comment at the top of `tests/sanastress.c`.

On this Emu68 setup `Run >file command` leaves the whole machine at about half speed, with or
without networking, and slows the pings roughly eightfold. Use `Run >NIL:` in test scripts.

`Avail FLUSH` never returns on this setup, even with no network driver loaded; use
`SanaStress <device> unload` to test expunge.

A guest reboot ends at Kickstart's insert-disk screen even without this driver, so reopening
the device after a reboot is untested.

## Not done

- Real hardware: nothing tried. The two chipset families cannot be tested in QEMU.
- MAC fallback through EERD when RAL0/RAH0 is not marked valid (open fails instead).
- Per-chip transmit errata that FreeBSD applies to the 82571/82572, 82574 and 80003ES2LAN
  (TARC bits, and the 80003ES2LAN's own inter-packet gap).
- Multicast hash filtering: the controller accepts all frames and the SANA-II layer filters.
- Fibre and SerDes variants are in the device table but have no link setup.
- Real 82575 to I211 hardware: PHY address 1 is assumed, and transmit still uses legacy
  descriptors there.
- 82542 and virtual functions are deliberately left out. The 82543 has no MDIC, so its PHY
  is not touched.
- Link changes are noticed by the once-a-second poll.
- Only `ColdReboot()` is hooked: not keyboard.device's reset handlers, and software that
  executes the `RESET` instruction itself bypasses the hook.
- TCP/IP stacks other than Roadshow 1.15.
- Jumbo frames, VLAN and checksum offload are out of scope.
