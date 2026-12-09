"""Copy an MLC model package with losslessly gzip-compressed weight shards."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import gzip
import json
from pathlib import Path, PurePosixPath
import shutil
import tempfile


def compress_package(source, destination):
    source, destination = source.resolve(), destination.resolve()
    if destination.exists() or destination.is_relative_to(source):
        raise ValueError("Choose a new output folder outside the original model package.")
    manifest = json.loads((source / "tensor-cache.json").read_text(encoding="utf-8"))
    shards = {}
    for shard in manifest["records"]:
        path = PurePosixPath(shard["dataPath"])
        if path.is_absolute() or ".." in path.parts or path.suffix == ".gz" or "\\" in str(path):
            raise ValueError(f"Expected an uncompressed relative shard path: {path}")
        original = source / Path(path)
        if not original.resolve().is_relative_to(source) or original.stat().st_size != shard["nbytes"]:
            raise ValueError(f"Shard escapes the package or has the wrong size: {path}")
        shards[Path(path)] = shard["nbytes"]
        shard["dataPath"] = path.as_posix() + ".gz"

    with tempfile.TemporaryDirectory(prefix=".muon-weights-", dir=destination.parent) as staging:
        package = Path(staging) / "model"
        package.mkdir()
        excluded = set(shards) | {Path("tensor-cache.json")}
        for path in source.rglob("*"):
            relative = path.relative_to(source)
            if relative in excluded or any(part.startswith(".") for part in relative.parts):
                continue
            if path.is_file() and path.resolve().is_relative_to(source):
                copy = package / relative
                copy.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(path, copy)

        def compress(path):
            target = package / (path.as_posix() + ".gz")
            target.parent.mkdir(parents=True, exist_ok=True)
            with (source / path).open("rb") as raw, target.open("wb") as output:
                with gzip.GzipFile(fileobj=output, filename="", mode="wb", mtime=0, compresslevel=4) as zipped:
                    shutil.copyfileobj(raw, zipped, length=1024 * 1024)
            return target.stat().st_size

        with ThreadPoolExecutor(max_workers=4) as pool:
            size = sum(pool.map(compress, shards))
        (package / "tensor-cache.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
        package.rename(destination)
    return sum(shards.values()), size


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("destination", type=Path)
    args = parser.parse_args()
    try:
        before, after = compress_package(args.source, args.destination)
    except (OSError, ValueError, KeyError) as error:
        parser.exit(1, f"{error}\n")
    print(f"Weight shards: {before:,} bytes to {after:,} bytes")


if __name__ == "__main__":
    main()
