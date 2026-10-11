#!/usr/bin/env bash
#
# ares (Redmi K40 Gaming / MT6893) 6.12 kernel build + module staging.
#
# The device is NON-GKI: it has boot(v2) + vendor and NO vendor_boot, no
# vendor_dlkm / system_dlkm.  xaga's packaging (magiskboot + mkbootimg ->
# vendor_boot ramdisk, dtbo.img, kernelsu) therefore does NOT apply here and
# has been dropped.  What this script does instead:
#
#   1. kernel config   gki_defconfig + mgk_64_k612_defconfig + vendor/ares.config
#   2. kernel Image    + Image.gz (gzip -n)
#   3. modules         in-tree (=m, refreshes Module.symvers) + out-of-tree
#                      (make M=) -> N x .ko
#   4. DTS             mt6893.dtb (SoC base) + ares.dtbo (board overlay)
#   5. stage           llvm-strip --strip-debug, install into the BOOT RAMDISK
#                      at lib/modules/, depmod, dependency-ordered modules.load
#   6. bootdir         copy Image.gz / mt6893.dtb / ares.dtbo into $BOOT_DIR and
#                      regenerate $BOOT_DIR/ramdisk.cpio so TIK5 repacks boot.img
#
# ---------------------------------------------------------------------------
# WHERE THE MODULES GO  (the important part)
# ---------------------------------------------------------------------------
# AOSP first-stage init loads kernel modules from exactly one place
# (system/core/init/first_stage_init.cpp, Android 12/13):
#
#     #define MODULE_BASE_DIR "/lib/modules"
#     bool LoadKernelModules(bool recovery, bool want_console, int& n) {
#         ...
#         std::unique_ptr<DIR,...> base_dir(opendir(MODULE_BASE_DIR), closedir);
#         if (!base_dir) {
#             LOG(INFO) << "Unable to open /lib/modules, skipping module loading.";
#             return true;
#         }
#         ...  /lib/modules/<maj>.<min>/modules.load      (if that dir exists)
#         ...  /lib/modules/modules.load                  (flat fallback)
#         ...  recovery: modules.load.recovery if present
#     }
#
# and it is called BEFORE the real partitions are mounted:
#
#     fsi.cpp:288   LoadKernelModules(...)
#     fsi.cpp:353   DoFirstStageMount(...)          <- /vendor gets mounted here
#
# so at load time "/" is still the ramdisk and /lib/modules is the ramdisk's.
#
# Verified against THIS device's own init binary:
#     $ strings boot/ramdisk/system/bin/init | grep -E 'lib/modules|modules.load'
#     /lib/modules            /lib/modules/
#     modules.load            modules.load.recovery
#     Unable to open /lib/modules, skipping module loading.
#
# => boot ramdisk /lib/modules is the only directory init reads, and it is
#    read earlier than anything reachable through /vendor.  Platform drivers
#    (clk-mt6893 / mtk-scpsys-mt6893 / devapc-mt6893 / pinctrl / mmqos /
#    cmdq / slbc) must be registered before the drivers that depend on them,
#    so this is where they belong.
#
# /vendor/lib/modules is the OTHER, later mechanism on this device: the ROM's
# own 9 modules (wlan/bt/gps/conninfra/fpsgo/met/sla/connfem) live there and
# are pulled in by explicit "insmod /vendor/lib/modules/*.ko" lines in
# vendor/etc/init/*.rc during second-stage init.  Installing there means
# repacking vendor.img (1.4 GB) -> super.img (6.3 GB) for every iteration; it
# is available via --vendor but is NOT the default.
#
# Cost of the default: boot.img is 128 MB and flashable on its own, so one
# iteration = one small flash, no super repack.
#
# NOTE: init's LoadListedModules() is STRICT when the first-stage console is
# disabled (user builds): one module that fails to load makes
# LoadKernelModules() return false -> LOG(FATAL) "Failed to load kernel
# modules".  Keep the list honest; a broken entry is a boot loop, not a
# warning.  Use --modules-only to iterate on the .ko set without touching
# the ramdisk.
#
# Usage: ./build.sh [--modules-only] [--no-clean] [--vendor]
#                   [--skip=KERNEL,DTS,STAGE,BOOTDIR,VENDOR]
#
# Overridable via env: K M OUT DEVICE BOOT_DIR LLVM_PREFIX JOBS
#                      KVER USE_CCACHE=1 CONSOLE_APPEND='console=ttyMT0,921600n1'
#
set -euo pipefail

# ---------------------------------------------------------------------------
# Paths (all overridable; defaults relative to this script's directory)
# ---------------------------------------------------------------------------
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
M="${M:-$SCRIPT_DIR/kernel_device_modules-6.12}"
OUT="${OUT:-$SCRIPT_DIR/out}"

# non-GKI device tree: TIK5's unpacked boot/ and vendor/ working dirs
DEVICE="${DEVICE:-/mnt/f/rom/TIK5/k40g}"
BOOT_DIR="${BOOT_DIR:-$DEVICE/boot}"          # boot.img unpacked by TIK5
RAMDISK_CPIO="${RAMDISK_CPIO:-$BOOT_DIR/ramdisk.cpio}"
VENDOR_MODULE_DIR="${VENDOR_MODULE_DIR:-$DEVICE/vendor/lib/modules}"
VENDOR_INIT_DIR="${VENDOR_INIT_DIR:-$DEVICE/vendor/etc/init}"

LLVM_PREFIX="${LLVM_PREFIX:-/root/aosp-clang}"   # AOSP clang (build.config.constants)
JOBS="${JOBS:-$(nproc)}"
KVER="${KVER:-6.12}"                             # major.minor of the K tree
CONSOLE_APPEND="${CONSOLE_APPEND:-}"             # e.g. console=ttyMT0,921600n1

MODULES_ONLY=0
SKIP_CLEAN=0
DO_VENDOR=0
SKIP=""
for arg in "$@"; do
    case "$arg" in
        --modules-only) MODULES_ONLY=1 ;;
        --no-clean)     SKIP_CLEAN=1 ;;
        --vendor)       DO_VENDOR=1 ;;
        --skip=*)       SKIP=",${arg#--skip=}," ;;   # normalized: ,STAGE,BOOTDIR,
        --help|-h)      sed -n '2,80p' "$0"; exit 0 ;;
        *) echo "unknown arg: $arg (try --help)" >&2; exit 2 ;;
    esac
done

DTS_DIR="$M/arch/arm64/boot/dts/mediatek"
WORK="$(mktemp -d /tmp/ares_build.XXXXXX)"

# ---------------------------------------------------------------------------
# Progress: every log() line carries [HH:MM:SS] + (N/7) step counter +
# cumulative T+mm:ss + per-step duration.  Progress bar only on a TTY.
# ---------------------------------------------------------------------------
BUILD_START_EPOCH="$(date +%s)"
BUILD_TOTAL_STEPS=7
BUILD_STEP_NUM=0
BUILD_STEP_EPOCH="$BUILD_START_EPOCH"

fmt_ts()  { date +%H:%M:%S; }
fmt_dur() {  # mm:ss / hNNm
    local s=$(( $1 % 60 )) m=$(( ($1 / 60) % 60 )) h=$(( $1 / 3600 ))
    if [ "$h" -gt 0 ]; then printf '%dh%02dm%02ds' "$h" "$m" "$s"
    else printf '%dm%02ds' "$m" "$s"; fi
}

log() {
    local now_epoch step_dur total_dur msg="$*" step_tag=""
    now_epoch="$(date +%s)"
    step_dur=$(( now_epoch - BUILD_STEP_EPOCH ))
    total_dur=$(( now_epoch - BUILD_START_EPOCH ))
    BUILD_STEP_EPOCH="$now_epoch"
    if [[ "$msg" =~ ^([0-9]+)[ab]?/ ]]; then
        BUILD_STEP_NUM="${BASH_REMATCH[1]}"
        step_tag=" ($BUILD_STEP_NUM/$BUILD_TOTAL_STEPS)"
    fi
    echo -e "\n\033[1;32m[$(fmt_ts)]$step_tag T+$(fmt_dur $total_dur) +$(fmt_dur $step_dur) === $msg ===\033[0m"
}

log_raw() { echo -e "\033[1;33m[$*]\033[0m"; }

progress_bar() {  # progress_bar <label> <cur> <total>; no-op when not a TTY
    [ -t 1 ] || return 0
    local label="$1" cur="$2" total="$3" pct filled bar
    [ "$total" -gt 0 ] || total=1
    pct=$(( cur * 100 / total ))
    filled=$(( pct / 2 ))
    bar=$(printf '%*s' "$filled" '' | tr ' ' '=')
    printf '\r\033[K\033[1;36m%s [%-50s] %3d%% (%d/%d)\033[0m' \
        "$label" "$bar" "$pct" "$cur" "$total"
}

progress_clear() { [ -t 1 ] && printf '\r\033[K'; return 0; }

skip() { [[ "$SKIP" == *,$1,* ]]; }

# ---------------------------------------------------------------------------
# Locate the OPPO/MTK 6.12 kernel source tree (K)
# ---------------------------------------------------------------------------
locate_kernel() {
    local candidates=()
    [ -n "${K:-}" ] && candidates+=("$K")
    candidates+=(
        "/root/mt6893_mainline/android_kernel_xiaomi_mt6893"   # ares K tree
        "$SCRIPT_DIR/android_kernel_xiaomi_mt6893"
        "$SCRIPT_DIR/../android_kernel_xiaomi_mt6893"
        "$SCRIPT_DIR/../../android_kernel_xiaomi_mt6893"
        "$SCRIPT_DIR/android_kernel_oddo_mt6895"
        "$SCRIPT_DIR/../android_kernel_oddo_mt6895"
    )
    local c
    for c in "${candidates[@]}"; do
        if [ -f "$c/arch/arm64/configs/gki_defconfig" ]; then
            echo "$c"; return 0
        fi
    done
    return 1
}

if K="$(locate_kernel)"; then
    log_raw "kernel source: $K"
else
    echo "6.12 kernel source not found automatically." >&2
    echo "Set K=<path> (expects arch/arm64/configs/gki_defconfig):" >&2
    read -r -p "K=" K
    [ -n "${K:-}" ] && [ -f "$K/arch/arm64/configs/gki_defconfig" ] || {
        echo "ERROR: invalid kernel path: ${K:-<empty>}" >&2; exit 1; }
fi

# ---------------------------------------------------------------------------
# Include dirs for the out-of-tree module build.  The two absolute
# /media/zhaoqing/... entries of the xaga script pointed at the original
# author's machine; they are rewritten to $M here.
# ---------------------------------------------------------------------------
INC="-I$M/drivers/gpu/mediatek/gpueb -I$M/drivers/misc/mediatek/blocktag -I$M -I$M/drivers -I$M/include -I$M/include/soc/mediatek -I$M/drivers/clk/mediatek -I$M/drivers/gpu/mediatek/gpufreq -I$M/drivers/gpu/mediatek/gpueb/include -I$M/drivers/gpu/mediatek/mt-plat -I$M/drivers/misc/mediatek/typec/tcpc/inc -I$M/drivers/misc/mediatek/mtk-interconnect -I$M/drivers/misc/mediatek/include -I$M/drivers/misc/mediatek/include/mt-plat -I$M/drivers/misc/mediatek/mminfra -I$M/drivers/misc/mediatek/power_throttling -I$M/drivers/misc/mediatek/dcm -I$M/drivers/misc/mediatek/dcm/include -I$M/drivers/misc/mediatek/mdpm -I$M/drivers/misc/mediatek/aee/mrdump -I$M/drivers/misc/mediatek/aee/aed -I$M/drivers/misc/mediatek/mcupm/include -I$M/drivers/misc/mediatek/pbm -I$M/drivers/misc/mediatek/sda/include -I$M/drivers/misc/mediatek/mdp -I$M/drivers/misc/mediatek/smi -I$M/drivers/misc/mediatek/mmdvfs -I$M/drivers/misc/mediatek/qos -I$M/drivers/misc/mediatek/mm_monitor -I$M/drivers/misc/mediatek/mmp -I$M/drivers/misc/mediatek/vcp/rv -I$M/drivers/misc/mediatek/vcp/rv_v2 -I$M/drivers/misc/mediatek/vcp/include -I$M/drivers/misc/mediatek/iommu -I$M/drivers/iommu/arm/arm-smmu-v3 -I$M/drivers/ufs -I$M/drivers/iommu -I$M/drivers/memory -I$M/drivers/usb/mtu3 -I$M/drivers/char/rpmb -I$M/drivers/char/rpmb/core -I$M/drivers/char/rpmb/drrpmb_gp/public -I$M/drivers/mmc/host -I$M/drivers/power/supply -I$M/drivers/tee/gud/700/MobiCoreDriver -I$M/drivers/tee/gud/700/MobiCoreDriver/public -I$M/drivers/dma-buf/heaps -I$M/drivers/media/platform/mtk-vcodec -I$M/drivers/gpu/drm/mediatek/dpc -I$M/drivers/gpu/mediatek/gpufreq/v2 -I$M/drivers/gpu/mediatek/gpufreq -I$K/drivers/devfreq -I$K/drivers/mmc/host -I$K/drivers/tty/serial/8250 -I$K/drivers/dma -I$K/drivers/ufs/host -I$K/drivers/ufs/core -I$K/drivers/usb/typec -I$K/kernel -I$K/include -I$M/drivers/misc/mediatek/slbc"

# ---------------------------------------------------------------------------
# Preflight
# ---------------------------------------------------------------------------
preflight() {
    local missing=()
    for t in bc bison flex cpio python3 gzip depmod; do
        command -v "$t" >/dev/null 2>&1 || missing+=("$t")
    done
    [ -x "$LLVM_PREFIX/bin/clang" ]  || missing+=("clang ($LLVM_PREFIX/bin/clang)")
    [ -x "$LLVM_PREFIX/bin/ld.lld" ] || missing+=("ld.lld ($LLVM_PREFIX/bin/ld.lld)")
    if [ ${#missing[@]} -gt 0 ]; then
        echo "ERROR: missing build tools: ${missing[*]}" >&2
        echo "  sudo apt-get install -y bc bison flex cpio python3 kmod" >&2
        echo "  clang: AOSP clang-r536225 under \$LLVM_PREFIX (default $LLVM_PREFIX)" >&2
        exit 1
    fi
    for p in "$K" "$M"; do
        [ -e "$p" ] || { echo "missing required path: $p" >&2; exit 1; }
    done
    [ -f "$M/certs/mtk_signing_key.pem" ] || { echo "missing $M/certs/mtk_signing_key.pem" >&2; exit 1; }
    [ -f "$M/arch/arm64/configs/vendor/ares.config" ] || {
        echo "missing $M/arch/arm64/configs/vendor/ares.config" >&2; exit 1; }
    if [ "$MODULES_ONLY" -eq 0 ] && ! skip STAGE; then
        [ -f "$RAMDISK_CPIO" ] || { echo "missing ramdisk: $RAMDISK_CPIO" >&2; exit 1; }
    fi
    export PATH="$LLVM_PREFIX/bin:$PATH"
    export KCONFIG_EXT_PREFIX="$M/"   # REQUIRED for every make (module symbols)
    export PYTHONPATH="$WORK"
    MAKE_CC=()
    if [ "${USE_CCACHE:-0}" -eq 1 ]; then
        command -v ccache >/dev/null 2>&1 || { echo "USE_CCACHE=1 but ccache not found" >&2; exit 1; }
        MAKE_CC=(CC="ccache clang" CXX="ccache clang++")
        log_raw "ccache enabled"
    fi
    log_raw "device:  $DEVICE"
    log_raw "ramdisk: $RAMDISK_CPIO"
    log_raw "modules -> ramdisk /lib/modules   (init's MODULE_BASE_DIR)"
}

# ---------------------------------------------------------------------------
# 1. Clean
# ---------------------------------------------------------------------------
clean() {
    log "1/7 clean $OUT + module tree artifacts"
    rm -rf "$OUT" && mkdir -p "$OUT"
    find "$M" \( -name '*.o' -o -name '*.ko' -o -name '*.cmd' -o -name '*.mod*' \
        -o -name 'modules.order' -o -name 'Module.symvers' -o -name '.tmp_versions' \) \
        -exec rm -rf {} + 2>/dev/null || true
}

# ---------------------------------------------------------------------------
# 2. Kernel config (gki + mgk + ares fragment)
# ---------------------------------------------------------------------------
config() {
    log "2/7 kernel config (gki_defconfig + mgk_64_k612 + vendor/ares.config)"
    ( cd "$K" && make "${MAKE_CC[@]}" O="$OUT" ARCH=arm64 LLVM=1 gki_defconfig > "$WORK/config1.log" 2>&1 )
    ( cd "$K" && KCONFIG_CONFIG="$OUT/.config" ./scripts/kconfig/merge_config.sh -m \
        "$OUT/.config" \
        "$M/arch/arm64/configs/mgk_64_k612_defconfig" \
        "$M/arch/arm64/configs/vendor/ares.config" > "$WORK/merge.log" 2>&1 )
    # merge_config -m is only-add, so everything that must be *disabled* has to
    # be fixed up by hand.  Same rationale as xaga (MT6893 is a Cortex-A78/A55
    # ARMv8.2 part with a 5.10-era LK/ATF: no pKVM-capable EL2, no AMU/MTE/SME).
    local sedargs=(
        -e 's|^CONFIG_KVM=y|# CONFIG_KVM is not set|'
        -e 's|kvm-arm.mode=protected ||'
        -e 's|^CONFIG_MTK_PKVM_MKP=m|# CONFIG_MTK_PKVM_MKP is not set|'
        -e 's|^CONFIG_MTK_PKVM_MTK_SMC_HANDLER=m|# CONFIG_MTK_PKVM_MTK_SMC_HANDLER is not set|'
        -e 's|^CONFIG_MTK_PKVM_TMEM=m|# CONFIG_MTK_PKVM_TMEM is not set|'
        -e 's|^CONFIG_MTK_PKVM_SMMU=m|# CONFIG_MTK_PKVM_SMMU is not set|'
        -e 's|^CONFIG_MTK_PKVM_ISP=m|# CONFIG_MTK_PKVM_ISP is not set|'
        -e 's|^CONFIG_MTK_PKVM_CMDQ=m|# CONFIG_MTK_PKVM_CMDQ is not set|'
        -e 's|^CONFIG_ARM64_AMU_EXTN=y|# CONFIG_ARM64_AMU_EXTN is not set|'
        -e 's|^CONFIG_ARM64_MTE=y|# CONFIG_ARM64_MTE is not set|'
        -e 's|^CONFIG_ARM64_EPAN=y|# CONFIG_ARM64_EPAN is not set|'
        -e 's|^CONFIG_ARM64_SME=y|# CONFIG_ARM64_SME is not set|'
        -e 's|^CONFIG_ARM64_BTI=y|# CONFIG_ARM64_BTI is not set|'
        -e 's|^CONFIG_ARM64_E0PD=y|# CONFIG_ARM64_E0PD is not set|'
        -e 's|^CONFIG_KASAN=y|# CONFIG_KASAN is not set|'
        -e 's|^CONFIG_KASAN_HW_TAGS=y|# CONFIG_KASAN_HW_TAGS is not set|'
        -e 's|^CONFIG_MTK_ECCI_DRIVER=m|# CONFIG_MTK_ECCI_DRIVER is not set|'
    )
    # optional console= for bringup (MTK UART); empty by default
    if [ -n "$CONSOLE_APPEND" ]; then
        sedargs+=( -e "s|^CONFIG_CMDLINE=\"\\(.*\\)\"\$|CONFIG_CMDLINE=\"\\1 $CONSOLE_APPEND\"|" )
    fi
    sed -i "${sedargs[@]}" "$OUT/.config"
    ( cd "$K" && make "${MAKE_CC[@]}" O="$OUT" ARCH=arm64 LLVM=1 olddefconfig > "$WORK/config2.log" 2>&1 )
    sed -i "s|^CONFIG_MODULE_SIG_KEY=.*|CONFIG_MODULE_SIG_KEY=\"$M/certs/mtk_signing_key.pem\"|" "$OUT/.config"

    # --- asserts: the ares switch must survive, the disables must have stuck ---
    grep -q '^CONFIG_ARES_PLATFORM=y' "$OUT/.config" \
        || { echo "ERROR: CONFIG_ARES_PLATFORM missing after merge (is it in ares.config?)" >&2; exit 1; }
    if grep -q 'kvm-arm.mode' "$OUT/.config"; then
        echo "ERROR: kvm-arm.mode still present after KVM disable" >&2; exit 1
    fi
    for sym in KVM AMU_EXTN MTE EPAN SME BTI E0PD KASAN; do
        if grep -q "^CONFIG_ARM64_${sym}=y" "$OUT/.config" || grep -q "^CONFIG_${sym}=y" "$OUT/.config"; then
            echo "ERROR: CONFIG_${sym} still enabled after disable" >&2; exit 1
        fi
    done
    log_raw "ares platform switch: $(grep '^CONFIG_ARES_PLATFORM=' "$OUT/.config")"
}

# ---------------------------------------------------------------------------
# 3. Kernel Image + Image.gz
# ---------------------------------------------------------------------------
kernel() {
    log "3/7 kernel Image + Image.gz"
    ( cd "$K" && make "${MAKE_CC[@]}" O="$OUT" ARCH=arm64 LLVM=1 -j"$JOBS" Image > "$WORK/kernel.log" 2>&1 )
    gzip -n -c "$OUT/arch/arm64/boot/Image" > "$OUT/arch/arm64/boot/Image.gz"
    ls -la "$OUT/arch/arm64/boot/Image.gz"
}

# ---------------------------------------------------------------------------
# 4. Modules: in-tree (Module.symvers) + out-of-tree N x .ko
# ---------------------------------------------------------------------------
modules() {
    log "4/7 in-tree modules (refreshes Module.symvers)"
    ( cd "$K" && make "${MAKE_CC[@]}" O="$OUT" ARCH=arm64 LLVM=1 -j"$JOBS" modules > "$WORK/inmod.log" 2>&1 )

    log "4b/7 out-of-tree modules (make M=, KBUILD_MODPOST_WARN=1)"
    local args=( -C "$K" O="$OUT" ARCH=arm64 LLVM=1 KCONFIG_EXT_PREFIX="$M/" M="$M"
                 DEVICE_MODULES_PATH="$M" DEVCIE_MODULES_INCLUDE="$INC"
                 KBUILD_MODPOST_WARN=1 -j"$JOBS" modules )
    if [ -t 1 ]; then
        make "${args[@]}" > "$WORK/ootmod.log" 2>&1 &
        local MPID=$! MCUR
        while kill -0 "$MPID" 2>/dev/null; do
            MCUR="$(find "$M" -name '*.ko' | wc -l)"
            printf '\r\033[K\033[1;36mOOT modules built: %s\033[0m' "$MCUR"
            sleep 2
        done
        wait "$MPID"
        progress_clear
    else
        make "${args[@]}" > "$WORK/ootmod.log" 2>&1
    fi
    NKO="$(find "$M" -name '*.ko' | wc -l)"
    # xaga hard-coded "-eq 200"; the count is a property of the config, so
    # assert only that something was produced and print the real number.
    [ "$NKO" -gt 0 ] || { echo "ERROR: no .ko produced (see $WORK/ootmod.log)" >&2; exit 1; }
    log_raw "out-of-tree modules: $NKO x .ko"
}

# ---------------------------------------------------------------------------
# 5. DTS: SoC base + board overlay, fdtoverlay sanity check
# ---------------------------------------------------------------------------
dtc_cpp() {  # dtc_cpp <in.dts> <out.dtb>
    cpp -nostdinc -I"$M/include" -I"$K/include" \
        -I"$M/arch/arm64/boot/dts" -I"$K/arch/arm64/boot/dts" -I. \
        -undef -D__DTS__ -x assembler-with-cpp "$1" 2>/dev/null \
    | "$OUT/scripts/dtc/dtc" -@ -I dts -O dtb -o "$2" -
}

dts() {
    log "5/7 DTS: mt6893.dtb (SoC base) + ares.dtbo (board overlay)"
    mkdir -p "$WORK/dts" "$OUT/dts"
    dtc_cpp "$DTS_DIR/mt6893.dts" "$WORK/dts/mt6893.dtb"
    dtc_cpp "$DTS_DIR/ares.dts"   "$WORK/dts/ares.dtbo"
    "$OUT/scripts/dtc/fdtoverlay" -i "$WORK/dts/mt6893.dtb" "$WORK/dts/ares.dtbo" \
        -o "$WORK/dts/apply_ares.dtb" 2>&1 \
        || { echo "ERROR: fdtoverlay ares failed" >&2; exit 1; }
    cp "$WORK/dts/mt6893.dtb" "$WORK/dts/ares.dtbo" "$OUT/dts/"
    ls -la "$WORK/dts/"
}

# ---------------------------------------------------------------------------
# 6. Stage: install the .ko into the BOOT RAMDISK's /lib/modules
# ---------------------------------------------------------------------------
# The ramdisk is extracted *inside WSL* (ext4) rather than edited on the
# DrvFs mount: cpio restores modes/owners from the archive, and repacking
# from an ext4 dir preserves them.  Editing /mnt/f directly would flatten
# every mode to the DrvFs default and produce a ramdisk that no longer boots.
stage() {
    log "6/7 stage .ko -> boot ramdisk /lib/modules"
    local RD="$WORK/ramdisk"
    rm -rf "$RD"; mkdir -p "$RD"
    ( cd "$RD" && cpio -idm --no-absolute-filenames --quiet < "$RAMDISK_CPIO" )
    log_raw "ramdisk extracted: $(find "$RD" -mindepth 1 | wc -l) entries"

    local MODDIR="$RD/lib/modules"
    mkdir -p "$MODDIR"
    # 6a0. start from a clean slate: a module that disappeared from the build
    #      must disappear from the ramdisk too, otherwise depmod picks the
    #      stale .ko up again and modules.load keeps listing it.
    rm -f "$MODDIR"/*.ko "$MODDIR"/modules.* 2>/dev/null || true
    rm -rf "$MODDIR/$KVER"
    # 6a. out-of-tree modules
    find "$M" -name '*.ko' -exec cp -f {} "$MODDIR/" \;
    # 6b. in-tree =m modules that mediatek-drm needs (not inside Image)
    local extra
    for extra in \
        "$OUT/drivers/gpu/drm/display/drm_display_helper.ko" \
        "$OUT/drivers/gpu/drm/drm_dma_helper.ko" \
        "$OUT/drivers/iio/buffer/industrialio-triggered-buffer.ko" \
        "$OUT/drivers/iio/buffer/kfifo_buf.ko" ; do
        [ -f "$extra" ] && cp -f "$extra" "$MODDIR/" || true
    done
    # 6c. drop DWARF (official vendor modules ship stripped; 130MB -> ~25MB).
    #     keep .symtab + __ksymtab so modinfo/depmod/insmod still work.
    find "$MODDIR" -name '*.ko' -exec "$LLVM_PREFIX/bin/llvm-strip" --strip-debug {} +
    log_raw "modules staged: $(find "$MODDIR" -maxdepth 1 -name '*.ko' | wc -l) x .ko, $(du -sh "$MODDIR" | cut -f1)"

    # 6d. depmod in a temp version dir, then flatten the metadata
    local VER="$KVER"
    ( cd "$MODDIR"
      rm -rf "$VER"; mkdir -p "$VER" && cp *.ko "$VER/"
      depmod -b "$RD" "$VER" 2>/dev/null || true
      for f in modules.dep modules.alias modules.softdep modules.symbols modules.builtin modules.devname; do
          [ -f "$VER/$f" ] && cp -f "$VER/$f" .
      done
      sed -i "s|$VER/||g" modules.dep
      rm -rf "$VER" )

    # 6e. inject DT pseudo-dependencies depmod cannot see (same class of bug as
    #     xaga: mediatek-drm has no *symbol* dep on iommu/scpsys/smi, but
    #     dispsys_config's DT deps need them registered first).  Guarded so it
    #     is a no-op if a module is absent.
    python3 - "$MODDIR/modules.dep" <<'PYEOF'
import sys, os
p = sys.argv[1]
here = os.path.dirname(p)
rules = {
    'mediatek-drm.ko':      ['mtk_iommu.ko', 'mtk-scpsys-mt6893.ko', 'mtk-smi.ko'],
    'extcon-mtk-usb.ko':    ['tcpc_class.ko'],
}
lines = open(p).readlines()
out = []
for line in lines:
    key = line.split(':', 1)[0]
    if key in rules:
        deps = line.rstrip('\n').split(':', 1)[1]
        have = set(deps.split())
        add = [d for d in rules[key]
               if d not in have and os.path.exists(os.path.join(here, d))]
        if add:
            line = line.rstrip('\n') + (' ' if deps else '') + ' '.join(add) + '\n'
    out.append(line)
open(p, 'w').writelines(out)
PYEOF

    # 6f. dependency-ordered modules.load (Kahn topological sort over
    #     modules.dep).  init feeds this list straight to libmodprobe, so
    #     alphabetical order would break e.g. cache-parity before mrdump.
    python3 - "$MODDIR/modules.dep" > "$MODDIR/modules.load" <<'PYEOF'
import sys
deps = {}
for line in open(sys.argv[1]):
    if ':' not in line:
        continue
    mod, rest = line.split(':', 1)
    mod = mod.strip()
    if mod.endswith('.ko'):
        mod = mod[:-3]
    deps[mod] = [x.strip()[:-3] if x.strip().endswith('.ko') else x.strip()
                 for x in rest.split() if x.strip()]
order, remaining = [], set(deps)
while remaining:
    ready = sorted(m for m in remaining if not (set(deps[m]) & remaining))
    if not ready:
        ready = sorted(remaining)          # cycle: emit as-is, don't hang
    order += ready
    remaining -= set(ready)
sys.stdout.write('\n'.join(order) + '\n')
PYEOF

    # 6g. xhci-mtk-hcd-v2 must insmod before mtu3 (mtu3's probe reads the xhci
    #     child's dev.driver synchronously); there is no symbol dep between
    #     them so the topological sort puts mtu3 first alphabetically.
    python3 - "$MODDIR/modules.load" <<'PYEOF'
import sys
p = sys.argv[1]
mods = [l.strip() for l in open(p) if l.strip()]
for before, after in (('xhci-mtk-hcd-v2', 'mtu3'),):
    if before not in mods or after not in mods:
        continue
    mods.remove(before)
    mods.insert(mods.index(after), before)
open(p, 'w').write('\n'.join(mods) + '\n')
PYEOF
    # recovery reads modules.load.recovery, not modules.load
    cp -f "$MODDIR/modules.load" "$MODDIR/modules.load.recovery"

    log_raw "modules.load: $(wc -l < "$MODDIR/modules.load") entries (first 8: $(head -8 "$MODDIR/modules.load" | tr '\n' ' '))"

    # 6h. repack.  Names are stored without a leading "./" to match the
    #     original archive (its first entry is "acct", not "./acct").
    ( cd "$RD" && find . -mindepth 1 -printf '%P\n' | cpio -o -H newc --quiet ) > "$WORK/ramdisk_new.cpio"
    local new_sz old_sz
    new_sz=$(stat -c %s "$WORK/ramdisk_new.cpio")
    old_sz=$(stat -c %s "$RAMDISK_CPIO")
    log_raw "ramdisk.cpio: $old_sz -> $new_sz bytes"
    [ "$new_sz" -gt "$old_sz" ] || log_raw "WARNING: new ramdisk is not larger; modules may be missing"

    # keep the previous archive, then install the new one
    [ -f "$RAMDISK_CPIO.bak" ] || cp -f "$RAMDISK_CPIO" "$RAMDISK_CPIO.bak"
    cp -f "$WORK/ramdisk_new.cpio" "$RAMDISK_CPIO"

    # 6i. mirror the .ko into the on-disk ramdisk/ dir as well, so the modules
    #     are visible/editable from Windows and stay in sync if TIK5 repacks
    #     from the directory instead of the archive.
    mkdir -p "$BOOT_DIR/ramdisk/lib/modules"
    rm -f "$BOOT_DIR/ramdisk/lib/modules"/*.ko "$BOOT_DIR/ramdisk/lib/modules"/modules.* 2>/dev/null || true
    find "$MODDIR" -maxdepth 1 -name '*.ko' -exec cp -f {} "$BOOT_DIR/ramdisk/lib/modules/" \;
    for f in modules.dep modules.alias modules.softdep modules.symbols modules.load modules.load.recovery; do
        [ -f "$MODDIR/$f" ] && cp -f "$MODDIR/$f" "$BOOT_DIR/ramdisk/lib/modules/" || true
    done
    log_raw "mirrored to $BOOT_DIR/ramdisk/lib/modules"
}

# ---------------------------------------------------------------------------
# 7. bootdir: hand the kernel + dtb + ramdisk.cpio back to TIK5
# ---------------------------------------------------------------------------
bootdir() {
    log "7/7 update $BOOT_DIR (kernel / dtb / kernel_dtb) for TIK5"
    # TIK5's boot/ holds the *uncompressed* arm64 Image (its first word is the
    # "b stext" branch, not 1f8b) - TIK5 gzips it itself when it packs boot.img.
    # So hand it Image, not Image.gz.
    cp -f "$OUT/arch/arm64/boot/Image" "$BOOT_DIR/kernel"
    cp -f "$WORK/dts/mt6893.dtb" "$BOOT_DIR/dtb"          # SoC base DTB
    cp -f "$WORK/dts/ares.dtbo"  "$BOOT_DIR/kernel_dtb"   # ARES board overlay
    ls -la "$BOOT_DIR/kernel" "$BOOT_DIR/dtb" "$BOOT_DIR/kernel_dtb" "$BOOT_DIR/ramdisk.cpio"
    log_raw "repack boot.img with TIK5, then flash boot only."
}

# ---------------------------------------------------------------------------
# Optional: vendor partition route (needs super repack)
# ---------------------------------------------------------------------------
vendor() {
    log "V/7 vendor: install .ko -> $VENDOR_MODULE_DIR + trigger rc"
    mkdir -p "$VENDOR_MODULE_DIR"
    find "$WORK/ramdisk/lib/modules" -maxdepth 1 -name '*.ko' -exec cp -f {} "$VENDOR_MODULE_DIR/" \;
    for f in modules.dep modules.alias modules.softdep modules.symbols modules.load; do
        [ -f "$WORK/ramdisk/lib/modules/$f" ] && cp -f "$WORK/ramdisk/lib/modules/$f" "$VENDOR_MODULE_DIR/" || true
    done
    # MTK's own loader: init.insmod.sh <cfg>, cfg lines are "action|arg".
    # "modprobe|" -> modprobe -a -d /vendor/lib/modules $(cat modules.load)
    mkdir -p "$VENDOR_INIT_DIR"
    printf 'modprobe|\n' > "$DEVICE/vendor/etc/init.insmod.cfg"
    cat > "$VENDOR_INIT_DIR/init.ares.modules.rc" <<'RCEOF'
# Load the 6.12 ARES platform modules from the vendor partition.
# /vendor is mounted first_stage_mount, so this runs before most HALs.
on early-init
    exec - root -- /vendor/bin/init.insmod.sh /vendor/etc/init.insmod.cfg
RCEOF
    log_raw "wrote $VENDOR_INIT_DIR/init.ares.modules.rc + $DEVICE/vendor/etc/init.insmod.cfg"
    log_raw "NOTE: needs vendor.img -> super.img repack and a super flash"
}

# ---------------------------------------------------------------------------
# Run
# ---------------------------------------------------------------------------
preflight
[ "$SKIP_CLEAN" -eq 1 ] || clean
if [ "$MODULES_ONLY" -eq 1 ]; then
    config
    modules
else
    config
    skip KERNEL  || kernel
    modules
    skip DTS     || dts
    skip STAGE   || stage
    skip BOOTDIR || bootdir
    { [ "$DO_VENDOR" -eq 1 ] && ! skip VENDOR; } && vendor || true
fi

log "DONE. artifacts:"
echo "out-of-tree modules: $(find "$M" -name '*.ko' | wc -l) x .ko in $M"
if [ "$MODULES_ONLY" -eq 0 ]; then
    ls -la "$OUT/arch/arm64/boot/Image.gz" "$OUT/dts/" 2>/dev/null || true
    echo "ramdisk: $(stat -c '%s bytes  %n' "$RAMDISK_CPIO" 2>/dev/null)"
fi
BUILD_END_EPOCH="$(date +%s)"
echo "build log: $WORK (kept for inspection)"
echo -e "\033[1;32m[$(fmt_ts)] total build time: $(fmt_dur $(( BUILD_END_EPOCH - BUILD_START_EPOCH )))\033[0m"
