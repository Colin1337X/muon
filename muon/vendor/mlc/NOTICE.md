# Muon MLC compatibility dependencies

Muon uses standalone packages published by MLC AI to execute compiled model artifacts. The TVM browser host exposes a small cache adapter hook so Muon can store compressed weight shards. For the tokenizer and grammar packages, Muon stores the original WASM binaries as separate local files and changes the browser loaders to fetch them from the same directory.

| File | Package | Version |
| --- | --- | --- |
| tvm.mjs | @mlc-ai/web-runtime | 0.28.0-dev2 |
| tokenizers.mjs, tokenizers.wasm | @mlc-ai/web-tokenizers | 0.1.6 |
| grammar.mjs, grammar.wasm | @mlc-ai/web-xgrammar | 0.1.27 |

Upstream projects are [Apache TVM](https://github.com/apache/tvm), [tokenizers-cpp](https://github.com/mlc-ai/tokenizers-cpp), and [XGrammar](https://github.com/mlc-ai/xgrammar). See the adjacent licenses and TVM notice. Muon's Gemma prompt and tool parser use the Gemma 4 protocol as implemented by the Apache-licensed [WebLLM Gemma adapter](https://github.com/mlc-ai/web-llm/blob/main/src/gemma4_tools.ts).

Muon preserves model identifiers, package URLs, and device information from the Apache-licensed MLC catalog distributed by earlier Muon builds. The catalog is model data.
