#!/usr/bin/env python3
"""Build a pfSense pkg and a source tarball for a GitHub release.

Usage: python3 scripts/build-pkg.py 1.2.0
"""

import hashlib
import io
import json
import os
import re
import shutil
import sys
import tarfile
import tempfile
import urllib.parse
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ABIS = {
    "14": ("FreeBSD:14:amd64", "freebsd:14:x86:64"),
    "15": ("FreeBSD:15:amd64", "freebsd:15:x86:64"),
    "16": ("FreeBSD:16:amd64", "freebsd:16:x86:64"),
}
SHARE_SCRIPTS = [
    "healthcheck.sh",
    "configtest.sh",
    "tgproxy-fetch.sh",
    "orch-strategies-fetch.sh",
    "rotate-zapret2-log.sh",
]


def die(message: str) -> None:
    print(f"build-pkg: {message}", file=sys.stderr)
    sys.exit(1)


def read_backend() -> tuple[str, str]:
    text = (ROOT / "install.sh").read_text(encoding="utf-8")
    version = re.search(r'^ZAPRET2_VERSION="([^"]+)"', text, re.M)
    url = re.search(r'^ZAPRET2_URL="([^"]+)"', text, re.M)
    if not version or not url:
        die("install.sh is missing ZAPRET2_VERSION or ZAPRET2_URL")
    backend = version.group(1)
    return backend, url.group(1).replace("${ZAPRET2_VERSION}", backend)


def download(url: str, dest: Path) -> None:
    print(f"downloading {url}")
    request = urllib.request.Request(url, headers={"User-Agent": "pfSense-pkg-zapret2"})
    with urllib.request.urlopen(request, timeout=120) as response:
        dest.write_bytes(response.read())


def copy_file(src: Path, dest: Path) -> None:
    dest.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(src, dest)


def mode_for(rel: str) -> int:
    name = rel.rsplit("/", 1)[-1]
    if name in {"dvtws2", "zapret2", "zapret2.sh", "zapret2_tgproxy", "zapret2_tgproxy.sh"}:
        return 0o555
    if name.endswith(".sh") or name.startswith("900.zapret2-"):
        return 0o555
    if name == "tgproxy_run.py":
        return 0o755
    return 0o644


def stage_tree(stage: Path, backend_tar: Path) -> None:
    with tarfile.open(backend_tar, "r:gz") as archive:
        archive.extractall(stage / "_backend", filter="data")
    backend_root = next(p for p in (stage / "_backend").iterdir() if p.is_dir())
    binary = next(backend_root.joinpath("binaries").rglob("dvtws2"), None)
    if binary is None or not binary.is_file():
        die("dvtws2 was not found in the zapret2 tarball")
    copy_file(binary, stage / "usr/local/bin/dvtws2")
    lua_dir = stage / "usr/local/etc/zapret2"
    for lua_name in ("zapret-lib.lua", "zapret-antidpi.lua", "zapret-auto.lua"):
        found = next(backend_root.rglob(lua_name), None)
        if found is None or not found.is_file():
            if lua_name == "zapret-auto.lua":
                continue
            die(f"{lua_name} was not found in the zapret2 tarball")
        copy_file(found, lua_dir / lua_name)
    shutil.rmtree(stage / "_backend")

    files_root = ROOT / "files"
    for path in files_root.rglob("*"):
        if not path.is_file():
            continue
        if "__pycache__" in path.parts or path.suffix == ".pyc":
            continue
        rel = path.relative_to(files_root).as_posix()
        if rel.startswith("usr/local/etc/zapret2/lists/"):
            dest = stage / "usr/local/share/zapret2/lists" / path.name
        else:
            dest = stage / rel
        copy_file(path, dest)

    share = stage / "usr/local/share/zapret2"
    for name in SHARE_SCRIPTS:
        copy_file(ROOT / "scripts" / name, share / name)
    copy_file(ROOT / "scripts" / "pkg-register.php", share / "pkg-register.php")

    xml = (ROOT / "pkg" / "zapret2.xml").read_text(encoding="utf-8")
    version = os.environ["ZAPRET2_PKG_VERSION"]
    xml = re.sub(r"<version>.*?</version>", f"<version>{version}</version>", xml, count=1)
    xml_path = stage / "usr/local/pkg/zapret2.xml"
    xml_path.parent.mkdir(parents=True, exist_ok=True)
    xml_path.write_text(xml, encoding="utf-8", newline="\n")


def file_entries(stage: Path) -> list[tuple[str, Path, int]]:
    entries = []
    for path in sorted(stage.rglob("*")):
        if path.is_file():
            rel = path.relative_to(stage).as_posix()
            entries.append(("/" + rel, path, mode_for(rel)))
    return entries


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def manifest(entries: list[tuple[str, Path, int]], version: str, abi: str, arch: str, scripts: dict[str, str]) -> dict:
    files = {}
    flatsize = 0
    for pkg_path, path, mode in entries:
        flatsize += path.stat().st_size
        files[urllib.parse.quote(pkg_path)] = {
            "sum": sha256(path),
            "uname": "root",
            "gname": "wheel",
            "perm": f"{mode:04o}",
        }
    encoded_scripts = {
        name: urllib.parse.quote(body, safe="")
        for name, body in scripts.items()
    }
    return {
        "name": "pfSense-pkg-zapret2",
        "origin": "sysutils/pfSense-pkg-zapret2",
        "version": version,
        "comment": "pfSense GUI package for Zapret2 DPI bypass",
        "maintainer": "pfSense-pkg-zapret2@users.noreply.github.com",
        "www": "https://github.com/Rxup/pfSense-pkg-zapret2",
        "abi": abi,
        "arch": arch,
        "prefix": "/usr/local",
        "flatsize": flatsize,
        "licenselogic": "single",
        "licenses": ["BSD2CLAUSE"],
        "desc": (
            "GUI for zapret2 on pfSense. The package installs dvtws2, "
            "the Services menu, and the Telegram proxy helper."
        ),
        "categories": ["sysutils"],
        "files": files,
        "scripts": encoded_scripts,
    }


def add_bytes(archive: tarfile.TarFile, name: str, payload: bytes) -> None:
    info = tarfile.TarInfo(name)
    info.size = len(payload)
    info.mode = 0o644
    info.uid = 0
    info.gid = 0
    info.uname = "root"
    info.gname = "wheel"
    archive.addfile(info, io.BytesIO(payload))


def write_pkg(stage: Path, dest: Path, document: dict, entries: list[tuple[str, Path, int]]) -> None:
    dest.parent.mkdir(parents=True, exist_ok=True)
    compact = {
        key: value
        for key, value in document.items()
        if key not in {"files", "scripts"}
    }
    with tarfile.open(dest, "w:xz") as archive:
        encoded = json.dumps(document, indent=1).encode("utf-8") + b"\n"
        compact_encoded = json.dumps(compact, indent=1).encode("utf-8") + b"\n"
        add_bytes(archive, "+COMPACT_MANIFEST", compact_encoded)
        add_bytes(archive, "+MANIFEST", encoded)
        for pkg_path, path, mode in entries:
            info = tarfile.TarInfo(pkg_path.lstrip("/"))
            info.size = path.stat().st_size
            info.mode = mode
            info.uid = 0
            info.gid = 0
            info.uname = "root"
            info.gname = "wheel"
            info.type = tarfile.REGTYPE
            with path.open("rb") as handle:
                archive.addfile(info, handle)


def source_mode(rel: str) -> int:
    name = rel.rsplit("/", 1)[-1]
    if name.endswith(".sh") or name in {"zapret2", "zapret2_tgproxy"} or name.startswith("900.zapret2-"):
        return 0o755
    return 0o644


def write_source(dest: Path, version: str, backend_tar: Path) -> None:
    prefix = f"pfSense-pkg-zapret2-{version}"
    include_names = [
        "install.sh",
        "uninstall.sh",
        "Makefile",
        "LICENSE",
        "README.md",
        "INSTALL.md",
        "UNINSTALL.md",
        "SECURITY.md",
        "pkg-descr",
    ]
    roots = ["pkg", "files", "scripts", "examples"]
    paths: list[tuple[str, Path]] = []
    for name in include_names:
        candidate = ROOT / name
        if candidate.is_file():
            paths.append((f"{prefix}/{name}", candidate))
    for folder in roots:
        base = ROOT / folder
        if not base.is_dir():
            continue
        for path in sorted(base.rglob("*")):
            if not path.is_file():
                continue
            if "__pycache__" in path.parts or path.suffix == ".pyc":
                continue
            rel = path.relative_to(ROOT).as_posix()
            paths.append((f"{prefix}/{rel}", path))
    paths.append((f"{prefix}/vendor/zapret2-backend.tar.gz", backend_tar))

    with tarfile.open(dest, "w:gz") as archive:
        for arcname, path in paths:
            info = tarfile.TarInfo(arcname)
            info.size = path.stat().st_size
            info.mode = source_mode(arcname)
            info.uid = 0
            info.gid = 0
            info.type = tarfile.REGTYPE
            with path.open("rb") as handle:
                archive.addfile(info, handle)


def main() -> None:
    if len(sys.argv) != 2 or not re.fullmatch(r"[0-9A-Za-z][0-9A-Za-z.]*", sys.argv[1]):
        die("usage: build-pkg.py <version>  (digits, letters, dots; no leading v)")
    version = sys.argv[1]
    os.environ["ZAPRET2_PKG_VERSION"] = version
    backend_version, backend_url = read_backend()
    dist = ROOT / "dist"
    if dist.exists():
        shutil.rmtree(dist)
    dist.mkdir()

    with tempfile.TemporaryDirectory(prefix="zapret2-pkg-") as tmp:
        tmp_path = Path(tmp)
        backend_tar = tmp_path / "zapret2-backend.tar.gz"
        download(backend_url, backend_tar)
        stage = tmp_path / "stage"
        stage.mkdir()
        stage_tree(stage, backend_tar)
        entries = file_entries(stage)
        if not any(path.endswith("/usr/local/bin/dvtws2") for path, _, _ in entries):
            die("staged package has no dvtws2")
        scripts = {
            "post-install": (ROOT / "scripts" / "pkg-post-install.sh").read_text(encoding="utf-8"),
            "pre-deinstall": (ROOT / "scripts" / "pkg-pre-deinstall.sh").read_text(encoding="utf-8"),
        }
        sums = []
        for major, (abi, arch) in ABIS.items():
            document = manifest(entries, version, abi, arch, scripts)
            dest = dist / f"pfSense-pkg-zapret2-{version}-freebsd{major}.pkg"
            write_pkg(stage, dest, document, entries)
            sums.append((dest.name, sha256(dest)))
            print(f"wrote {dest.name} abi={abi}")
        source = dist / f"pfSense-pkg-zapret2-{version}.tar.gz"
        write_source(source, version, backend_tar)
        sums.append((source.name, sha256(source)))
        print(f"wrote {source.name} backend={backend_version}")
        lines = [f"{digest}  {name}" for name, digest in sums]
        (dist / "SHA256SUMS").write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
