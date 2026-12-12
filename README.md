# sigmastar-sdk

The kernel side of the SigmaStar Infinity6C media stack, as Thingino builds it for Infinity6C (SSC37x) cameras: the vendor's prebuilt media module and its runtime files, and sensor drivers built from source. The userspace libraries are in [`sigmastar-lib`](https://github.com/thingino/sigmastar-lib).

## Contents

```text
infinity6c/
  kmod-5.10.61-1230-uclibc-9.1.0/   prebuilt modules: mi.ko, sensor_imx307_mipi.ko, sensor_imx335_mipi.ko
  iqfile/1230/                      the default ISP tuning (iqfile0.bin) and isp_api.xml
  venc_fw/1230/                     the video encoder firmware (chagall.bin)
  modparam/1230/                    mi.ko's module-parameter file
  sensor-iq/1230/                   per-sensor ISP tuning (imx335.bin)
  sensor-src/                       sensor drivers built from source, and their Makefile
```

Everything under `kmod-*`, `iqfile`, `venc_fw`, `modparam` and `sensor-iq` belongs to one release, "1230" (2024-12-30, Linux 5.10.61, uClibc, GCC 9.1.0). The firmware's `sigmastar-sdk` package installs it and keys every path by release.

## Building the sensor drivers

`sensor-src/` builds as an out-of-tree kernel module directory: one module per `sensor_*.c`. The framework headers the drivers include (`drv_ms_cus_sensor.h` and the rest) are not here. The firmware's `sigmastar-sensor-headers` package copies them into `sensor-src/include/` before the build. `cam_os_wrapper.h` comes from the kernel tree, named by `KSRC`. The firmware also adds the GC8613 and SC438HAI drivers as patches.

## Licences

- **Sensor drivers and the Makefile** in `sensor-src/`: GPL-2.0, written for this repository (see `LICENSE`).
- **Prebuilt modules and binary files** (`mi.ko`, the two prebuilt sensor modules, `chagall.bin`, `iqfile0.bin`, `isp_api.xml`, `modparam.json`, `imx335.bin`): SigmaStar's, redistributed as they are from the public [`johnchia/sigmastar-sdk`](https://github.com/johnchia/sigmastar-sdk) drop, which took them from a camera's shipped firmware, for use with that hardware. No licence from SigmaStar comes with them. See `infinity6c/PROVENANCE`.
