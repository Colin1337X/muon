"""Serve the extracted Muon app on its local OPFS origin."""
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import argparse
import webbrowser


class Handler(SimpleHTTPRequestHandler):
    extensions_map = {**SimpleHTTPRequestHandler.extensions_map,
                      ".mjs": "text/javascript", ".wasm": "application/wasm"}

    def __init__(self, *args, e4b_directory=None, **kwargs):
        self.e4b_directory = e4b_directory
        super().__init__(*args, **kwargs)

    def translate_path(self, path):
        translated = super().translate_path(path)
        local_path = Path(translated)
        mount = Path(self.directory) / "models" / "gemma-e4b"
        if self.e4b_directory and local_path.is_relative_to(mount):
            target = (self.e4b_directory / local_path.relative_to(mount)).resolve()
            if not target.is_relative_to(self.e4b_directory):
                raise FileNotFoundError("Model path escapes its directory")
            return str(target)
        return translated

    def send_head(self):
        try:
            return super().send_head()
        except FileNotFoundError:
            self.send_error(404)
            return None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=7047)
    parser.add_argument("--no-browser", action="store_true")
    parser.add_argument("--e4b-dir", type=Path, help="Serve an existing E4B package at /models/gemma-e4b/")
    args = parser.parse_args()
    directory = Path(__file__).resolve().parent
    e4b_directory = args.e4b_dir.resolve() if args.e4b_dir else None
    if e4b_directory and not all((e4b_directory / name).is_file() for name in
                                 ("mlc-model-manifest.json", "gemma4-e4b-q4f16_1-audio-fix-webgpu.wasm")):
        parser.error("--e4b-dir needs the HauhauCS E4B package folder with its manifest and matching WASM library.")
    url = f"http://127.0.0.1:{args.port}/"
    handler = partial(Handler, directory=str(directory), e4b_directory=e4b_directory)
    try:
        server = ThreadingHTTPServer(("127.0.0.1", args.port), handler)
    except OSError as error:
        parser.exit(1, f"Could not serve {url} ({error}). If Muon is already running, open that URL.\n")
    with server:
        print(f"Muon is open at {url} (Ctrl+C to stop)", flush=True)
        if not args.no_browser:
            webbrowser.open(url)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass


if __name__ == "__main__":
    main()
