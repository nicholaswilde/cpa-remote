---
name: add-ir-device
description: Add or update IR device profiles and button keybindings in cpa-remote. Trigger: /add-ir-device, "add ir device", "add remote profile", "add ir codes".
---

# Add IR Device

Add or update IR device profiles, protocols, and keyboard bindings for `cpa-remote`.

## Files

- `include/ir_types.h`: `IrProtocol`, `IrCommand`, `Device` definitions.
- `include/devices.h`: device command arrays and `DEVICES[]` registry.
- `src/main.cpp`: `transmitCommand` protocol dispatch.

## Steps

1. Add or confirm protocol handling in `IrProtocol` (`include/ir_types.h`) and `transmitCommand` (`src/main.cpp`).
2. Define command array in `include/devices.h` and register entry in `DEVICES[]`.
3. Use `code = 0` for unimplemented/placeholder buttons so UI displays `<Label> (No Code)` without transmitting.
4. Respect Cardputer-Adv keyboard rules:
   - Printable chars (including `' '`) dispatch via `status.word` only (`status.space` duplicates `' '`).
   - Reserve `` '`' `` and `0x1B` for returning to launcher screen.
5. Verify build and static analysis:

```bash
task merge && task check
```

6. Stage changed files explicitly (`git add include/devices.h src/main.cpp`) and commit with Conventional Commits (`feat(ir): add <device> profile`, plus `Fixes #<number>` when closing an issue).
