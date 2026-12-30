# Research

Hardware notes, register maps, boot traces, and references.

## Files

- `device-notes.md` - per-card facts (PCI IDs, BARs, observations)
- `ga106-register-map.md` - GA106/RTX 3060 (10de:2504) public reference register map for driver bring-up

## What to record

- Exact GPU variant and PCI/subsystem IDs
- BAR layout and sizes
- Linux/Nouveau boot logs and traces for the same card
- Firmware components required by GA10x bring-up
- Register-level notes (with source/reference for each claim)

Keep notes factual and cite the source (lspci, Nouveau code, envytools, traces).
