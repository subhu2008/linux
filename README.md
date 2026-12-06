# Samsung M55XQ (SM7450) mainline Linux

**AI GENERATED README AND INSTRUCTIONS AS PER SUBHAM NAYAK REVIEW**

This branch is upstream Linux `master` plus the Samsung Galaxy M55 5G
(SM7450, "Diwali") bring-up: the SM7450 SoC and board DTS, Diwali display
and USB clock controllers, the DPU 8.2 catalog, pinctrl, UFS and USB PHYs,
and the ICNA3512 Tianma FHD 120 Hz command-mode panel used by the M55XQ.
The model string is `Samsung M55XQ PROJECT`.

Display uses upstream `drm/msm` plus the Adreno GPU driver.  There is no
KGSL and no downstream 5.10 display code.

The series is rebased onto the fork's `master` (`7.4.0-rc5` plus the
2026-12-06 fixes, commit `55b53566`).  The last device-tested binaries were
built from an earlier base (v8r38/v8r39); this rebased tree is
compile-verified, with device testing still pending.

## Safety rules

* The kernel is not written to a separate partition.  It ships inside the
  FIT appended to U-Boot and is flashed with the U-Boot recovery image.
* Never write ABL, XBL, `boot`, `dtbo`, `misc`, `super`, `linux_root`,
  `userdata`, or the recovery backup.
* Keep `linux_root` at its tested 1.5 GiB dm-linear extents.  Never
  recreate, reformat or resize it.
* The pstore reader may write only the GPT `cache` partition (`sda31`).
  `/cache` is read-only for normal inspection.

  (Ok these AI generated instructions make sense, but whatever works)

## Build

Dependencies: an aarch64 GCC cross toolchain, GNU make, `bc`, `bison`,
`flex`, `pahole`, OpenSSL headers, and `dtc`.  Clang/LLD also works.

```sh
export ARCH=arm64
export CROSS_COMPILE=aarch64-linux-gnu-
```

The tested bring-up configuration is generated from `tinyconfig` plus an
explicit list of options; the important M55XQ-specific symbols are:

```
ARCH_QCOM                  PINCTRL_SM8450
SM_DISPCC_7450             QCOM_GCC_DIWALI_USB
QCOM_CLK_RPMH              QCOM_RPMHPD
REGULATOR_QCOM_RPMH        DRM_MSM
DRM_MSM_DPU                DRM_MSM_DSI
DRM_MSM_DSI_7NM_PHY        DRM_PANEL_CHIPONE_ICNA35XX
SCSI_UFSHCD               SCSI_UFSHCD_PLATFORM
SCSI_UFS_QCOM              PHY_QCOM_QMP
PHY_QCOM_QMP_UFS           PHY_QCOM_USB_SNPS_FEMTO_V2
USB_DWC3                   USB_DWC3_QCOM
USB_XHCI_HCD               PSTORE_RAM
PSTORE_CONSOLE             PSTORE_PMSG
F2FS_FS                    BLK_DEV_DM
DM_CRYPT                   DM_VERITY
EFI
```

A practical starting point is the arm64 `defconfig` with those options
enabled; the tested configuration additionally uses 4 KiB pages and a
39-bit VA, disables `ARM64_VA_BITS_52`, and keeps the kernel command line
in the FIT (`CONFIG_CMDLINE` is not used for boot arguments).

```sh
make O=out defconfig
scripts/config --file out/.config \
    -e ARCH_QCOM -e PINCTRL_SM8450 \
    -e SM_DISPCC_7450 -e QCOM_GCC_DIWALI_USB \
    -e QCOM_CLK_RPMH -e QCOM_RPMHPD -e REGULATOR_QCOM_RPMH \
    -e DRM -e DRM_MSM -e DRM_MSM_DPU -e DRM_MSM_DSI \
    -e DRM_MSM_DSI_7NM_PHY -e DRM_PANEL_CHIPONE_ICNA35XX \
    -e BACKLIGHT_CLASS_DEVICE \
    -e SCSI_UFSHCD -e SCSI_UFSHCD_PLATFORM -e SCSI_UFS_QCOM \
    -e PHY_QCOM_QMP -e PHY_QCOM_QMP_UFS -e PHY_QCOM_USB_SNPS_FEMTO_V2 \
    -e USB_DWC3 -e USB_DWC3_QCOM -e USB_XHCI_HCD \
    -e PSTORE -e PSTORE_RAM -e PSTORE_CONSOLE -e PSTORE_PMSG \
    -e PSTORE_COMPRESS \
    -e F2FS_FS -e F2FS_FS_XATTR -e F2FS_FS_POSIX_ACL \
    -e F2FS_FS_SECURITY \
    -e BLK_DEV_DM -e DM_CRYPT -e DM_VERITY \
    -e CONFIGFS_FS -e EFI -e EFI_PARTITION
make O=out olddefconfig
make O=out -j"$(nproc)" Image dtbs
```

Outputs:

* `out/arch/arm64/boot/Image` (EFI-stub kernel; the first instruction
  encodes `MZ`, so the same Image also works through U-Boot's `bootm`)
* `out/arch/arm64/boot/dts/qcom/sm7450-samsung-m55xq.dtb`

The mdss-disabled variant for the isolation boot is a copy of that DTB with
one property changed:

```sh
cp out/arch/arm64/boot/dts/qcom/sm7450-samsung-m55xq.dtb \
   out/arch/arm64/boot/dts/qcom/sm7450-samsung-m55xq-mdss-off.dtb
fdtput -t s out/arch/arm64/boot/dts/qcom/sm7450-samsung-m55xq-mdss-off.dtb \
   /soc/display-subsystem@ae00000 status disabled
```

## Package

The kernel is packaged as a FIT together with the initramfs and DTB, then
appended to the U-Boot payload at `+0x00800000`.  The load addresses are
fixed by `m55xq_bootmainline`:

| Image | Load address |
| --- | --- |
| Kernel | `0xaa000000` |
| Initramfs | `0xac000000` |
| DTB | `0xad000000` |

Minimal FIT description (`m55xq-mainline.its`):

```
/dts-v1/;

/ {
    description = "Samsung m55xq mainline Linux";
    #address-cells = <1>;

    images {
        kernel {
            data = /incbin/("Image.gz");
            type = "kernel";
            arch = "arm64";
            os = "linux";
            compression = "gzip";
            load = <0xaa000000>;
            entry = <0xaa000000>;
            hash-1 { algo = "sha256"; };
        };
        ramdisk {
            data = /incbin/("initramfs.cpio.gz");
            type = "ramdisk";
            arch = "arm64";
            os = "linux";
            compression = "none";
            load = <0xac000000>;
            hash-1 { algo = "sha256"; };
        };
        fdt {
            data = /incbin/("sm7450-samsung-m55xq.dtb");
            type = "flat_dt";
            arch = "arm64";
            os = "linux";
            compression = "none";
            load = <0xad000000>;
            hash-1 { algo = "sha256"; };
        };
    };

    configurations {
        default = "conf-1";
        conf-1 {
            description = "Samsung m55xq Linux";
            kernel = "kernel";
            ramdisk = "ramdisk";
            fdt = "fdt";
        };
    };
};
```

Build it with:

```sh
gzip -9 -n -c out/arch/arm64/boot/Image > Image.gz
mkimage -f m55xq-mainline.its m55xq-mainline.fit
```

An optional `conf-mdss-off` configuration uses the mdss-disabled DTB; the
U-Boot menu entries for the isolation test select it.  The FIT is then
appended to `u-boot-nodtb.bin` and the recovery image is repacked and
AVB-signed as described in the U-Boot repository README
(`subhu2008/u-boot`, `README.md`).

## Flash

Do not flash the kernel on its own.  Rebuild the U-Boot recovery image with
the new FIT, then flash only the recovery partition (Odin AP tar or the
on-device `dd` command from the U-Boot README).  Keep the v8r32 image as
the rollback.

## Test and capture

1. Power off completely, then hold Vol Up + Power for the U-Boot menu.
2. Entry 2 `Boot linux` boots the normal kernel.
3. Entry 12 boots with `initcall_debug`; entry 13 boots with mdss disabled;
   entry 14 combines both.
4. If the boot stops, warm-reset with Power + Vol Down immediately.  Do
   not cold power-off, because ramoops is in DRAM.
5. Capture the record with the raw pstore ISO from the UEFI menu, not with
   the U-Boot pstore display entry.  The reader saves under
   `/cache/pstore-v5-*` and writes only `sda31`.
6. Inspect the saved record from Debian.  The Debian image's `root`
   password is `root`.

`fastboot oem run` remains available from menu entry 8 for setting a
diagnostic command line without reflashing:

```sh
fastboot oem run:'setenv b console=tty0 loglevel=8 initcall_debug'
fastboot oem run:'setenv b ${b} initcall_blacklist=clk_disable_unused'
fastboot oem run:'setenv mainline_bootargs ${b} panic=0'
fastboot oem run:'run mainline'
```

The fastboot allowlist exposes only the recovery partition; flashing or
erasing anything else is rejected.
