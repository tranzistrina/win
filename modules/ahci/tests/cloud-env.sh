# Optional example: source this file in the provisioned Linux package environment.
S=${TOOL_ROOT:?set TOOL_ROOT to your provisioned sysroot containing usr/}
export CC="$S/usr/lib/llvm-19/bin/clang" LINK="$S/usr/lib/llvm-19/bin/lld-link" XORRISO="$S/usr/bin/xorriso" QEMU="$S/usr/bin/qemu-system-aarch64" FIRMWARE="$S/usr/share/AAVMF"
export QEMU_MODULE_DIR="$S/usr/lib/x86_64-linux-gnu/qemu" QEMU_DATA_DIR="$S/usr/share/qemu" LD_LIBRARY_PATH="$S/usr/lib/x86_64-linux-gnu:$S/usr/lib/llvm-19/lib"
if [ -n "${CLANG_RESOURCE_DIR:-}" ]; then export CPPFLAGS="-resource-dir=$CLANG_RESOURCE_DIR"; fi
