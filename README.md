# sigmastar-sdk

The kernel side of the SigmaStar Infinity6C MI vendor stack, used to build Thingino
firmware for SigmaStar Infinity6C (SSC377 / SSC378) cameras. Userspace lives in
`sigmastar-lib`.

> **Status: planning.** No payload is pushed yet. This README states the intended
> contents and layout for maintainer review before the repo is populated.

## Contents (planned)

Mixed, like `thingino/ingenic-sdk` — prebuilt vendor binaries alongside source
compiled at build time:

- **Prebuilt MI kernel modules** — `mi.ko` and the per-module objects (proprietary),
  keyed by kernel release + drop + libc + gcc.
- **Sensor drivers (source)** — the SigmaStar `ms_cus_sensor` framework (`sensor-src/`),
  compiled at build time. `sensor_config.c` is **GPL-2.0+**; the SigmaStar sensor
  drivers themselves are `MODULE_LICENSE("Proprietary")`; the GC8613 driver is ours,
  **GPL-2.0**.
- **Runtime blobs** (per drop) — `iqfile/` (ISP tuning), `venc_fw/` (encoder firmware,
  e.g. `chagall.bin`), `modparam/`, `sensor-iq/` (per-sensor tuning).

The "1230" drop for kernel 5.10.61.

## Layout

Family-keyed, matching the vendor drop and the package `.mk`:

```text
infinity6c/
  kmod-<krel>-<drop>-<libc>-<gcc>/   # prebuilt MI modules
  sensor-src/                        # sensor framework (source)
  iqfile/<drop>/  venc_fw/<drop>/  modparam/<drop>/  sensor-iq/<drop>/
```

e.g. `infinity6c/kmod-5.10.61-1230-uclibc-9.1.0/`.

## Consumed by

`thingino-firmware` `package/sigmastar-sdk` — `SITE_METHOD = git`, `SITE` = this repo,
pinned by commit SHA.

## License & provenance

**GPL-2.0+** (see `LICENSE`) — the repo contains GPL source (the `ms_cus_sensor`
framework's `sensor_config.c`, GPL-2.0+; the GC8613 driver, GPL-2.0). The **prebuilt
MI kernel modules and the SigmaStar sensor drivers are vendor-proprietary**
(`MODULE_LICENSE("Proprietary")`), redistributed from public sources
(`johnchia/sigmastar-sdk`, pin `bdfbbdd67`); SigmaStar grants no public license for
those.
