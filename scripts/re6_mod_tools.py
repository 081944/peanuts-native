#!/usr/bin/env python3
"""RE6 PC-to-Switch mod toolkit: configure, build dependencies, check and convert."""
from __future__ import annotations

import argparse
import hashlib
import importlib.metadata
import io
import json
from pathlib import Path, PurePosixPath
import re
import shutil
import subprocess
import sys
import urllib.request
import zipfile

ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / "dm/games/01002A000CD48000/mod_port"
EDITOR = DATA / "vendor/re6-model-editor"
DEFAULT_CONFIG = ROOT / ".re6-mod.local.json"


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def lock():
    return json.loads((DATA / "dependencies.lock.json").read_text(encoding="utf-8"))


def external(path):
    path = path.resolve()
    if path.is_relative_to(ROOT):
        raise ValueError(f"Game data and build outputs must be outside the checkout: {path}")
    return path


def load_config(path):
    path = path.resolve()
    data = json.loads(path.read_text(encoding="utf-8-sig"))
    if data.get("schema_version") != 1:
        raise ValueError("Expected config schema_version 1")

    def resolve(value):
        if not isinstance(value, str) or not value.strip():
            raise ValueError("Every configured path must be a non-empty string")
        p = Path(value).expanduser()
        return external(p if p.is_absolute() else path.parent / p)

    result = {key: resolve(data[key]) for key in ("switch_romfs", "pc_original", "work_root")}
    result["pc_mods"] = {key: resolve(data["pc_mods"][key]) for key in ("ada", "qipao")}
    result["texconv"] = resolve(data["texconv"]) if data.get("texconv") else result["work_root"] / "tools/texconv.exe"
    return result


def verify_vendor():
    for name, expected in lock()["model_editor"]["files"].items():
        if digest(EDITOR / name) != expected:
            raise ValueError(f"Vendored dependency differs from its lock: {name}")


def check_encoder(config):
    path = config["texconv"]
    actual = digest(path)
    if actual == lock()["directxtex"]["accepted_reference_exe_sha256"]:
        return actual
    receipt = config["work_root"] / "tools/build.json"
    if receipt.is_file():
        record = json.loads(receipt.read_text(encoding="utf-8"))
        if (record.get("directxtex_commit") == lock()["directxtex"]["commit"]
                and record.get("texconv_sha256") == actual):
            return actual
    raise ValueError("Unregistered texconv executable; use build-tools or the pinned reference encoder")


def check_native(config):
    tools = config["work_root"] / "tools"
    record = json.loads((tools / "build.json").read_text(encoding="utf-8"))
    if digest(tools / "nvn_layout.dll") != record["nvn_layout_sha256"]:
        raise ValueError("Native verifier differs from its build receipt")
    for name, expected in record["layout_sources"].items():
        if digest(ROOT / name) != expected:
            raise ValueError("Native verifier sources changed; rebuild tools in a new work_root")


def doctor(config):
    verify_vendor()
    for name, version in lock()["python"].items():
        actual = importlib.metadata.version(name)
        if actual != version:
            raise ValueError(f"Expected {name}=={version}, found {actual}; install mod_port/requirements.txt")
        print(f"{name}: {actual}")
    for name, path in (("switch_romfs", config["switch_romfs"] / "nativeNXx64/arc/NX"),
                       ("pc_original", config["pc_original"] / "nativePC/arc/DX9"),
                       *((key, path / "nativePC/arc/DX9") for key, path in config["pc_mods"].items())):
        if not path.is_dir():
            raise ValueError(f"Missing {name} input directory: {path}")
    print(f"texconv SHA-256: {check_encoder(config)}")
    print(f"Vendored Model Editor: {lock()['model_editor']['commit']}")
    print(f"Work root: {config['work_root']}")


def extract_source(data, destination):
    """Only accept ordinary files inside one archive root; never overwrite a tree."""
    with zipfile.ZipFile(io.BytesIO(data)) as archive:
        entries = []
        for member in archive.infolist():
            p = PurePosixPath(member.filename)
            mode = member.external_attr >> 16
            if (p.is_absolute() or ".." in p.parts or "\\" in member.orig_filename
                    or ":" in member.filename or (mode & 0o170000) == 0o120000):
                raise ValueError("Unsafe source archive member")
            entries.append((member, p))
        roots = {p.parts[0] for _, p in entries if p.parts}
        if len(roots) != 1:
            raise ValueError("Expected one source archive root")
        destination.mkdir(parents=True, exist_ok=False)
        for member, p in entries:
            if member.is_dir() or len(p.parts) < 2:
                continue
            out = destination.joinpath(*p.parts[1:])
            out.parent.mkdir(parents=True, exist_ok=True)
            with out.open("xb") as stream:
                stream.write(archive.read(member))


def build_tools(config):
    if sys.platform != "win32":
        raise ValueError("The tested encoder build requires Windows, Visual Studio 2022 and Windows SDK")
    verify_vendor()
    tools = config["work_root"] / "tools"
    receipt = tools / "build.json"
    if config["texconv"].exists() or receipt.exists():
        raise ValueError("Tool output already exists; choose a new work_root and texconv path")
    cmake = shutil.which("cmake")
    clang = shutil.which("clang")
    if not cmake or not clang:
        raise ValueError("CMake and clang must be on PATH")
    pinned = lock()["directxtex"]
    print(f"Fetching DirectXTex source at {pinned['commit']}", flush=True)
    request = urllib.request.Request(pinned["source_url"], headers={"User-Agent": "RE6-Mod-Toolkit"})
    with urllib.request.urlopen(request, timeout=60) as response:
        data = response.read()
    if hashlib.sha256(data).hexdigest() != pinned["source_sha256"]:
        raise ValueError("DirectXTex source archive SHA-256 mismatch")
    source = tools / f"DirectXTex-{pinned['commit']}"
    extract_source(data, source)
    build = tools / "directxtex-build"
    subprocess.run([cmake, "-S", str(source), "-B", str(build), "-G", "Visual Studio 17 2022",
                    "-A", "x64", "-DBUILD_SAMPLE=OFF", "-DBUILD_DX12=OFF",
                    "-DBUILD_TOOLS=ON", "-DBUILD_DX11=ON", "-DBC_USE_OPENMP=OFF"], check=True)
    subprocess.run([cmake, "--build", str(build), "--config", "Release", "--target", "texconv", "--parallel", "4"], check=True)
    config["texconv"].parent.mkdir(parents=True, exist_ok=True)
    with config["texconv"].open("xb") as stream:
        stream.write((build / "bin/Release/texconv.exe").read_bytes())
    native = tools / "nvn_layout.dll"
    sources = [ROOT / "dm/gfx/nvn/nvn_tex.c", ROOT / "dm/gfx/tex/nvn_deswizzle.c"]
    subprocess.run([clang, "-shared", "-O2", *(str(p) for p in sources),
                    "-Wl,/export:nvn_deswizzle", "-Wl,/export:nvn_tex_level_offset",
                    "-o", str(native)], check=True)
    headers = [ROOT / "dm/gfx/nvn/nvn_tex.h", ROOT / "dm/gfx/tex/nvn_deswizzle.h"]
    record = {"schema_version": 1, "directxtex_commit": pinned["commit"],
              "source_archive_sha256": pinned["source_sha256"],
              "texconv_sha256": digest(config["texconv"]), "nvn_layout_sha256": digest(native),
              "layout_sources": {p.relative_to(ROOT).as_posix(): digest(p) for p in sources + headers},
              "encoder_build": "Release x64; DirectX11 on; OpenMP off"}
    receipt.write_text(json.dumps(record, indent=2) + "\n", encoding="utf-8")
    print(f"Built tools from source: {tools}")


def output_path(config, name):
    if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9._-]{0,79}", name) or name.endswith("."):
        raise ValueError("Run name must be 1-80 ASCII letters, digits, dots, underscores or hyphens")
    out = external(config["work_root"] / "outputs" / name)
    if out.exists():
        raise FileExistsError(f"Run output already exists: {out}")
    return out


def run_conversion(config, action, name, variant=None):
    doctor(config)
    sys.stdout.flush()
    out = output_path(config, name)
    args = ["--switch-romfs", str(config["switch_romfs"]), "--model-editor", str(EDITOR),
            "--texconv", str(config["texconv"]), "--out", str(out)]
    if action == "compare":
        script = "compare_re6_retail_port.py"
        args += ["--pc-original", str(config["pc_original"])]
    else:
        script = "port_re6_qipao_mod.py" if variant == "qipao" else "port_re6_ada_mod.py"
        args += ["--pc-mod", str(config["pc_mods"][variant])]
        if variant == "ada":
            args += ["--with-textures", "--pc-original", str(config["pc_original"])]
    subprocess.run([sys.executable, "-X", "utf8", str(ROOT / "scripts" / script), *args], check=True)
    report = {"schema_version": 1, "action": action, "variant": variant,
              "dependencies_sha256": digest(DATA / "dependencies.lock.json"),
              "scripts": {script: digest(ROOT / "scripts" / script) for script in
                          ("port_re6_ada_mod.py", "port_re6_qipao_mod.py", "compare_re6_retail_port.py",
                           "re6_mod_tools.py", "validate_re6_mod.py")},
              "texconv_sha256": digest(config["texconv"]),
              "device_verified": False}
    (out / "toolkit-run.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"Run manifest: {out / 'toolkit-run.json'}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--config", type=Path, default=DEFAULT_CONFIG)
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("init", help="Create a local config template, without overwriting")
    commands.add_parser("doctor", help="Check locked dependencies and configured input paths")
    commands.add_parser("build-tools", help="Build texconv and native layout verifier from pinned source")
    reference = commands.add_parser("import-encoder", help="Copy an existing hash-verified reference encoder to the configured path")
    reference.add_argument("source", type=Path)
    port = commands.add_parser("port")
    port.add_argument("variant", choices=("ada", "qipao"))
    port.add_argument("--name", required=True, help="New output run name")
    compare = commands.add_parser("compare")
    compare.add_argument("--name", required=True)
    validate = commands.add_parser("validate")
    validate.add_argument("output", type=Path, help="Existing generated output folder")
    args = parser.parse_args()
    if args.command == "init":
        args.config.parent.mkdir(parents=True, exist_ok=True)
        with args.config.open("xb") as stream:
            stream.write((DATA / "config.example.json").read_bytes())
        print(f"Edit local input paths: {args.config.resolve()}")
        return
    config = load_config(args.config)
    if args.command == "doctor":
        doctor(config)
    elif args.command == "build-tools":
        build_tools(config)
    elif args.command == "import-encoder":
        if digest(args.source) != lock()["directxtex"]["accepted_reference_exe_sha256"]:
            raise ValueError("Reference encoder SHA-256 differs from the accepted version")
        config["texconv"].parent.mkdir(parents=True, exist_ok=True)
        with config["texconv"].open("xb") as stream:
            stream.write(args.source.read_bytes())
        print(f"Imported pinned reference encoder: {config['texconv']}")
    elif args.command == "validate":
        check_native(config)
        subprocess.run([sys.executable, "-X", "utf8", str(ROOT / "scripts/validate_re6_mod.py"),
                        "--output", str(args.output.resolve()), "--switch-romfs", str(config["switch_romfs"]),
                        "--native-library", str(config["work_root"] / "tools/nvn_layout.dll")], check=True)
    else:
        run_conversion(config, args.command, args.name, getattr(args, "variant", None))


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, KeyError, zipfile.BadZipFile, subprocess.CalledProcessError,
            importlib.metadata.PackageNotFoundError) as error:
        sys.exit(f"[RED] {error}")
