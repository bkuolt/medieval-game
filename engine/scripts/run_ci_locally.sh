#!/usr/bin/env bash
set -euo pipefail

MODE="full"
for arg in "$@"; do
  case "$arg" in
    --quick|--fast) MODE="quick" ;;
    --full) MODE="full" ;;
    *)
      echo "Usage: $0 [--quick|--full]" >&2
      exit 1
      ;;
  esac
done

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ENGINE_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
REPO_ROOT="$(cd "${ENGINE_DIR}/.." && pwd)"
cd "${REPO_ROOT}"

echo "================================================================================"
echo "[Local CI Runner] Starting medieval-game + bgl-Engine CI Pipeline (mode: ${MODE})"
echo "================================================================================"

BUILD_DIR="build/Release"
LOCK_ARG=""
if [[ -f "conan.lock" ]]; then
  LOCK_ARG="--lockfile=conan.lock"
fi

echo "[Step 1/6] Checking C++23 formatting, layering, shader sync, and web scripts..."
if command -v python3 >/dev/null 2>&1; then
  python3 engine/scripts/check_layering.py
  python3 engine/scripts/check_shader_sync.py
fi
if command -v clang-format >/dev/null 2>&1; then
  find engine/src engine/tools engine/include engine/samples engine/tests games/*/src games/*/tests \( -name "*.cpp" -o -name "*.hpp" \) -print0 2>/dev/null | xargs -0 -r clang-format --dry-run -Werror
fi
if command -v node >/dev/null 2>&1; then
  node --check engine/scripts/compile_shaders_spirv.mjs
  for f in engine/web/js/*.js engine/web/app.js engine/web/gltf_worker.js; do
    node --check "$f"
  done
  (cd engine && node tests/test_web_unit.js && node tests/test_webgpu_path.js)
fi

if [[ "${MODE}" == "quick" ]]; then
  echo "[Local CI Runner] SUCCESS: Quick validation checks passed!"
  exit 0
fi

echo "[Step 2/6] Building standalone WebAssembly module (if Emscripten SDK is available)..."
if ! command -v em++ >/dev/null 2>&1 && [[ -f "/opt/emsdk/emsdk_env.sh" ]]; then
  # shellcheck disable=SC1091
  source "/opt/emsdk/emsdk_env.sh" >/dev/null 2>&1 || true
fi
if command -v em++ >/dev/null 2>&1; then
  bash engine/scripts/build_wasm.sh
else
  echo "  [SKIP] em++ not found; skipping local WASM rebuild."
fi

echo "[Step 3/6] Resolving dependencies via Conan 2.x..."
conan install . -s build_type=Release --build=missing ${LOCK_ARG}

echo "[Step 4/6] Configuring & building native targets..."
cmake -B "${BUILD_DIR}" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
  -DCMAKE_CXX_SCAN_FOR_MODULES=OFF \
  -DCMAKE_TOOLCHAIN_FILE="${BUILD_DIR}/generators/conan_toolchain.cmake" \
  -DBGL_BUILD_TESTING=ON
cmake --build "${BUILD_DIR}" -j"$(nproc)"

echo "[Step 5/6] Running CTest suite..."
ctest --test-dir "${BUILD_DIR}" --output-on-failure -E BrowserE2ETest

echo "[Step 6/6] Running native headless smoke checks..."
(cd engine && timeout 20s "../${BUILD_DIR}/asset_inspector" --backend vulkan --validation --headless assets/ToyCar.glb)
(cd engine && timeout 20s "../${BUILD_DIR}/asset_inspector" --backend webgpu --headless assets/ToyCar.glb)

echo "[Local CI Runner] SUCCESS: All CI pipeline stages passed cleanly!"
