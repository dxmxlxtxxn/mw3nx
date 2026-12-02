#!/usr/bin/env bash
# tools/build_mesa_linux.sh's two steps with self-built host dependencies instead of Ubuntu's clang-21 debs (for hosts
# where those packages cannot be installed):
#   LLVM_ROOT  the LLVM 21 release (llvm-config, clang, static LLVM libraries built as LTO bitcode: link with lld)
#   HOST_ROOT  SPIRV-Headers, SPIRV-Tools, SPIRV-LLVM-Translator (LLVMSPIRVLib + llvm-spirv), libclc (spirv-mesa3d)
#   DEVKITPRO  devkitA64 + libnx + portlibs/switch with zlib, expat, zstd and aarch64-none-elf-pkg-config
#   MESA_DIR   a mesa-switch checkout at 1a8c1a66d6f
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
MESA="${MESA_DIR:?}"
PATCHES="$(cd "$(dirname "$0")" && pwd)/mesa"
LLVM_ROOT="${LLVM_ROOT:?}"
HOST_ROOT="${HOST_ROOT:?}"
export DEVKITPRO="${DEVKITPRO:-$HOME/devkitpro}"
JOBS="${JOBS:-4}"
PATCH="$ROOT/patches/mesa-mw2nx.patch"

if git -C "$MESA" apply --check "$PATCH" 2>/dev/null; then git -C "$MESA" apply "$PATCH"; fi
git -C "$MESA" apply --check -R "$PATCH" 2>/dev/null || { echo "mesa-mw2nx.patch not applied" >&2; exit 1; }

export PATH="$LLVM_ROOT/bin:$HOST_ROOT/bin:$HOME/.cargo/bin:${EXTRA_PATH:+$EXTRA_PATH:}$PATH"
export LIBCLANG_PATH="$LLVM_ROOT/lib"
export LD_LIBRARY_PATH="$LLVM_ROOT/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"

GEN="$MESA/build/linux-gen"
mkdir -p "$GEN"
cat > "$GEN/pkg-config" <<EOS
#!/usr/bin/env bash
set -o pipefail
export PKG_CONFIG_DIR= PKG_CONFIG_PATH= PKG_CONFIG_SYSROOT_DIR= PKG_CONFIG_LIBDIR="$DEVKITPRO/portlibs/switch/lib/pkgconfig"
[ "\${1:-}" = --version ] && exec /usr/bin/pkg-config --version
/usr/bin/pkg-config --static "\$@" | sed 's|/opt/devkitpro|$DEVKITPRO|g'
EOS
chmod +x "$GEN/pkg-config"
cat > "$GEN/rustc" <<EOS
#!/usr/bin/env bash
case "\$*" in *meson-private/sanity.rs*) export MESA_SWITCH_RUST_TARGET= ;; esac
exec bash "$MESA/rustc-switch-wrapper.sh" "\$@"
EOS
chmod +x "$GEN/rustc"
sed -e "s|/opt/devkitpro/portlibs/switch/bin/aarch64-none-elf-pkg-config|$GEN/pkg-config|" \
    -e "s|/opt/devkitpro|$DEVKITPRO|g" \
    -e "s|'/usr/local/libexec/rustc'|'$GEN/rustc'|" \
    -e "s|'/usr/local/libexec/bindgen'|['sh', '$MESA/bindgen-switch-wrapper.sh']|" \
    "$MESA/switch_cross_file.txt" > "$GEN/cross.txt"
HOST_DIR="$MESA/builddir-native-linux-host"
cat > "$GEN/native.txt" <<EOS
[binaries]
mesa_clc = '$HOST_DIR/src/compiler/clc/mesa_clc'
vtn_bindgen2 = '$HOST_DIR/src/compiler/spirv/vtn_bindgen2'
cbindgen = '$HOME/.cargo/bin/cbindgen'
EOS
export MESA_SWITCH_RUST_TARGET=aarch64-unknown-linux-gnu
export MESA_SWITCH_RUSTC="$HOME/.cargo/bin/rustc"
export MESA_SWITCH_BINDGEN="$HOME/.cargo/bin/bindgen"
export SOURCE_DATE_EPOCH="$(git -C "$MESA" show -s --format=%ct HEAD)"
cd "$MESA"
# mw3nx's Mesa fixes (tools/mw3/mesa/*.patch), applied once.
for p in "$PATCHES/"*.patch; do
  git -C "$MESA" apply --reverse --check "$p" 2>/dev/null || git -C "$MESA" apply "$p"
done

if [ ! -x "$HOST_DIR/src/compiler/clc/mesa_clc" ] || [ ! -x "$HOST_DIR/src/compiler/spirv/vtn_bindgen2" ]; then
  wipe=(); [ -f "$HOST_DIR/meson-private/coredata.dat" ] && wipe=(--wipe)
  PKG_CONFIG_PATH="$HOST_ROOT/lib/pkgconfig:$HOST_ROOT/share/pkgconfig" CC=clang CXX=clang++ \
  CC_LD=lld CXX_LD=lld meson setup "$HOST_DIR" "${wipe[@]}" \
    --buildtype=release \
    -Dvulkan-drivers= -Dgallium-drivers= -Dshader-cache=disabled -Dplatforms= \
    -Dglx=disabled -Degl=disabled -Dopengl=false -Dgles1=disabled -Dgles2=disabled \
    -Dtools=[] -Dllvm=enabled -Dshared-llvm=disabled -Dmesa-clc=enabled -Dprecomp-compiler=enabled \
    -Dinstall-mesa-clc=true -Dcpp_rtti=false
  ninja -C "$HOST_DIR" -j "$JOBS" src/compiler/clc/mesa_clc src/compiler/spirv/vtn_bindgen2
fi

BUILD="$MESA/builddir-linux-switch"
DEST="$MESA/mesa-unified-install"
wipe=(); [ -f "$BUILD/meson-private/coredata.dat" ] && wipe=(--wipe)
PKG_CONFIG_PATH= meson setup "$BUILD" "${wipe[@]}" \
  --cross-file "$GEN/cross.txt" --native-file "$GEN/native.txt" \
  --default-library=static --prefix=/opt/devkitpro/portlibs/switch --libdir=lib \
  --buildtype=release -Doptimization=2 -Db_lto=false -Db_ndebug=true \
  -Dvulkan-drivers=nouveau -Dgallium-drivers= -Dgallium-rusticl=false -Dplatforms=switch \
  -Dglx=disabled -Degl=disabled -Dopengl=false -Dgles1=disabled -Dgles2=disabled \
  -Dvideo-codecs= -Dshader-cache=enabled -Dxmlconfig=enabled -Dexpat=enabled -Dtools=[] \
  -Dllvm=disabled -Dshared-glapi=disabled -Dshared-llvm=disabled \
  -Dmesa-clc=system -Dprecomp-compiler=system -Dcpp_rtti=false -Dbuild-tests=false
ninja -C "$BUILD" -j "$JOBS"
rm -rf -- "$DEST"
meson install -C "$BUILD" --destdir "$DEST"
SDK="$DEST/opt/devkitpro/portlibs/switch"
for pc in "$SDK"/lib/pkgconfig/*.pc; do sed -i 's|^prefix=.*|prefix=${pcfiledir}/../..|' "$pc"; done
[ -f "$SDK/lib/libvulkan.a" ] || { echo "no lib/libvulkan.a under $SDK" >&2; exit 1; }
cp "$DEVKITPRO/portlibs/switch/lib/libzstd.a" "$SDK/lib/" && cp "$DEVKITPRO/portlibs/switch/include/"{zstd.h,zstd_errors.h,zdict.h} "$SDK/include/"
echo "Vulkan SDK: $SDK"; ls -la "$SDK/lib/libvulkan.a"
