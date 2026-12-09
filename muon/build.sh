#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
out=${1:-dist/muon}
runtime=muon/vendor/webllm/index.mjs
python3 - "$runtime" <<'PY'
import hashlib
import pathlib
import sys

path = pathlib.Path(sys.argv[1])
expected = "af92ad76c3dde7987ea57c467f8946a6219bab43ffdbfd3e5a826f2082e05c6b"
if hashlib.sha256(path.read_bytes()).hexdigest() != expected:
    sys.exit("The bundled WebLLM runtime does not match the pinned Muon build.")
PY
mkdir -p "$out"
emcc -std=c23 -Oz -flto -D_POSIX_C_SOURCE=200809L -D_XOPEN_SOURCE=700 -D_GNU_SOURCE \
  -DMUON_BROWSER -DNEUTRINO_VERSION='"0.22.4-muon"' -Isrc -Ithird_party/cjson \
  --no-entry -sMODULARIZE -sEXPORT_ES6 -sENVIRONMENT=worker -sALLOW_MEMORY_GROWTH \
  -sSTACK_SIZE=4194304 -sASYNCIFY_STACK_SIZE=65536 \
  -sDYNAMIC_EXECUTION=0 -sASYNCIFY -sEXPORTED_FUNCTIONS=_malloc,_free \
  -sEXPORTED_RUNTIME_METHODS=ccall,HEAPU8 \
  src/{main,workspace,terminal,memory,facts,world,world_compile,world_catalog,world_sources,world_plan,ui,web,simulation,scenario,parameter,physics,rigid,rigid_spin,spill,runoff,physics_flow,physics_models,mass_transfer,measurements,prose,prompt,session,party}.c \
  third_party/cjson/cJSON.c muon/{inference,platform}.c -o "$out/core.mjs"
emcc -std=c23 -O3 --no-entry -sMODULARIZE -sEXPORT_ES6 -sENVIRONMENT=worker \
  -sINITIAL_MEMORY=2097152 -sALLOW_MEMORY_GROWTH -sMAXIMUM_MEMORY=67108864 \
  -sDYNAMIC_EXECUTION=0 -sEXPORTED_FUNCTIONS=_malloc,_free,_muon_sample \
  -sEXPORTED_RUNTIME_METHODS=HEAPF32,HEAP32 muon/sampling.c -o "$out/sampling.mjs"
cp muon/web/* "$out/"
mkdir -p "$out/vendor/webllm"
cp muon/vendor/webllm/* "$out/vendor/webllm/"
mkdir -p "$out/vendor/mlc"
cp muon/vendor/mlc/* "$out/vendor/mlc/"
cp muon/README.md "$out/README.md"
cp muon/{serve.py,Start-Muon.cmd} "$out/"
cp LICENSE "$out/LICENSE"
cp third_party/cjson/LICENSE "$out/LICENSE-cJSON"
