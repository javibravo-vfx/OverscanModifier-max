"""Package the three existing native Max builds for Studio Installer."""
import argparse
import json
import re
import struct
import uuid
import xml.etree.ElementTree as ET
import zipfile
from pathlib import Path

YEARS = (2025, 2026, 2027)
ROOT = "OverscanModifier"
UPGRADE = uuid.uuid5(uuid.NAMESPACE_URL, "https://github.com/javibravo-vfx/OverscanModifier-max/studio-installer")


def native_binary(path):
    data = path.read_bytes()
    if len(data) < 1024 or data[:2] != b"MZ":
        raise ValueError(f"{path.name}: expected a Windows native plugin")
    pe = struct.unpack_from("<I", data, 0x3c)[0]
    if pe + 24 > len(data) or data[pe:pe+4] != b"PE\0\0" or struct.unpack_from("<H", data, pe+4)[0] != 0x8664:
        raise ValueError(f"{path.name}: expected an x64 PE binary")
    return data


def package(version, inputs, output):
    if not re.fullmatch(r"\d+\.\d+\.\d+", version):
        raise ValueError("expected a stable numeric version")
    files = {year: native_binary(inputs / f"OverscanModifier-Max{year}.dlm") for year in YEARS}
    xml = ET.Element("ApplicationPackage", {
        "SchemaVersion": "1.0", "AutodeskProduct": "3ds Max", "ProductType": "Application",
        "Name": "Overscan Modifier", "Description": "Camera overscan for 3ds Max",
        "AppVersion": version, "Author": "Javi Bravo",
        "ProductCode": "{" + str(uuid.uuid5(UPGRADE, version)) + "}",
        "UpgradeCode": "{" + str(UPGRADE) + "}",
    })
    ET.SubElement(xml, "CompanyDetails", {
        "Name": "Javi Bravo", "Url": "https://github.com/javibravo-vfx/OverscanModifier-max",
    })
    for year in YEARS:
        group = ET.SubElement(xml, "Components", Description="plugins parts")
        ET.SubElement(group, "RuntimeRequirements", OS="Win64", Platform="3ds Max",
                      SeriesMin=str(year), SeriesMax=str(year))
        ET.SubElement(group, "ComponentEntry", AppName=ROOT, Version=version,
                      ModuleName=f"./Contents/{year}/OverscanModifier.dlm")
    ET.indent(xml)
    manifest = {
        "name": "Overscan Modifier", "version": version, "kind": "max-package",
        "description": "Camera overscan, render scale and Nuke export (Max 2025-2027).",
        "command": 'messageBox "Select a camera and add Overscan Modifier from the Modifier List. If it is not available, install the plugin on this PC with Studio Installer and restart 3ds Max." title:"Overscan Modifier"',
        "glyph": "camera", "category": "Camera",
    }
    readme = """Overscan Modifier - Studio Installer package

Install or update this ZIP with Studio Installer. Close 3ds Max first.
If you previously copied an OverscanModifier*.dlm into a 3ds Max plugins folder,
remove or move that old copy out of all plugin search paths before restarting Max.
Do not load two copies of the same class ID.

Studio Installer manages the package in ApplicationPlugins and selects a native
build through the package manifest for each Max version (2025, 2026, 2027).
Use Studio Installer for updates of its managed copy; users of the individual
.dlm downloads can continue using the modifier's own updater.
Select a camera and add Overscan Modifier from the Modifier List.
"""
    output.mkdir(parents=True, exist_ok=True)
    archive = output / f"OverscanModifier-v{version}.zip"
    contents = {
        "addon.json": (json.dumps(manifest, indent=2) + "\n").encode(),
        "PackageContents.xml": ET.tostring(xml, encoding="utf-8", xml_declaration=True),
        "README.txt": readme.encode(),
        **{f"Contents/{year}/OverscanModifier.dlm": data for year, data in files.items()},
    }
    with zipfile.ZipFile(archive, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for name, data in contents.items():
            info = zipfile.ZipInfo(f"{ROOT}/{name}", (1980, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            z.writestr(info, data, compresslevel=9)
    # Validate the actual archive: manifest identity, registry version, paths
    # and byte-for-byte equality with all three original binaries.
    with zipfile.ZipFile(archive) as z:
        if z.testzip() or set(z.namelist()) != {f"{ROOT}/{name}" for name in contents}:
            raise ValueError("invalid package")
        m = json.loads(z.read(f"{ROOT}/addon.json"))
        if m["version"] != version or m["kind"] != "max-package" or re.sub(r"[^A-Za-z0-9_-]", "", m["name"]) != ROOT:
            raise ValueError("invalid add-on identity")
        tree = ET.fromstring(z.read(f"{ROOT}/PackageContents.xml"))
        groups = tree.findall("Components")
        if len(groups) != len(YEARS):
            raise ValueError("expected one component per Max version")
        for group, year in zip(groups, YEARS):
            runtime, entry = group.find("RuntimeRequirements"), group.find("ComponentEntry")
            module = f"./Contents/{year}/OverscanModifier.dlm"
            if runtime.get("SeriesMin") != str(year) or runtime.get("SeriesMax") != str(year) or entry.get("ModuleName") != module:
                raise ValueError(f"incorrect Max {year} routing")
            if z.read(f"{ROOT}/{module[2:]}") != files[year]:
                raise ValueError(f"Max {year} binary changed")
    print(archive)
    return archive


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--version", required=True)
    parser.add_argument("--inputs", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    package(args.version, args.inputs, args.output)
