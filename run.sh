#!/bin/bash
# Run the viewer. On WSL this selects the NVIDIA GPU; the default there is a software renderer.
cd "$(dirname "$0")"
if grep -qi microsoft /proc/version 2>/dev/null; then export GALLIUM_DRIVER=d3d12 MESA_D3D12_DEFAULT_ADAPTER_NAME=${MESA_D3D12_DEFAULT_ADAPTER_NAME:-NVIDIA}; fi
[ -x build/viewer ] || ./build.sh
exec build/viewer "$@"
