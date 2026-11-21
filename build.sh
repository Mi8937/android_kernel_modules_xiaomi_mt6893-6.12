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
#   4. DTS             mt6893.dtb (SoC base) + ares.dtbo (board overlay),
#                      packed into $OUT/dts/dtbo.img by tools/mkdtboimg.py
#   5. stage           llvm-strip --strip-debug, install into the BOOT RAMDISK
#                      at lib/modules/, depmod, dependency-ordered modules.load
#   6. bootdir         copy Image / mt6893.dtb / ares.dtbo into $BOOT_DIR and
#                      regenerate $BOOT_DIR/ramdisk.cpio so TIK5 repacks boot.img
#
# ---------------------------------------------------------------------------
# BUILD LOGS  (this is the part that used to bite)
# ---------------------------------------------------------------------------
# Every step runs with its stdout+stderr captured to $WORK/<step>.log, and the
# script no longer dies silently:
#
#   * the log directory is printed at startup and symlinked to a stable path,
#     so "where is the log" is always answered by  ls /tmp/ares_build_last
#   * the build output is STREAMED LIVE by default (tee); -q/--quiet silences
#     the terminal and keeps only the log file
#   * after every step the terminal shows   ok  <step>  (log: <file>, N lines)
#   * on failure the failing step's log is dumped automatically - a red banner,
#     the matching error lines, then the last LOG_TAIL lines, then the path
#   * an EXIT trap catches failures that happen outside a make step (python,
#     cpio, cp ...) and still dumps the log
#
#   -q, --quiet    only log to file, print nothing but the step banners
#   --log-tail=N   lines of context dumped on failure   (default 80)
#   --err-lines=N  max "error line" matches printed      (default 40)
#   --log-dir=DIR  use DIR instead of a fresh mktemp dir
#   --clean-logs   delete previous /tmp/ares_build.* log dirs first
#
# ---------------------------------------------------------------------------
# CLEANING  (default: DO NOT clean - incremental builds)
# ---------------------------------------------------------------------------
# The build is incremental by default: $OUT and the module tree's .o/.ko are
# left alone, so a re-run only rebuilds what changed.  Wiping is explicit:
#
#   --clean        rm -rf $OUT + strip .o/.ko/*.mod* from the module tree
#   --clean-all    --clean + --clean-logs
#   --clean-logs   purge old /tmp/ares_build.* log dirs (keeps the current one)
#
# --no-clean is accepted as a no-op (it is the default now).

# ---------------------------------------------------------------------------
# DTS: which base DTB does ares.dtbo belong to?
# ---------------------------------------------------------------------------
# fdtoverlay resolves an overlay's __fixups__ against the base's __symbols__.
# ares.dtbo needs 60 labels.  Checked against two bases:
#
#   freshly built mt6893.dtb (this tree's OPPO mt6893.dts base)
#       -> 3 labels MISSING: bat_gm30, mt6360_pmu, tboard_thermistor6
#          (OPPO's mt6893.dts does not define tboard_thermistor6, and its
#           bat_setting/mt6893_battery_prop.dtsi has no bat_gm30 label)
#   the device's own base, $BOOT_DIR/dtb (from the ROM/TWRP boot.img)
#       -> all 60 present, applies cleanly
#
# The Xiaomi 4.19 ares tree confirms it: ITS mt6893.dts defines
# tboard_thermistor6 and its bat_setting/mt6893_battery_prop.dtsi defines
# bat_gm30 - i.e. ares.dtbo was written against the Xiaomi base, not OPPO's.
#
# => boot/dtb must NOT be replaced by this tree's mt6893.dtb; only the overlay
#    (boot/kernel_dtb) is ours.  The dts step therefore validates the overlay
#    against BOTH bases, reports the result, and only fails on the built base
#    when --strict-dts is given.  bootdir only overwrites boot/dtb when the
#    overlay actually applies onto the freshly built base.
#

# ---------------------------------------------------------------------------
# BTF  ("FAILED: load BTF from vmlinux: Invalid argument")
# ---------------------------------------------------------------------------
# With pahole 1.25 this build dies at
#     BTFIDS  vmlinux
#     Reached the limit of per-CPU variables: 4096
#     FAILED: load BTF from vmlinux: Invalid argument
#     make[3]: *** [scripts/Makefile.vmlinux:55: vmlinux] Error 255
#
# Cause: dwarves btf_encoder.c keeps per-CPU symbols in a FIXED array
#     #define MAX_PERCPU_VAR_CNT 4096
#     struct var_info vars[MAX_PERCPU_VAR_CNT];
#     ...
#     if (encoder->percpu.var_cnt == MAX_PERCPU_VAR_CNT) {
#             fprintf(stderr, "Reached the limit of per-CPU variables: %d\n", MAX_PERCPU_VAR_CNT);
#             return -1;                       <- aborts BTF encoding
#     }
# The MTK vendor kernel has > 4096 per-CPU objects, so the abort happens and
# the emitted .BTF is invalid -> the next step (resolve_btfids) reports EINVAL.
#
# The kernel only passes --skip_encoding_btf_vars for pahole <= 1.21
# (scripts/Makefile.btf:9-11).  That flag sets encoder->skip_encoding_vars,
# and btf_encoder__collect_symbols(encoder, !encoder->skip_encoding_vars)
# then skips the per-CPU collection ENTIRELY -> the cap is never reached.
#
# PAHOLE is assigned with "=" in the top-level Makefile, so it can only be
# overridden from the make command line.  This script therefore generates a
# tiny wrapper in $WORK and passes PAHOLE=<wrapper> to every make call:
#
#     #!/bin/sh
#     exec /usr/bin/pahole --skip_encoding_btf_vars "$@"
#
# BTF is still produced (types, enums, funcs); only VARs are omitted, which
# is exactly what the kernel does for pahole <= 1.21 anyway.  --no-btf is the
# fallback: it disables CONFIG_DEBUG_INFO_BTF(_MODULES) instead.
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
# Usage: ./build.sh [--modules-only] [--clean|--clean-all|--clean-logs] [-q]
#                   [--vendor] [--no-btf] [--strict-dts]
#                   [--log-tail=N] [--err-lines=N] [--log-dir=DIR]
#                   [--skip=KERNEL,MODULES,DTS,STAGE,BOOTDIR,VENDOR]
#
# Defaults: output is streamed live, previous artifacts are kept (incremental),
#           BTF is kept (pahole is wrapped with --skip_encoding_btf_vars),
#           a failing dtbo sanity check is a warning (boot/dtb is then kept).
#
# Quick recipes:
#   ./build.sh                                     # full, incremental, live output
#   ./build.sh --modules-only                      # config + modules, no ramdisk
#   ./build.sh -q                                  # quiet (log file only)
#   ./build.sh --clean                             # wipe out/ first, then build
#   ./build.sh --clean-all                         # wipe out/ + old logs
#   ./build.sh --clean-logs                        # just purge old log dirs
#   ./build.sh --no-btf                            # fallback: no BTF at all
#   ./build.sh --strict-dts                        # fail if ares.dtbo !~ mt6893.dtb
#   ./build.sh --skip=MODULES,KERNEL,DTS,STAGE,BOOTDIR   # config only (~10 s)
#   ls /tmp/ares_build_last                        # logs of the latest run
#
# Overridable via env: K M OUT DEVICE BOOT_DIR LLVM_PREFIX JOBS
#                      KVER USE_CCACHE=1 CONSOLE_APPEND='console=ttyMT0,921600n1'
#
set -euo pipefail
SCRIPT_ARGS=("$@")          # kept for the failure hint in on_exit()

# ---------------------------------------------------------------------------
# Paths (all overridable; defaults relative to this script's directory)
# ---------------------------------------------------------------------------
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
M="${M:-$SCRIPT_DIR/kernel_device_modules-6.12}"
OUT="${OUT:-$SCRIPT_DIR/out}"
# GKI mode: build the vendor modules against a foreign kernel build
# (e.g. a pure gki_defconfig tree) instead of $OUT.  The Image in that
# tree is never rebuilt; only its .config gets the vendor =m fragment.
GKI_OUT="${GKI_OUT:-}"
MOD_OUT="${GKI_OUT:-$OUT}"
GKI_MODULES_FRAGMENT="${GKI_MODULES_FRAGMENT:-/root/kmi/ares-modules.config}"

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
WIFI_ONLY=0            # --wifi-only: build just the MTK connectivity / Wi-Fi KOs
SKIP_CLEAN=1        # DEFAULT: incremental - keep $OUT and the module tree's .o/.ko
VERBOSE=1           # DEFAULT: stream the build output live to the terminal
DO_VENDOR=0
CLEAN_LOGS=0
NO_BTF=0            # DEFAULT: keep BTF, but add --skip_encoding_btf_vars via a wrapper
STRICT_DTS=0        # DEFAULT: a failing fdtoverlay check is a warning, not an error
SKIP=""
LOG_TAIL="${LOG_TAIL:-80}"
ERR_LINES="${ERR_LINES:-40}"
LOG_DIR_OPT=""
for arg in "$@"; do
    case "$arg" in
        --modules-only) MODULES_ONLY=1 ;;
        --wifi-only)    WIFI_ONLY=1 ;;
        --clean)        SKIP_CLEAN=0 ;;          # explicit wipe
        --clean-all)    SKIP_CLEAN=0; CLEAN_LOGS=1 ;;
        --clean-logs)   CLEAN_LOGS=1 ;;
        --no-clean)     SKIP_CLEAN=1 ;;          # default; kept for compatibility
        --vendor)       DO_VENDOR=1 ;;
        --no-btf)       NO_BTF=1 ;;              # fallback: disable CONFIG_DEBUG_INFO_BTF
        --strict-dts)   STRICT_DTS=1 ;;          # make a failing dtbo check fatal
        -q|--quiet)     VERBOSE=0 ;;
        -v|--verbose)   VERBOSE=1 ;;             # default
        --log-tail=*)   LOG_TAIL="${arg#--log-tail=}" ;;
        --err-lines=*)  ERR_LINES="${arg#--err-lines=}" ;;
        --log-dir=*)    LOG_DIR_OPT="${arg#--log-dir=}" ;;
        --skip=*)       SKIP=",${arg#--skip=}," ;;   # normalized: ,STAGE,BOOTDIR,
        --help|-h)      sed -n '2,140p' "$0"; exit 0 ;;
        *) echo "unknown arg: $arg (try --help)" >&2; exit 2 ;;
    esac
done

DTS_DIR="$M/arch/arm64/boot/dts/mediatek"
if [ -n "$LOG_DIR_OPT" ]; then
    WORK="$LOG_DIR_OPT"
    mkdir -p "$WORK"
else
    WORK="$(mktemp -d /tmp/ares_build.XXXXXX)"
fi
LAST_LOG_LINK="/tmp/ares_build_last"
ln -sfn "$WORK" "$LAST_LOG_LINK" 2>/dev/null || true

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

progress_clear() { [ -t 1 ] && printf '\r\033[K'; return 0; }

skip() { [[ "$SKIP" == *,$1,* ]]; }

# purge_old_logs: delete previous /tmp/ares_build.* log dirs, keep the current
purge_old_logs() {
    local d n=0
    for d in /tmp/ares_build.*; do
        [ -e "$d" ] || continue
        [ "$d" = "$WORK" ] && continue
        rm -rf "$d" && n=$(( n + 1 ))
    done
    echo -e "\033[1;33m[purged $n old log dir(s) under /tmp/ares_build.*; kept: $WORK]\033[0m"
    return 0
}

# ---------------------------------------------------------------------------
# Step logging
#   CUR_LOG / CUR_STEP track the step being run; DUMPED stops the EXIT trap
#   from printing the same log twice.
# ---------------------------------------------------------------------------
CUR_LOG=""
CUR_STEP=""
DUMPED=0
LAST_LINE=""
# record the line that triggered set -e, so an early failure can say where
trap 'LAST_LINE=$LINENO' ERR

# dump_log <logfile> <stepname> <exitcode>
dump_log() {
    local f="$1" name="$2" rc="$3" total
    DUMPED=1
    total=$(wc -l < "$f" 2>/dev/null || echo 0)
    {
        echo
        printf '\033[1;31m'
        echo "=================== STEP FAILED: $name (exit $rc) ==================="
        echo "  log file : $f"
        echo "  log lines: $total"
        printf '\033[0m'
        if grep -qE '(fatal error|error:|Error [0-9]+|\*\*\* |FAILED:|undefined reference|No rule to make|command not found)' "$f" 2>/dev/null; then
            printf '\033[1;33m--- matching error lines (first %s) ---\033[0m\n' "$ERR_LINES"
            grep -nE '(fatal error|error:|Error [0-9]+|\*\*\* |FAILED:|undefined reference|No rule to make|command not found)' "$f" 2>/dev/null | head -n "$ERR_LINES"
            echo
        fi
        printf '\033[1;33m--- last %s lines ---\033[0m\n' "$LOG_TAIL"
        tail -n "$LOG_TAIL" "$f" 2>/dev/null
        printf '\033[1;33m--- full log: %s ---\033[0m\n' "$f"
    } >&2
    return 0
}

# run_step <logname> <cmd...>   - cmd is a function; streams when VERBOSE
run_step() {
    local name="$1"; shift
    CUR_STEP="$name"; CUR_LOG="$WORK/$name.log"; : > "$CUR_LOG"
    local rc=0
    if [ "$VERBOSE" -eq 1 ]; then
        echo -e "\033[1;90m----- $name: live output (also -> $CUR_LOG) -----\033[0m"
        set +e
        "$@" 2>&1 | tee -a "$CUR_LOG"
        rc=${PIPESTATUS[0]}
        set -e
    else
        set +e
        "$@" >>"$CUR_LOG" 2>&1
        rc=$?
        set -e
    fi
    if [ "$rc" -ne 0 ]; then
        dump_log "$CUR_LOG" "$name" "$rc"
        exit "$rc"
    fi
    printf '\033[1;90m  ok  %-10s (log: %s, %s lines)\033[0m\n' \
        "$name" "$CUR_LOG" "$(wc -l < "$CUR_LOG")"
}

# run_step_poll <logname> <counter-fn> <cmd...>  - as run_step, but prints a
# live counter from <counter-fn> while the command runs (non-verbose only)
run_step_poll() {
    local name="$1" counter="$2"; shift 2
    if [ "$VERBOSE" -eq 1 ]; then
        run_step "$name" "$@"
        return
    fi
    CUR_STEP="$name"; CUR_LOG="$WORK/$name.log"; : > "$CUR_LOG"
    set +e
    "$@" >>"$CUR_LOG" 2>&1 &
    local pid=$! rc=0
    while kill -0 "$pid" 2>/dev/null; do
        printf '\r\033[K\033[1;36m  %s: %s\033[0m' "$name" "$("$counter")"
        sleep 2
    done
    wait "$pid"; rc=$?
    set -e
    progress_clear
    if [ "$rc" -ne 0 ]; then
        dump_log "$CUR_LOG" "$name" "$rc"
        exit "$rc"
    fi
    printf '\033[1;90m  ok  %-10s (log: %s, %s lines)\033[0m\n' \
        "$name" "$CUR_LOG" "$(wc -l < "$CUR_LOG")"
}

# catch failures raised outside run_step (python/cpio/cp/asserts ...)
on_exit() {
    local rc=$?
    set +e
    if [ "$rc" -ne 0 ] && [ "$DUMPED" -eq 0 ]; then
        if [ -n "$CUR_LOG" ] && [ -s "$CUR_LOG" ]; then
            dump_log "$CUR_LOG" "${CUR_STEP:-unknown}" "$rc"
        else
            if [ -n "$LAST_LINE" ]; then
                printf '\033[1;31m=== build failed (exit %s) at %s line %s, before any step log was written ===\033[0m\n' \
                    "$rc" "${BASH_SOURCE[0]}" "$LAST_LINE" >&2
            else
                printf '\033[1;31m=== build failed (exit %s) before any step log was written ===\033[0m\n' \
                    "$rc" >&2
            fi
            printf '\033[1;31m    log dir: %s\033[0m\n' "$WORK" >&2
            printf '\033[1;31m    for a full trace: bash -x %s %s\033[0m\n' \
                "${BASH_SOURCE[0]}" "${SCRIPT_ARGS[*]}" >&2
        fi
    fi
    return 0
}
trap on_exit EXIT

# ---------------------------------------------------------------------------
# Locate the OPPO/MTK 6.12 kernel source tree (K)
# ---------------------------------------------------------------------------
locate_kernel() {
    local candidates=()
    [ -n "${K:-}" ] && candidates+=("$K")
    candidates+=(
        #"/root/mt6893_mainline/kernel_common-6.12"                    # known-good ares K tree (6.12.23)
        "/root/mt6893_mainline/android_kernel_xiaomi_mt6893/common"   # ares K tree (6.12.96)
        "$SCRIPT_DIR/android_kernel_xiaomi_mt6893/common"
        "$SCRIPT_DIR/../android_kernel_xiaomi_mt6893/common"
        "$SCRIPT_DIR/../../android_kernel_xiaomi_mt6893/common"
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
    # host tools the 6.12 build needs; without them the failure is a confusing
    # "fatal error: 'dwarf.h' file not found" deep inside scripts/
    if [ ! -f /usr/include/dwarf.h ] && [ ! -f /usr/include/elfutils/libdw.h ]; then
        log_raw "WARNING: /usr/include/dwarf.h missing -> scripts/gendwarfksyms will fail."
        log_raw "         fix: apt-get install -y libdw-dev libelf-dev"
    fi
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
    # --- BTF: wrap pahole so per-CPU symbol collection is skipped -----------
    # (see the BTF section in the header for the full explanation)
    PAHOLE_OPT=()
    if [ "$NO_BTF" -eq 0 ]; then
        local real_pahole
        real_pahole="$(command -v pahole 2>/dev/null || true)"
        if [ -z "$real_pahole" ]; then
            log_raw "WARNING: pahole not found -> BTF generation will fail."
            log_raw "         install it (apt-get install -y dwarves) or pass --no-btf."
        else
            cat > "$WORK/pahole" <<WRAPEOF
#!/bin/sh
# auto-generated by build.sh: pahole 1.25 has a fixed 4096-entry per-CPU
# symbol array (dwarves btf_encoder.c MAX_PERCPU_VAR_CNT); skipping VAR
# encoding skips the collection entirely, so the cap is never reached.
exec "$real_pahole" --skip_encoding_btf_vars "\$@"
WRAPEOF
            chmod +x "$WORK/pahole"
            PAHOLE_OPT=(PAHOLE="$WORK/pahole")
            log_raw "pahole: $real_pahole wrapped with --skip_encoding_btf_vars"
            log_raw "        (avoids 'Reached the limit of per-CPU variables: 4096')"
        fi
    fi
    log_raw "device:  $DEVICE"
    log_raw "ramdisk: $RAMDISK_CPIO"
    log_raw "modules -> ramdisk /lib/modules   (init's MODULE_BASE_DIR)"
    log_raw "logs:    $WORK   (stable path: $LAST_LOG_LINK)"
    if [ "$VERBOSE" -eq 1 ]; then
        log_raw "verbose: full build output is streamed live"
    fi
    return 0
}

# ===========================================================================
# Step bodies.  They only do the work; the banner + logging is done by the
# caller (log "..."; run_step <name> <body>).
# ===========================================================================

body_clean() {
    rm -rf "$OUT" && mkdir -p "$OUT"
    find "$M" \( -name '*.o' -o -name '*.ko' -o -name '*.cmd' -o -name '*.mod*' \
        -o -name 'modules.order' -o -name 'Module.symvers' -o -name '.tmp_versions' \) \
        -exec rm -rf {} + 2>/dev/null || true
}

# --- config -----------------------------------------------------------------
body_cfg1() {
    ( cd "$K" && make "${MAKE_CC[@]}" "${PAHOLE_OPT[@]}" O="$OUT" ARCH=arm64 LLVM=1 gki_defconfig )
}
body_cfg_merge() {
    ( cd "$K" && KCONFIG_CONFIG="$OUT/.config" ./scripts/kconfig/merge_config.sh -m \
        "$OUT/.config" \
        "$M/arch/arm64/configs/mgk_64_k612_defconfig" \
        "$M/arch/arm64/configs/vendor/ares.config" )
}
body_cfg2() {
    ( cd "$K" && make "${MAKE_CC[@]}" "${PAHOLE_OPT[@]}" O="$OUT" ARCH=arm64 LLVM=1 olddefconfig )
    # Battery/charger bring-up: build the PMIC ADC block (the charger needs
    # its channels) and the external gauge driver.
    printf %s\\n%s\\n 'CONFIG_MEDIATEK_MT6360_AUXADC=m' \
        'CONFIG_XMEXT_TI_GAUGE=m' >> "$OUT/.config"
}

config() {
    if [ -n "${GKI_OUT:-}" ]; then
        log "2/7 GKI mode: applying vendor =m fragment to $MOD_OUT/.config"
        [ -f "$GKI_MODULES_FRAGMENT" ] || { echo "missing $GKI_MODULES_FRAGMENT" >&2; exit 1; }
        cat "$GKI_MODULES_FRAGMENT" >> "$MOD_OUT/.config"
        ( cd "$K" && make "${MAKE_CC[@]}" "${PAHOLE_OPT[@]}" O="$MOD_OUT" ARCH=arm64 LLVM=1 \
              KCONFIG_EXT_PREFIX="$M/" olddefconfig ) || exit 1
        # autoconf.h is only regenerated when kconfig thinks .config changed;
        # after appending the fragment that is not reliable, so force it.
        ( cd "$K" && make "${MAKE_CC[@]}" "${PAHOLE_OPT[@]}" O="$MOD_OUT" ARCH=arm64 LLVM=1 \
              KCONFIG_EXT_PREFIX="$M/" syncconfig ) || exit 1
        # Kconfig's default for MODULE_SIG_KEY is
        # "$(DEVICE_MODULES_REL_DIR)/certs/mtk_signing_key.pem"; without the
        # vendor Kconfig prefix that expands to "/certs/..." and the certs
        # target fails.  Pin it to the kernel's own generated key.
        "$K/scripts/config" --file "$MOD_OUT/.config" \
            --set-str MODULE_SIG_KEY "certs/signing_key.pem"
        ( cd "$K" && make "${MAKE_CC[@]}" "${PAHOLE_OPT[@]}" O="$MOD_OUT" ARCH=arm64 LLVM=1 \
              KCONFIG_EXT_PREFIX="$M/" syncconfig ) || exit 1
        # GKI uses GENDWARFKSYMS, so the genksyms host tool is not built by
        # "make Image modules"; the vendor modules still need it.
        ( cd "$K" && make "${MAKE_CC[@]}" "${PAHOLE_OPT[@]}" O="$MOD_OUT" ARCH=arm64 LLVM=1 \
              scripts ) || exit 1
        log_raw "GKI mode: Image is reused as-is from $MOD_OUT (not rebuilt)"
        return 0
    fi
    log "2/7 kernel config (gki_defconfig + mgk_64_k612 + vendor/ares.config)"
    run_step cfg1 body_cfg1
    run_step cfg_merge body_cfg_merge
    # merge_config -m is only-add, so everything that must be *disabled* has to
    # be fixed up by hand.  Same rationale as xaga (MT6893 is a Cortex-A78/A55
    # ARMv8.2 part with a 5.10-era LK/ATF: no pKVM-capable EL2, no AMU/MTE/SME).
    CUR_STEP=cfg_sed; CUR_LOG="$WORK/cfg_sed.log"; : > "$CUR_LOG"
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
        -e 's|^CONFIG_PINCTRL_MT6895=m|# CONFIG_PINCTRL_MT6895 is not set|'
        -e 's|^CONFIG_PINCTRL_MT6991=m|# CONFIG_PINCTRL_MT6991 is not set|'
        -e 's|^CONFIG_MTK_GPU_MT6895_SUPPORT=m|# CONFIG_MTK_GPU_MT6895_SUPPORT is not set|'
        -e 's|^CONFIG_MTK_GPU_MT6991_SUPPORT=m|# CONFIG_MTK_GPU_MT6991_SUPPORT is not set|'
    )
    # optional console= for bringup (MTK UART); empty by default
    if [ -n "$CONSOLE_APPEND" ]; then
        sedargs+=( -e "s|^CONFIG_CMDLINE=\"\\(.*\\)\"\$|CONFIG_CMDLINE=\"\\1 $CONSOLE_APPEND\"|" )
    fi
    # ares: LK's cmdline is "loglevel=8 initcall_debug ignore_loglevel", and
    # ignore_loglevel=true makes loglevel= a no-op, so the 256 KB ramoops
    # console ring only holds ~3 s of boot.  CONFIG_CMDLINE is appended after
    # the bootloader's args (CONFIG_CMDLINE_EXTEND), so this clears
    # ignore_loglevel through its module parameter and lowers the level: the
    # ring then covers >30 s, at the cost of dropping info-level messages.
    sedargs+=(
        -e 's|^CONFIG_CMDLINE="\(.*\)"$|CONFIG_CMDLINE="\1 printk.ignore_loglevel=0"|'
        # 6.12 GKI does not register a "loglevel=" parameter at all (only
        # ignore_loglevel), so the bootloader's loglevel=8 is a no-op and the
        # level comes from CONFIG_CONSOLE_LOGLEVEL_DEFAULT (7).  Drop it to 4
        # so the 256 KB ramoops console ring covers a long boot instead of 3 s.
        -e 's|^CONFIG_CONSOLE_LOGLEVEL_DEFAULT=.*|CONFIG_CONSOLE_LOGLEVEL_DEFAULT=4|'
        # ares: the 256 KB ramoops ring is fixed by the pstore zone, but the
        # in-memory log buffer is not: grow it to 4 MB so a panic dump keeps
        # the whole 0->60 s chain (SCMI handshake, tinysys probe, sspm).
        -e 's|^CONFIG_LOG_BUF_SHIFT=.*|CONFIG_LOG_BUF_SHIFT=22|'
        -e 's|^CONFIG_CMDLINE="\(.*\)"$|CONFIG_CMDLINE="\1 log_buf_len=4M"|'
    )
    # pseudo-NMI was added only to diagnose hard lockups.  Measured on
    # hardware it does not lose interrupts (the DSI IRQ still ticks at 63 Hz
    # while SurfaceFlinger is stuck on a fence), and "relaxed ICC_PMR_EL1
    # synchronisation" is a known hazard on non-Apple GICv3 implementations.
    # Drop it from the built-in cmdline.
    sedargs+=( -e 's| irqchip\.gicv3_pseudo_nmi=1||' )

    # --no-btf fallback: drop BTF entirely instead of wrapping pahole
    if [ "$NO_BTF" -eq 1 ]; then
        sedargs+=(
            -e 's|^CONFIG_DEBUG_INFO_BTF=y|# CONFIG_DEBUG_INFO_BTF is not set|'
            -e 's|^CONFIG_DEBUG_INFO_BTF_MODULES=y|# CONFIG_DEBUG_INFO_BTF_MODULES is not set|'
        )
    fi
    sed -i "${sedargs[@]}" "$OUT/.config" 2>>"$CUR_LOG"
    run_step cfg2 body_cfg2
    sed -i "s|^CONFIG_MODULE_SIG_KEY=.*|CONFIG_MODULE_SIG_KEY=\"$M/certs/mtk_signing_key.pem\"|" "$OUT/.config"

    # ares: embed the Mali Valhall WA blob exactly like 4.19 does.
    # 4.19 sets CONFIG_EXTRA_FIRMWARE="valhall-1691526.wa" (DIR="firmware") and
    # links the blob into the image, so kbase loads it from the kernel itself.
    # 6.12 ships CONFIG_EXTRA_FIRMWARE="" and the file is absent from
    # /vendor/firmware, so request_firmware() returns -ENOENT, kbase refuses to
    # create a GPU context ("Failed creating base context"), SurfaceFlinger gets
    # no EGLConfig and aborts every ~5 s - nothing is ever composed and the
    # panel is left showing garbage.  merge_config.sh -m is add-only, so this
    # has to be forced after olddefconfig.
    grep -q '^CONFIG_EXTRA_FIRMWARE_DIR=' "$OUT/.config" || \
        echo 'CONFIG_EXTRA_FIRMWARE_DIR="firmware"' >> "$OUT/.config"
    sed -i 's|^CONFIG_EXTRA_FIRMWARE=.*|CONFIG_EXTRA_FIRMWARE="valhall-1691526.wa"|' "$OUT/.config"

    # --- asserts: the ares switch must survive, the disables must have stuck ---
    CUR_STEP=cfg_assert
    if ! grep -q '^CONFIG_MTK_BOARD_MT6893=y' "$OUT/.config"; then
        { echo "CONFIG_MTK_BOARD_MT6893 is missing from $OUT/.config after merge."
          echo "check that vendor/ares.config sets CONFIG_MTK_BOARD_MT6893=y and that"
          echo "drivers/soc/mediatek/Kconfig defines it."
          grep -n 'MTK_BOARD_MT6893' "$M/arch/arm64/configs/vendor/ares.config" || true
        } >>"$CUR_LOG" 2>&1
        dump_log "$CUR_LOG" cfg_assert 1; exit 1
    fi
    if grep -q 'kvm-arm.mode' "$OUT/.config"; then
        echo "kvm-arm.mode still present after KVM disable" >>"$CUR_LOG"
        dump_log "$CUR_LOG" cfg_assert 1; exit 1
    fi
    for sym in KVM AMU_EXTN MTE EPAN SME BTI E0PD KASAN; do
        if grep -q "^CONFIG_ARM64_${sym}=y" "$OUT/.config" || grep -q "^CONFIG_${sym}=y" "$OUT/.config"; then
            echo "CONFIG_${sym} still enabled after disable" >>"$CUR_LOG"
            grep -n "^CONFIG_.*${sym}" "$OUT/.config" >>"$CUR_LOG" 2>&1 || true
            dump_log "$CUR_LOG" cfg_assert 1; exit 1
        fi
    done
    for sym in PINCTRL_MT6895 PINCTRL_MT6991 MTK_GPU_MT6895_SUPPORT MTK_GPU_MT6991_SUPPORT; do
        if grep -q "^CONFIG_${sym}=" "$OUT/.config"; then
            echo "CONFIG_${sym} still enabled after disable" >>"$CUR_LOG"
            grep -n "^CONFIG_${sym}=" "$OUT/.config" >>"$CUR_LOG" 2>&1 || true
            dump_log "$CUR_LOG" cfg_assert 1; exit 1
        fi
    done
    if [ "$NO_BTF" -eq 1 ] && grep -q '^CONFIG_DEBUG_INFO_BTF=y' "$OUT/.config"; then
        echo "CONFIG_DEBUG_INFO_BTF still enabled after --no-btf" >>"$CUR_LOG"
        grep -n '^CONFIG_DEBUG_INFO_BTF' "$OUT/.config" >>"$CUR_LOG" 2>&1 || true
        dump_log "$CUR_LOG" cfg_assert 1; exit 1
    fi
    if [ "$NO_BTF" -eq 0 ]; then
        log_raw "BTF: $(grep '^CONFIG_DEBUG_INFO_BTF=' "$OUT/.config" | head -1) + pahole wrapper"
    else
        log_raw "BTF: disabled (--no-btf)"
    fi
    log_raw "platform switch: $(grep '^CONFIG_MTK_BOARD_MT6893=' "$OUT/.config")"
    log_raw "config asserts passed (log: $CUR_LOG)"
}

# --- kernel -----------------------------------------------------------------
body_kernel() {
    ( cd "$K" && make "${MAKE_CC[@]}" "${PAHOLE_OPT[@]}" O="$OUT" ARCH=arm64 LLVM=1 -j"$JOBS" Image )
    gzip -n -c "$OUT/arch/arm64/boot/Image" > "$OUT/arch/arm64/boot/Image.gz"
}

kernel() {
    log "3/7 kernel Image + Image.gz"
    run_step kernel body_kernel
    ls -la "$OUT/arch/arm64/boot/Image.gz"
}

# --- modules ----------------------------------------------------------------
body_inmod() {
    ( cd "$K" && make "${MAKE_CC[@]}" "${PAHOLE_OPT[@]}" O="$MOD_OUT" ARCH=arm64 LLVM=1 -j"$JOBS" modules )
}
body_ootmod() {
    make -C "$K" "${PAHOLE_OPT[@]}" O="$MOD_OUT" ARCH=arm64 LLVM=1 KCONFIG_EXT_PREFIX="$M/" M="$M" \
        DEVICE_MODULES_PATH="$M" DEVCIE_MODULES_INCLUDE="$INC" \
        KBUILD_MODPOST_WARN=1 -j"$JOBS" modules
}
ko_counter() { printf '%s .ko built' "$(find "$M" -name '*.ko' 2>/dev/null | wc -l)"; }

modules() {
    if [ -z "${GKI_OUT:-}" ]; then
        log "4/7 in-tree modules (refreshes Module.symvers)"
        run_step inmod body_inmod
    else
        log_raw "4/7 skipped: in-tree modules come from the GKI build ($MOD_OUT)"
    fi

    log "4b/7 out-of-tree modules (make M=, KBUILD_MODPOST_WARN=1)"
    run_step_poll ootmod ko_counter body_ootmod

    local nko
    nko="$(find "$M" -name '*.ko' | wc -l)"
    # xaga hard-coded "-eq 200"; the count is a property of the config, so
    # assert only that something was produced and print the real number.
    if [ "$nko" -le 0 ]; then
        echo "no .ko produced" >>"$WORK/ootmod.log"
        dump_log "$WORK/ootmod.log" ootmod 1; exit 1
    fi
    log_raw "out-of-tree modules: $nko x .ko"

    skip WIFI || wifi_modules
}

# --- connectivity / Wi-Fi (mt6893, connac2x) --------------------------------
# The MTK Wi-Fi stack is 5 separate KOs with a fixed build order: each one's
# Module.symvers is consumed by the next.  They live under
# vendor/mediatek/kernel_modules/connectivity and are not reachable from
# $M/Kbuild (that file only descends drivers/ + sound/), so each dir is built
# as its own external module here.
body_wifimods() {
    local C="$M/vendor/mediatek/kernel_modules/connectivity"
    local syms="" f dir n=0   # kernel symbols are implicit; only module symvers go here
    [ -f "$M/Module.symvers" ] && syms="$M/Module.symvers"   # aggregate from the OOT step
    # providers built by the in-tree/OOT steps (=m in ares.config); each one
    # exports symbols conninfra/gen4m link against
    for f in "$M/drivers/misc/mediatek/connectivity/Module.symvers" \
             "$M/drivers/misc/mediatek/aee/aed/Module.symvers" \
             "$M/drivers/misc/mediatek/mddp/Module.symvers" \
             "$M/drivers/misc/mediatek/eccci/Module.symvers" \
             "$M/drivers/misc/mediatek/dvfsrc/Module.symvers" \
             "$M/drivers/misc/mediatek/power_throttling/Module.symvers" \
             "$M/drivers/memory/mediatek/Module.symvers" \
             "$M/drivers/gpu/drm/mediatek/mediatek_v2/Module.symvers" \
             "$C/common/Module.symvers"; do
        [ -f "$f" ] && syms="$syms $f"
    done
    wifimod() {  # wifimod [--no-chain] <module-dir> [VAR=VALUE ...]
        local chain=1
        [ "$1" = "--no-chain" ] && { chain=0; shift; }
        dir="$1"; shift
        echo "### M=$dir $*"
        make -C "$K" "${MAKE_CC[@]}" "${PAHOLE_OPT[@]}" O="$MOD_OUT" ARCH=arm64 LLVM=1 \
            KCONFIG_EXT_PREFIX="$M/" M="$dir" DEVICE_MODULES_PATH="$M" TOP="$M" \
            DEVCIE_MODULES_INCLUDE="$INC" KBUILD_MODPOST_WARN=1 \
            KBUILD_MODPOST_FAIL_ON_WARNINGS= \
            KBUILD_EXTRA_SYMBOLS="$syms" -j"$JOBS" "$@" modules || return 1
        [ "$chain" = 1 ] && [ -f "$dir/Module.symvers" ] && syms="$syms $dir/Module.symvers"
        return 0
    }
    # symbol providers for conninfra/gen4m (all =m in ares.config, but the
    # tree's own OOT step does not descend into them)
    wifimod --no-chain "$M/drivers/misc/mediatek/connectivity" || return 1   # connadp
    wifimod "$M/drivers/misc/mediatek/ccci_util"            || return 1   # ccci_util_lib
    wifimod "$C/connsys_glue"                               || return 1
    wifimod "$C/conninfra"                                  || return 1
    wifimod "$C/connfem" KBUILD_CONNFEM_ENABLED=yes         || return 1
    wifimod "$C/wlan/adaptor/wlan_page_pool"                || return 1
    wifimod "$C/wlan/adaptor/build/connac2x" \
            MODULE_NAME=wmt_chrdev_wifi_connac2 CONNAC_VER=2_0 || return 1
    wifimod "$C/bt_drv_stub"                                || return 1
    wifimod "$C/wlan/core/gen4m" \
            MODULE_NAME=wlan_drv_gen4m_6893 SEGMENT=SP       || return 1
    # MDDP needs the complete eccci stack, which is only built through
    # Android.mk in a full AOSP tree, so mddp.ko can never load here.
    # connsys_glue exports the three symbols wlan_drv_gen4m needs from it.
    rm -f "$M/drivers/misc/mediatek/mddp/mddp.ko"
    for f in "$M/drivers/misc/mediatek/connectivity/connadp.ko" \
             "$M/drivers/misc/mediatek/ccci_util/ccci_util_lib.ko" \
             "$C/connsys_glue/connsys_glue.ko" \
             "$C/conninfra/conninfra.ko" "$C/connfem/connfem.ko" \
             "$C/wlan/adaptor/wlan_page_pool/wlan_page_pool.ko" \
             "$C/wlan/adaptor/build/connac2x/wmt_chrdev_wifi_connac2.ko" \
             "$C/bt_drv_stub/bt_drv_stub.ko" \
             "$C/wlan/core/gen4m/wlan_drv_gen4m_6893.ko"; do
        [ -f "$f" ] && n=$((n + 1))
    done
    echo "connectivity/wifi: $n/9 ko"
    [ "$n" -eq 9 ]
}

wifi_ko_counter() {
    local C="$M/vendor/mediatek/kernel_modules/connectivity" n=0 f
    for f in "$M/drivers/misc/mediatek/connectivity/connadp.ko" \
             "$M/drivers/misc/mediatek/ccci_util/ccci_util_lib.ko" \
             "$C/connsys_glue/connsys_glue.ko" \
             "$C/conninfra/conninfra.ko" "$C/connfem/connfem.ko" \
             "$C/wlan/adaptor/wlan_page_pool/wlan_page_pool.ko" \
             "$C/wlan/adaptor/build/connac2x/wmt_chrdev_wifi_connac2.ko" \
             "$C/bt_drv_stub/bt_drv_stub.ko" \
             "$C/wlan/core/gen4m/wlan_drv_gen4m_6893.ko"; do
        [ -f "$f" ] && n=$((n + 1))
    done
    printf '%s/9 .ko' "$n"
}

CCCI_EXPORTS="mtk_ccci_send_data mtk_ccci_open_port mtk_ccci_request_port \
mtk_ccci_release_port mtk_ccci_read_data exec_ccci_kern_func \
get_smem_start_addr get_smem_phy_start_addr mtk_ccci_register_md_state_cb"

check_wifi_modpost() {  # fail unless every unresolved symbol is a CCCI export
    local log="$WORK/wifi.log" sym bad=""
    for sym in $(sed -n 's/.*modpost: "\([a-z0-9_]*\)".*undefined!.*/\1/p' "$log" | sort -u); do
        case " $CCCI_EXPORTS " in
            *" $sym "*) : ;;
            *) bad="$bad $sym" ;;
        esac
    done
    if [ -n "$bad" ]; then
        echo "unexpected unresolved symbols:$bad" >&2
        return 1
    fi
    echo "modpost: only CCCI exports unresolved (provided by eccci.ko via Android.mk)"
}

wifi_modules() {
    log "4c/7 connectivity / Wi-Fi modules (mt6893, connac2x)"
    run_step_poll wifi wifi_ko_counter body_wifimods
    check_wifi_modpost || exit 1
}

# --- DTS --------------------------------------------------------------------
dtc_cpp() {  # dtc_cpp <in.dts> <out.dtb>;  stderr goes to $CUR_LOG
    cpp -nostdinc -I"$M/include" -I"$K/include" \
        -I"$M/arch/arm64/boot/dts" -I"$K/arch/arm64/boot/dts" -I. \
        -undef -D__DTS__ -x assembler-with-cpp "$1" 2>>"$CUR_LOG" \
    | "$OUT/scripts/dtc/dtc" -@ -I dts -O dtb -o "$2" - 2>>"$CUR_LOG"
}

# missing_fixups <base.dtb> <overlay.dtbo> -> labels the overlay needs but the base lacks
missing_fixups() {
    local base="$1" ovl="$2" dtc="$OUT/scripts/dtc/dtc"
    "$dtc" -I dtb -O dts "$ovl"  2>/dev/null \
        | sed -n '/__fixups__/,/};/p'  | grep -oE '^[[:space:]]+[A-Za-z0-9_,.-]+ =' | tr -d ' =' | sort -u > "$WORK/dts/.fixups"
    "$dtc" -I dtb -O dts "$base" 2>/dev/null \
        | sed -n '/__symbols__/,/};/p' | grep -oE '^[[:space:]]+[A-Za-z0-9_,.-]+ =' | tr -d ' =' | sort -u > "$WORK/dts/.symbols"
    comm -23 "$WORK/dts/.fixups" "$WORK/dts/.symbols"
}

dts() {
    log "5/7 DTS: mt6893.dtb (SoC base) + ares.dtbo (board overlay) -> dtbo.img"
    CUR_STEP=dts; CUR_LOG="$WORK/dts.log"; : > "$CUR_LOG"
    mkdir -p "$WORK/dts" "$OUT/dts"
    dtc_cpp "$DTS_DIR/mt6893.dts" "$WORK/dts/mt6893.dtb" \
        || { echo "dtc_cpp mt6893.dts failed" >>"$CUR_LOG"; dump_log "$CUR_LOG" dts $?; exit 1; }
    dtc_cpp "$DTS_DIR/ares.dts"   "$WORK/dts/ares.dtbo" \
        || { echo "dtc_cpp ares.dts failed" >>"$CUR_LOG"; dump_log "$CUR_LOG" dts $?; exit 1; }

    # --- sanity check: does ares.dtbo apply onto the base we just built? ----
    DTS_BASE_OK=0
    if "$OUT/scripts/dtc/fdtoverlay" -i "$WORK/dts/mt6893.dtb" "$WORK/dts/ares.dtbo" \
            -o "$WORK/dts/apply_ares.dtb" >>"$CUR_LOG" 2>&1; then
        DTS_BASE_OK=1
        log_raw "dtbo check: ares.dtbo applies onto the freshly built mt6893.dtb"
    else
        local miss
        miss="$(missing_fixups "$WORK/dts/mt6893.dtb" "$WORK/dts/ares.dtbo" | tr '\n' ' ')"
        {
            echo "fdtoverlay onto the freshly built mt6893.dtb FAILED"
            echo "  (this base is OPPO's generic mt6893.dts, not the device's)"
            echo "  labels needed by ares.dtbo but missing here: $miss"
        } >>"$CUR_LOG"
        log_raw "WARNING: ares.dtbo does NOT apply onto the freshly built mt6893.dtb"
        log_raw "         missing labels: ${miss:-<none listed>}"
    fi

    # --- and onto the device's own base (the one that actually matters) -----
    DTS_DEV_BASE_OK=0
    if [ -f "$BOOT_DIR/dtb" ]; then
        if "$OUT/scripts/dtc/fdtoverlay" -i "$BOOT_DIR/dtb" "$WORK/dts/ares.dtbo" \
                -o "$WORK/dts/apply_ares_dev.dtb" >>"$CUR_LOG" 2>&1; then
            DTS_DEV_BASE_OK=1
            log_raw "dtbo check: ares.dtbo applies onto $BOOT_DIR/dtb (the device base)  [ok]"
        else
            local miss2
            miss2="$(missing_fixups "$BOOT_DIR/dtb" "$WORK/dts/ares.dtbo" | tr '\n' ' ')"
            echo "fdtoverlay onto $BOOT_DIR/dtb FAILED; missing: $miss2" >>"$CUR_LOG"
            log_raw "WARNING: ares.dtbo also fails onto $BOOT_DIR/dtb; missing: ${miss2:-<none>}"
        fi
    fi

    if [ "$STRICT_DTS" -eq 1 ] && [ "$DTS_BASE_OK" -ne 1 ]; then
        echo "--strict-dts: aborting because ares.dtbo does not apply onto mt6893.dtb" >>"$CUR_LOG"
        dump_log "$CUR_LOG" dts 1; exit 1
    fi

    cp "$WORK/dts/mt6893.dtb" "$WORK/dts/ares.dtbo" "$OUT/dts/"

    # --- pack the overlay into a flashable dtbo image ----------------------
    # The bootloader takes the overlay from the dtbo partition, so the plain
    # .dtbo in $OUT/dts is not enough on its own; rebuild the image every run.
    if ! python3 "$SCRIPT_DIR/tools/mkdtboimg.py" \
            "$WORK/dts/ares.dtbo" "$OUT/dts/dtbo.img" >>"$CUR_LOG" 2>&1; then
        echo "mkdtboimg.py failed" >>"$CUR_LOG"
        dump_log "$CUR_LOG" dts 1; exit 1
    fi
    log_raw "dtbo image: $OUT/dts/dtbo.img ($(stat -c %s "$OUT/dts/dtbo.img") bytes)"

    ls -la "$WORK/dts/"
    printf '\033[1;90m  ok  %-10s (log: %s, %s lines)\033[0m\n' \
        "dts" "$CUR_LOG" "$(wc -l < "$CUR_LOG")"
}

# --- stage ------------------------------------------------------------------
body_stage() {
    local RD="$WORK/ramdisk"
    rm -rf "$RD"; mkdir -p "$RD"
    ( cd "$RD" && cpio -idm --no-absolute-filenames --quiet < "$RAMDISK_CPIO" )
    echo "ramdisk extracted: $(find "$RD" -mindepth 1 | wc -l) entries"

    local MODDIR="$RD/lib/modules"
    mkdir -p "$MODDIR"
    # 6a0. start from a clean slate: a module that disappeared from the build
    #      must disappear from the ramdisk too, otherwise depmod picks the
    #      stale .ko up again and modules.load keeps listing it.
    rm -f "$MODDIR"/*.ko "$MODDIR"/modules.* 2>/dev/null || true
    rm -rf "$MODDIR/$KVER"
    # 6a. out-of-tree modules
    find "$M" -name '*.ko' -exec cp -f {} "$MODDIR/" \;
    # 6a1. never stage this one: it maps its SRAM window from a /chosen
    #      property the bootloader does not provide here, so init fails while
    #      its PM notifier stays registered and the first suspend crashes.
    #      Nothing depends on its exported symbols.
    rm -f "$MODDIR/log_store.ko"
    # 6b. in-tree =m modules that the out-of-tree modules link against (they
    #     are not inside Image).  mediatek-drm needs the two drm helpers,
    #     mt6375-adc needs the iio buffer pair, and the connectivity stack
    #     needs the 802.11 core: wlan_drv_gen4m links against cfg80211 and
    #     mac80211, which in turn need rfkill and libarc4.
    local extra
    for extra in \
        "$MOD_OUT/drivers/gpu/drm/display/drm_display_helper.ko" \
        "$MOD_OUT/drivers/gpu/drm/drm_dma_helper.ko" \
        "$MOD_OUT/drivers/iio/industrialio.ko" \
        "$MOD_OUT/drivers/iio/buffer/industrialio-triggered-buffer.ko" \
        "$MOD_OUT/drivers/iio/buffer/kfifo_buf.ko" \
        "$MOD_OUT/net/rfkill/rfkill.ko" \
        "$MOD_OUT/net/wireless/cfg80211.ko" \
        "$MOD_OUT/lib/crypto/libarc4.ko" \
        "$MOD_OUT/net/mac80211/mac80211.ko" ; do
        [ -f "$extra" ] && cp -f "$extra" "$MODDIR/" || true
    done
    # 6c. drop DWARF (official vendor modules ship stripped; 130MB -> ~25MB).
    #     keep .symtab + __ksymtab so modinfo/depmod/insmod still work.
    find "$MODDIR" -name '*.ko' -exec "$LLVM_PREFIX/bin/llvm-strip" --strip-debug {} +
    echo "modules staged: $(find "$MODDIR" -maxdepth 1 -name '*.ko' | wc -l) x .ko, $(du -sh "$MODDIR" | cut -f1)"

    # Prune the module set BEFORE depmod runs, so that modules.alias /
    # modules.dep / modules.load come out exactly like the vendor image
    # instead of being patched afterwards.
    # Make sure the TEE trio is staged before depmod, so the metadata and
    #       the load order see them.  tee.ko lives in the kernel tree, the other
    #       two in the module tree.
    [ -f "$MOD_OUT/drivers/tee/tee.ko" ] && cp -f "$MOD_OUT/drivers/tee/tee.ko" "$MODDIR/tee.ko"
    for _m in optee mtk_boot; do
        _src=$(find "$M" -name "$_m.ko" -print -quit 2>/dev/null)
        [ -n "$_src" ] && cp -f "$_src" "$MODDIR/$_m.ko"
    done
    # 6c-bis. This tree builds every platform variant, so modules for other
    #   silicon end up staged here.  Their clock, cmdq, devapc, pinctrl and
    #   scpsys providers can never bind on this SoC; drop them before depmod
    #   runs so the dependency metadata never mentions them.
    #
    #   The mmqos / slbc / mml / mm-monitor providers stay: shared drivers
    #   (notably the display stack) link against symbols they export, and
    #   removing them makes those shared modules unresolvable, which the prune
    #   step then cascades into a display driver that is never loaded.
    for _f in "$MODDIR"/*mt6895*.ko; do
        case "$_f" in
            *mmqos*|*slbc*|*mml*|*mm-monitor*) continue ;;
        esac
        rm -f "$_f"
    done
    
    # 6c-ter. regulator-vibrator is not used on ares (no haptic driver binds
     #   it) and its probe is unverified on 6.12.  Drop it here, before depmod
     #   runs, so modules.dep and the generated modules.load never mention it.
     #   It is still built in the out-of-tree step, just not staged here.
     rm -f "$MODDIR"/regulator-vibrator.ko
    # 6c-quater. The type-c port controller now stays on modules.load: its
    #   file is staged and its only module dependencies (charger_class at the
    #   top, tcpc_class in the middle) are loaded long before it.  A listed
    #   module that cannot be loaded is fatal for first-stage init, which is
    #   why the file has to be present in the image.

    # 6d. depmod in a temp version dir, then flatten the metadata
    local VER="$KVER"
    ( cd "$MODDIR"
      rm -rf "$VER"; mkdir -p "$VER" && cp *.ko "$VER/"
      depmod -b "$RD" "$VER" 2>&1 || true
      for f in modules.dep modules.alias modules.softdep modules.symbols modules.builtin modules.devname; do
          [ -f "$VER/$f" ] && cp -f "$VER/$f" .
      done
      sed -i "s|$VER/||g" modules.dep
      rm -rf "$VER" )

    # 6e. inject DT pseudo-dependencies depmod cannot see (same class of bug as
    python3 - "$MODDIR/modules.dep" <<'PYEOF'
import sys, os
p = sys.argv[1]
here = os.path.dirname(p)
rules = {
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

    # 6g-ter2. Deterministic order for the battery/charger chain.  These
    #     drivers find each other by power supply name or phandle at run
    #     time, which depmod cannot express, so without this the battery
    #     core can probe before its gauge or charger exists and then never
    #     registers.
    python3 - "$MODDIR/modules.load" <<'PYEOF'
import sys
p = sys.argv[1]
chain = ['mtk-lpm', 'mtk-lpm-plat-v1',
         'mt6360-adc', 'mt635x-auxadc', 'pmic_lbat_service', 'rtc-mt6397',
         'mt6359p_battery', 'mtk_charger_algorithm_class', 'mt6360_pmu_chg',
         'mtk_charger_framework', 'mtk_battery_manager',
         'mtk_battery_oc_throttling']
mods = [l.strip() for l in open(p) if l.strip()]
present = [m for m in chain if m in mods]
mods = [m for m in mods if m not in present] + present
open(p, 'w').write("\n".join(mods) + "\n")
PYEOF
    # 6g-ter. The connectivity stack goes last.  conninfra probes with
    #     platform_driver_probe(), which gives up with -ENODEV instead of
    #     deferring, so every supplier it needs (power domains, PMIC, EMI,
    #     ccci_util) has to be up already.  Keeping the whole stack at the end
    #     of the list reproduces the order verified on hardware: conninfra
    #     lands third from last, after the display, GPU and clock drivers.
    python3 - "$MODDIR/modules.load" <<'PYEOF'
import sys
p = sys.argv[1]
mods = [l.strip() for l in open(p) if l.strip()]
tail = ['rfkill', 'cfg80211', 'libarc4', 'mac80211', 'ccci_util_lib',
        'connsys_glue', 'conninfra', 'bt_drv_stub', 'wlan_drv_gen4m_6893']
present = [m for m in tail if m in mods]
mods = [m for m in mods if m not in present] + present
open(p, 'w').write('\n'.join(mods) + '\n')
PYEOF
    # 6g-bis. 删掉符号解析不了的模块。
    #   first-stage init 在非 recovery 模式是 strict 的：任何一个模块加载失败
    #   -> LOG(FATAL) -> reboot_target=recovery -> 死循环。2026-10-17 的 ramoops
    #   日志里就是 mtk_bp_thl 缺 ccci_* 之后 13ms 开始 device_shutdown()。
    #   脚本同时删掉依赖它们的模块（依赖坏了同样加载不了）。
    if [ -f "$M/scripts/prune_unloadable.py" ]; then
        run_step prune_modules python3 "$M/scripts/prune_unloadable.py" \
            "$MODDIR" "$MOD_OUT/Module.symvers" --apply
    fi

    # ares: usb_dp_selector.ko cannot load (mtk_dp symbols are missing), so keep
    #       it out of the load lists but leave modules.dep/.alias alone - the
    #       vendor image has exactly that shape.
    for _f in modules.load modules.load.recovery; do
        [ -f "$MODDIR/$_f" ] && sed -i -e '/^usb_dp_selector$/d' -e '/^usb_dp_selector\.ko$/d' "$MODDIR/$_f"
    done

    # The ST54 NFC/eSE stack is built again, but neither module is in the
    # vendor's modules.load -- without this they get staged and never loaded,
    # the SE HAL finds no driver, and its TA spins on foreign interrupts while
    # holding the global tee_mutex (which starves keymaster and keystore).
    python3 - "$MODDIR/modules.load" <<'PYEOF'
import sys
p = sys.argv[1]
mods = [l.strip() for l in open(p) if l.strip()]
want = ['st21nfc', 'st54spi']
missing = [m for m in want if m not in mods]
if missing:
    try:
        i = mods.index('spi-mt65xx') + 1
    except ValueError:
        i = len(mods)
    mods[i:i] = missing
    open(p, 'w').write('\n'.join(mods) + '\n')
    print("  NFC modules inserted after spi-mt65xx: %s" % " ".join(missing))
else:
    print("  NFC modules already listed")
PYEOF

    # the TEE stack must be loaded before the display driver, in the order
    #       mtk_boot -> tee -> isee -> optee.
    #         tee    generic TEE core (drivers/tee/tee_core.c).  Built in the
    #                kernel tree, so it is a .ko here; exports tee_device_* and
    #                tee_client_*, which is the API mitee links against.
    #         isee   Microtrust TEEI-400 (drivers/tee/teei/400).  Self-contained:
    #                it carries its own tee core and exports isee_*/isee_client_*
    #                only, so it neither needs nor conflicts with tee.ko.
    #                Owns the SMC conduit the MT6893 secure world implements and
    #                registers /dev/teei_client.
    #         optee  mainline OP-TEE via mitee.  Depends on tee.ko; both stacks
    #                coexist (mitee serves the standard OP-TEE TAs on /dev/tee0
    #                while isee serves the MTK private TAs).
    python3 - "$MODDIR" <<'PYEOF'
import io, os, sys
moddir = sys.argv[1]
have = set(f[:-3] for f in os.listdir(moddir) if f.endswith(".ko"))
order = ("mtk_boot", "tee", "isee", "optee")
tee = [m for m in order if m in have]
if "tee" in tee:
    for name in ("modules.load", "modules.load.recovery"):
        p = os.path.join(moddir, name)
        if not os.path.exists(p):
            continue
        lines = [l.strip() for l in io.open(p) if l.strip()]
        lines = [l for l in lines if (l[:-3] if l.endswith(".ko") else l) not in order]
        try:
            i = lines.index("mediatek-drm")
        except ValueError:
            i = len(lines)
        lines[i:i] = tee
        io.open(p, "w").write("\n".join(lines) + "\n")
    # dependency normalisation: only optee.ko (mitee) sits on top of tee.ko's
    # exports.  isee.ko is deliberately left alone -- it carries its own tee
    # core, so a forced tee.ko dependency would block it whenever tee.ko fails
    # to load even though it does not need it.
    dep = os.path.join(moddir, "modules.dep")
    if os.path.exists(dep):
        d = io.open(dep).read().splitlines()
        out, seen = [], set()
        for l in d:
            head = l.split(":", 1)[0].strip()
            if head == "optee.ko":
                seen.add(head)
                rest = l.split(":", 1)[1].strip()
                if "tee.ko" not in rest.split():
                    l = head + ": tee.ko" + ((" " + rest) if rest else "")
            out.append(l)
        if "optee.ko" not in seen and os.path.exists(os.path.join(moddir, "optee.ko")):
            out.append("optee.ko: tee.ko")
        io.open(dep, "w").write("\n".join(out) + "\n")
    print("  TEE stack placed before mediatek-drm: %s" % " ".join(tee))
else:
    print("  TEE modules incomplete: %s" % " ".join(tee))
PYEOF

    # recovery reads modules.load.recovery, not modules.load
    cp -f "$MODDIR/modules.load" "$MODDIR/modules.load.recovery"

    echo "modules.load: $(wc -l < "$MODDIR/modules.load") entries"
    head -20 "$MODDIR/modules.load" | sed 's/^/    /'

    # 6g-2. early firmware.  conninfra is loaded from this ramdisk by the
    #       first stage init, before /vendor is mounted, so the config file it
    #       reads through request_firmware_direct() has to live in the ramdisk.
    local FWEXTRA
    FWEXTRA="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/firmware-extra"
    if [ -d "$FWEXTRA" ]; then
        mkdir -p "$RD/lib/firmware"
        cp -f "$FWEXTRA"/* "$RD/lib/firmware/" 2>/dev/null || true
        echo "ramdisk firmware: $(ls "$RD/lib/firmware" 2>/dev/null | tr '\n' ' ')"
    fi

    # 6h. repack.  Names are stored without a leading "./" to match the
    #     original archive (its first entry is "acct", not "./acct").
    ( cd "$RD" && find . -mindepth 1 -printf '%P\n' | cpio -o -H newc --quiet ) > "$WORK/ramdisk_new.cpio"
    local new_sz old_sz
    new_sz=$(stat -c %s "$WORK/ramdisk_new.cpio")
    old_sz=$(stat -c %s "$RAMDISK_CPIO")
    echo "ramdisk.cpio: $old_sz -> $new_sz bytes"
    [ "$new_sz" -ge "$old_sz" ] || echo "WARNING: new ramdisk shrank; modules may be missing"

    # keep the previous archive, then install the new one
    [ -f "$RAMDISK_CPIO.bak" ] || cp -f "$RAMDISK_CPIO" "$RAMDISK_CPIO.bak"
    cp -f "$WORK/ramdisk_new.cpio" "$RAMDISK_CPIO"

    # 6i. mirror the .ko into the on-disk ramdisk/ dir as well, so the modules
    #     are visible/editable from Windows and stay in sync if TIK5 repacks
    #     from the directory instead of the archive.
    mkdir -p "$BOOT_DIR/ramdisk/lib/firmware"
    if [ -d "$FWEXTRA" ]; then
        cp -f "$FWEXTRA"/* "$BOOT_DIR/ramdisk/lib/firmware/" 2>/dev/null || true
    fi
    mkdir -p "$BOOT_DIR/ramdisk/lib/modules"
    rm -f "$BOOT_DIR/ramdisk/lib/modules"/*.ko "$BOOT_DIR/ramdisk/lib/modules"/modules.* 2>/dev/null || true
    find "$MODDIR" -maxdepth 1 -name '*.ko' -exec cp -f {} "$BOOT_DIR/ramdisk/lib/modules/" \;
    # tee.ko is built in the kernel tree (CONFIG_TEE=m) but is not part of the
    # module install tree; optee.ko (MITEE) depends on it.
    for k in "$(dirname "$0")/out/drivers/tee/tee.ko" \
             "$(dirname "$0")/kernel_device_modules-6.12/out/drivers/tee/tee.ko" \
             "$BOOT_DIR/../out/drivers/tee/tee.ko"; do
        if [ -f "$k" ]; then
            cp -f "$k" "$BOOT_DIR/ramdisk/lib/modules/"
            echo "packaged $(basename "$k") from $k"
            break
        fi
    done
    for f in modules.dep modules.alias modules.softdep modules.symbols modules.load modules.load.recovery; do
        [ -f "$MODDIR/$f" ] && cp -f "$MODDIR/$f" "$BOOT_DIR/ramdisk/lib/modules/" || true
    done
    

    echo "mirrored to $BOOT_DIR/ramdisk/lib/modules"
}

stage() {
    log "6/7 stage .ko -> boot ramdisk /lib/modules"
    run_step stage body_stage
}

# --- bootdir ----------------------------------------------------------------
body_bootdir() {
    # TIK5's boot/ holds the *uncompressed* arm64 Image (its first word is the
    # "b stext" branch, not 1f8b) - TIK5 gzips it itself when it packs boot.img.
    # So hand it Image, not Image.gz.
    cp -f "$MOD_OUT/arch/arm64/boot/Image" "$BOOT_DIR/kernel"
    # the overlay is ours; the BASE is not (see the DTS section in the header)
    cp -f "$WORK/dts/ares.dtbo"  "$BOOT_DIR/kernel_dtb"   # ARES board overlay
    # The shipped base DTB *is* this tree's mt6893.dtb (verified: its md5 equals
    # out/dts/mt6893.dtb), so it must be refreshed from the DTS sources - that is
    # where board level nodes such as the display scanout reservation live.  The
    # old guard kept the file untouched whenever ares.dtbo failed to apply, which
    # silently dropped every mt6893.dtb change: the bootloader boots the base with
    # the vendor dtbo partition on top and never applies boot/kernel_dtb.
    cp -f "$WORK/dts/mt6893.dtb" "$BOOT_DIR/dtb"
    echo "boot/dtb  <- freshly built mt6893.dtb ($(stat -c %s "$BOOT_DIR/dtb") bytes)"
    if [ "${DTS_BASE_OK:-0}" -ne 1 ]; then
        echo "  note: ares.dtbo does not apply onto this base (kernel_dtb is"
        echo "        shipped but never applied by the bootloader, so this is"
        echo "        informational only)."
    fi
    ls -la "$BOOT_DIR/kernel" "$BOOT_DIR/dtb" "$BOOT_DIR/kernel_dtb" "$BOOT_DIR/ramdisk.cpio"
    echo "repack boot.img with TIK5, then flash boot only."
}

bootdir() {
    log "7/7 update $BOOT_DIR (kernel / dtb / kernel_dtb) for TIK5"
    run_step bootdir body_bootdir
}

# --- optional vendor partition route ----------------------------------------
body_vendor() {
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
    echo "wrote $VENDOR_INIT_DIR/init.ares.modules.rc + $DEVICE/vendor/etc/init.insmod.cfg"
    echo "NOTE: needs vendor.img -> super.img repack and a super flash"
}

vendor() {
    log "V/7 vendor: install .ko -> $VENDOR_MODULE_DIR + trigger rc"
    run_step vendor body_vendor
}

# ---------------------------------------------------------------------------
# Run
# ---------------------------------------------------------------------------
preflight
if [ "$CLEAN_LOGS" -eq 1 ]; then
    purge_old_logs
fi
if [ "$SKIP_CLEAN" -eq 1 ]; then
    log_raw "1/7 clean skipped - incremental build (--clean wipes $OUT, --clean-all also wipes old logs)"
else
    log "1/7 clean $OUT + module tree artifacts"
    run_step clean body_clean
fi
if [ "$WIFI_ONLY" -eq 1 ]; then
    config
    wifi_modules
elif [ "$MODULES_ONLY" -eq 1 ]; then
    config
    modules
else
    if [ -n "${GKI_OUT:-}" ]; then
        SKIP="${SKIP},KERNEL,DTS,"
        log_raw "GKI mode: kernel + dts skipped, using $MOD_OUT"
    fi
    config
    skip KERNEL  || kernel
    skip MODULES || modules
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
echo "build logs: $WORK   (stable path: $LAST_LOG_LINK)"
ls -la "$WORK"/*.log 2>/dev/null | awk '{printf "  %8s  %s\n", $5, $9}'
echo -e "\033[1;32m[$(fmt_ts)] total build time: $(fmt_dur $(( BUILD_END_EPOCH - BUILD_START_EPOCH )))\033[0m"
