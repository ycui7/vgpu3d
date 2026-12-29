#!/bin/bash
# Local UMD build (same as build_umd.sh, minus the vkd3d prerequisite/check).
set -eu
R=/workspace/driver; M=$R/upstream/triton/mesa; N=$M/src/virtio/neptune; O=$R/out/umd3d-build; P=$R/out/umd3d
T=x86_64-w64-mingw32; DLL=vgpu_d3d11; DX=dxvk; EXP="OpenAdapter10_2
    OpenAdapter12"
mkdir -p $O $P
CC=$T-gcc-posix
CFLAGS="-O2 -g -std=gnu11 -DWIN32_LEAN_AND_MEAN -DCOBJMACROS -DVGPU_DXVK_INPROC -DD3D11_IA_VERTEX_INPUT_STRUCTURE_ELEMENTS_COMPONENTS=32 -D__WINE_D3D10EFFECT_H -I$O -I$R/out/winddk -include vgpu_mingw_ddk.h -include stddef.h -I$N/triton -I$N -I$M/src -I$M/include -I$M/src/util -I$M/src/virtio -Wno-unused-function"
objs=()
for f in tritonDDI tritonResource tritonView tritonState tritonShader tritonDxbc tritonQuery \
         tritonDxgi tritonPresent tritonKm tritonHostCaps \
         tritonDDI12 tritonResource12 tritonDescriptor12 tritonList12 tritonPipeline12 tritonPresent12 tritonQueue12 \
         tritonDxil; do
  $CC $CFLAGS -c -o $O/$f.o $N/triton/$f.c
  objs+=($O/$f.o)
done
for f in vgpu_triton_backend; do
  $CC $CFLAGS -c -o $O/$f.o $R/src/umd3d/$f.c
  objs+=($O/$f.o)
done
objs+=($O/vgpu_d3d12_backend.o $O/extra_guids.o)
printf 'LIBRARY %s.dll\nEXPORTS\n    %b\n' $DLL "$EXP" > $O/vgpu_d3d11.def
$CC -shared -o $O/$DLL.dll "${objs[@]}" $O/vgpu_d3d11.def -Wl,--allow-multiple-definition -static -ldxguid -luuid -lgdi32 -luser32 -lole32 -ladvapi32
$T-strip -o $P/$DLL.dll $O/$DLL.dll
cp $R/out/$DX/${DX}_d3d11.dll $R/out/$DX/${DX}_dxgi.dll $P/
ls -la $P
