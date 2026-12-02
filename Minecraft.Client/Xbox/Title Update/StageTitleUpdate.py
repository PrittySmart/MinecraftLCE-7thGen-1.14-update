#!/usr/bin/env python3
"""Validate and stage the files referenced by the TU18 XLAST project."""

import argparse
from pathlib import Path, PureWindowsPath
import shutil
import struct
import tempfile
import xml.etree.ElementTree as ET


PROJECT_DIR = Path(__file__).resolve().parent
CLIENT_DIR = PROJECT_DIR.parent.parent
MANIFEST = PROJECT_DIR / "TitleUpdate" / "Minecraft_TU18.xlast"
EXECUTION_INFO = 0x00040006


def xex_info(path):
    with path.open("rb") as stream:
        header = stream.read(24)
        if len(header) != 24 or header[:4] != b"XEX2":
            raise ValueError(f"{path} is not an XEX2 executable")
        image_start, count = struct.unpack_from(">I8xI", header, 8)
        if count > 1024 or 24 + 8 * count > image_start:
            raise ValueError(f"Invalid XEX header table in {path}")
        table = stream.read(8 * count)
        if len(table) != 8 * count:
            raise ValueError(f"Truncated XEX header table in {path}")
        headers = dict(struct.iter_unpack(">II", table))
        offset = headers.get(EXECUTION_INFO, 0)
        if offset < 24 + 8 * count or offset + 24 > image_start:
            raise ValueError(f"Invalid XEX execution info in {path}")
        stream.seek(offset)
        execution = stream.read(24)
        if len(execution) != 24:
            raise ValueError(f"Truncated XEX execution info in {path}")
        media, version, _, title = struct.unpack_from(">4I", execution)
        return title, media, version


def version_string(value):
    return f"{value >> 28}.{(value >> 24) & 15}.{(value >> 8) & 65535:04}.{value & 255}"


def validate_xex(path, expected_title, expected_version):
    title, media, version = xex_info(path)
    version = version_string(version)
    if title != expected_title or version != expected_version:
        raise ValueError(f"{path} has title {title:08X}, media {media:08X}, version {version}. "
                         f"Expected title {expected_title:08X} and version {expected_version}.")
    print(f"{path.name} | title {title:08X} | media {media:08X} | version {version}")
    return media


def resource_paths(contents, root=Path()):
    for entry in contents:
        if entry.tag == "Folder":
            yield from resource_paths(entry, root / entry.attrib["Name"])
        elif entry.tag == "File":
            yield root / Path(*PureWindowsPath(entry.attrib["SourcePath"]).parts)


def available_files(root):
    return {path.relative_to(root).as_posix().lower(): path
            for path in root.rglob("*") if path.is_file()}


def resource_inputs(project):
    common = CLIENT_DIR / "Common" / "res"
    sources = (available_files(common / "TitleUpdate"), available_files(common),
               available_files(MANIFEST.parent / "Package" / "res"))
    inputs = {}
    missing = []
    for path in resource_paths(project.find("Contents")):
        key = path.relative_to("res").as_posix().lower()
        source = next((files[key] for files in sources if key in files), None)
        if key == "tms/tmsfiles.xzp":
            source = CLIENT_DIR / "XboxMedia" / "XZP" / "TMSFiles.xzp"
        if source is None or not source.is_file():
            missing.append(path.as_posix())
        else:
            inputs[path] = source
    if missing:
        raise ValueError("Missing TU18 resources: " + ", ".join(missing))
    return inputs


def stage(project, base, updated, output_root):
    files = {Path("Package") / path: source for path, source in resource_inputs(project).items()}
    files[Path("Released/default.xex")] = base
    files[Path("Package/default.xex")] = updated
    files[Path(MANIFEST.name)] = MANIFEST
    output_root.mkdir(parents=True, exist_ok=True)
    destination = Path(tempfile.mkdtemp(prefix="TU18-", dir=output_root))
    try:
        for relative, source in files.items():
            target = destination / relative
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(source, target)
    except OSError:
        shutil.rmtree(destination)
        raise
    return destination


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--base", required=True, type=Path, help="clean, unpatched default.xex")
    parser.add_argument("--updated", type=Path, help="fresh ContentPackage default.xex")
    parser.add_argument("--output-root", type=Path,
                        default=CLIENT_DIR.parent / "build" / "xbox360-title-updates")
    args = parser.parse_args()
    try:
        project = ET.parse(MANIFEST).getroot().find("AutoUpdateProject")
        title = int(project.attrib["TitleId"], 16)
        media = validate_xex(args.base, title, project.attrib["BaseVersion"])
        if args.updated is None:
            return
        updated_media = validate_xex(args.updated, title, project.attrib["UpdateVersion"])
        if updated_media != media:
            raise ValueError(f"The updated XEX has media {updated_media:08X}, but the base has media {media:08X}.")
        destination = stage(project, args.base, args.updated, args.output_root)
    except (OSError, ValueError, ET.ParseError, struct.error) as error:
        parser.exit(1, f"{error}\n")
    print(f"XLAST inputs staged at {destination.resolve()}")


if __name__ == "__main__":
    main()
