from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import os
from pathlib import Path
import subprocess
import webbrowser

handler = partial(SimpleHTTPRequestHandler, directory=Path(__file__).resolve().parent)
with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server:
    url = f"http://127.0.0.1:{server.server_port}/"
    print(f"Open in desktop Chrome: {url}\nKeep this window open during flashing.", flush=True)
    opened = False
    if os.name == "nt":
        for key in ("ProgramFiles", "ProgramFiles(x86)", "LOCALAPPDATA"):
            root = os.environ.get(key)
            chrome = Path(root) / "Google/Chrome/Application/chrome.exe" if root else None
            if chrome and chrome.is_file():
                subprocess.Popen([str(chrome), url])
                opened = True
                break
    if not opened:
        webbrowser.open(url)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
