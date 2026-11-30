# sigmastar-sdk

Pre-compiled SigmaStar Infinity6C MI kernel module and firmware payload, used to build
Thingino firmware for SigmaStar Infinity6C (SSC377 / SSC378) cameras.

> **Status: planning.** No binaries are pushed yet. This README states the intended
> contents and layout for maintainer review before the repo is populated.

## Contents (planned)

- `mi.ko` — the monolithic SigmaStar MI kernel module (per kernel release)
- sensor drivers (the `ms_cus_sensor` / `cus` modules)
- IQ binaries (`iqfile/`, the ISP tuning tables)
- VENC firmware and modparam files

The "1230" drop for kernel 5.10.61.

## Layout

By SoC family (family is the top-level key, matching the vendor drop):

```text
infinity6c/kmod-<kernel>-<drop>-<libc>-<gccver>/
```

e.g. `infinity6c/kmod-5.10.61-1230-uclibc-9.1.0/`. uClibc only — no per-libc
subdivision beyond the drop's own naming.

## Consumed by

`thingino-firmware` `package/sigmastar-sdk` — `SITE_METHOD = git`, `SITE` = this repo,
pinned by commit SHA.

## License & provenance

The repository packaging (this README and the layout) is **MIT** — see `LICENSE`.
The pre-compiled SigmaStar MI kernel module, drivers, IQ and firmware payload are
**vendor-proprietary**: collected from public sources (redistributed at
`johnchia/sigmastar-sdk`, pin `bdfbbdd67`), shared for development. SigmaStar grants
no public license for them; mind any licensing restrictions that apply to the vendor
binaries.
