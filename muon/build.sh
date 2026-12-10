#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
out=${1:-dist/muon}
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
if [ -d "$out/vendor/webllm" ]; then
  rm -f -- "$out/vendor/webllm/"{index.mjs,NOTICE.md,LICENSE,LICENSE-buffer,LICENSE-loglevel,LICENSE-openai-node,LICENSE-process}
  rmdir -- "$out/vendor/webllm"
fi
mkdir -p "$out/vendor/mlc"
cp muon/vendor/mlc/* "$out/vendor/mlc/"
cp muon/README.md "$out/README.md"
cp muon/{serve.py,compress-weights.py,Start-Muon.cmd} "$out/"
cp LICENSE "$out/LICENSE"
cp third_party/cjson/LICENSE "$out/LICENSE-cJSON"
