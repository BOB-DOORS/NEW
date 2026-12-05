#!/usr/bin/env python3
"""Convert the supplied static binary Roblox Baseplate place into instance-scene JSON."""
from __future__ import annotations

import argparse
import gzip
import json
import math
import struct
import sys
from pathlib import Path
from typing import Any

try:
    import lz4.block
except ImportError as exc:
    raise SystemExit("Install the lz4 dependency with python -m pip install lz4") from exc

MAGIC = b"<roblox!\x89\xff\x0d\x0a\x1a\x0a"
BRICK_COLORS = {199: (99, 95, 98)}
MATERIAL_ROUGHNESS = {256: 0.78}
SHAPES = {0: "Sphere", 1: "Block", 2: "Cylinder"}


class PlaceFormatError(ValueError):
    pass


def u32(data: bytes, offset: int) -> tuple[int, int]:
    if offset + 4 > len(data):
        raise PlaceFormatError("Unexpected end of data while reading u32")
    return struct.unpack_from("<I", data, offset)[0], offset + 4


def read_string(data: bytes, offset: int) -> tuple[str, int]:
    length, offset = u32(data, offset)
    end = offset + length
    if end > len(data):
        raise PlaceFormatError("String extends past the end of its chunk")
    try:
        return data[offset:end].decode("utf-8"), end
    except UnicodeDecodeError as exc:
        raise PlaceFormatError("Invalid UTF-8 string in place file") from exc


def chunks(data: bytes) -> tuple[dict[str, int], list[tuple[bytes, bytes]]]:
    if len(data) < 32 or data[:14] != MAGIC:
        raise PlaceFormatError("Input is not a version-0 binary Roblox place")
    version, class_count, instance_count = struct.unpack_from("<Hii", data, 14)
    if version != 0:
        raise PlaceFormatError(f"Unsupported binary place version: {version}")
    result = []
    offset = 32
    ended = False
    while offset < len(data):
        if offset + 16 > len(data):
            raise PlaceFormatError("Truncated chunk header")
        tag = data[offset:offset + 4]
        compressed, uncompressed = struct.unpack_from("<II", data, offset + 4)
        offset += 16
        length = compressed or uncompressed
        payload_end = offset + length
        if payload_end > len(data):
            raise PlaceFormatError(f"Chunk {tag!r} extends beyond the file")
        payload = data[offset:payload_end]
        offset = payload_end
        if compressed:
            if payload.startswith(b"\x28\xb5\x2f\xfd"):
                raise PlaceFormatError("Zstandard chunks are not supported by this importer")
            try:
                payload = lz4.block.decompress(payload, uncompressed_size=uncompressed)
            except Exception as exc:
                raise PlaceFormatError(f"Could not decompress chunk {tag!r}") from exc
        if len(payload) != uncompressed:
            raise PlaceFormatError(f"Unexpected decompressed size in chunk {tag!r}")
        result.append((tag, payload))
        if tag == b"END\0":
            ended = True
            break
    if not ended:
        raise PlaceFormatError("Place file has no END chunk")
    return {"class_count": class_count, "instance_count": instance_count}, result


def deinterleave_u32(data: bytes, count: int) -> list[int]:
    if len(data) != count * 4:
        raise PlaceFormatError("Invalid interleaved 32-bit array")
    return [
        int.from_bytes(bytes(data[column * count + row] for column in range(4)), "big")
        for row in range(count)
    ]


def read_referents(data: bytes, count: int) -> list[int]:
    values = deinterleave_u32(data, count)
    refs = []
    current = 0
    for value in values:
        delta = -(value + 1) // 2 if value & 1 else value // 2
        current += delta
        refs.append(current)
    return refs


def decode_float(raw: bytes) -> float:
    encoded = int.from_bytes(raw, "big")
    ieee = ((encoded >> 1) & 0x7fffffff) | ((encoded & 1) << 31)
    value = struct.unpack(">f", ieee.to_bytes(4, "big"))[0]
    if not math.isfinite(value):
        raise PlaceFormatError("Non-finite float in place file")
    return value


def float_array(data: bytes, count: int) -> list[float]:
    if len(data) != count * 4:
        raise PlaceFormatError("Invalid interleaved float array")
    return [
        decode_float(bytes(data[column * count + row] for column in range(4)))
        for row in range(count)
    ]


def vector3_array(data: bytes, count: int) -> list[list[float]]:
    if len(data) != count * 12:
        raise PlaceFormatError("Invalid Vector3 array")
    components = []
    offset = 0
    for _ in range(3):
        components.append(float_array(data[offset:offset + count * 4], count))
        offset += count * 4
    return [[components[c][i] for c in range(3)] for i in range(count)]


def cframe_array(data: bytes, count: int) -> list[dict[str, list[float]]]:
    if len(data) < count:
        raise PlaceFormatError("Truncated CFrame rotation IDs")
    rotation_ids = list(data[:count])
    offset = count
    matrices: dict[int, list[float]] = {}
    for index, rotation_id in enumerate(rotation_ids):
        if rotation_id == 0:
            if offset + 36 > len(data):
                raise PlaceFormatError("Truncated CFrame rotation matrix")
            matrices[index] = list(struct.unpack_from(">9f", data, offset))
            offset += 36
        elif rotation_id != 2:
            raise PlaceFormatError(f"Unsupported CFrame special rotation ID: {rotation_id}")
    positions = vector3_array(data[offset:], count)
    result = []
    for index, rotation_id in enumerate(rotation_ids):
        if rotation_id == 2:
            rotation = [0.0, 0.0, 0.0]
        else:
            r00, r01, r02, r10, r11, r12, r20, r21, r22 = matrices[index]
            y = math.asin(max(-1.0, min(1.0, -r20)))
            if abs(math.cos(y)) > 1.0e-6:
                x, z = math.atan2(r21, r22), math.atan2(r10, r00)
            else:
                x, z = math.atan2(-r12, r11), 0.0
            rotation = [math.degrees(x), math.degrees(y), math.degrees(z)]
        result.append({"position": positions[index], "rotation": rotation})
    return result


def parse_classes(all_chunks: list[tuple[bytes, bytes]]) -> tuple[dict[int, dict[str, Any]], list[tuple[int, int]]]:
    classes: dict[int, dict[str, Any]] = {}
    properties: dict[int, dict[str, list[Any]]] = {}
    hierarchy: list[tuple[int, int]] = []

    for tag, payload in all_chunks:
        if tag == b"INST":
            if len(payload) < 9:
                raise PlaceFormatError("Truncated INST chunk")
            class_id = struct.unpack_from("<I", payload)[0]
            class_name, offset = read_string(payload, 4)
            if offset + 5 > len(payload):
                raise PlaceFormatError("Truncated INST class header")
            service_format = payload[offset]
            count = struct.unpack_from("<I", payload, offset + 1)[0]
            offset += 5
            refs_end = offset + count * 4
            if refs_end > len(payload):
                raise PlaceFormatError("Truncated INST referents")
            referents = read_referents(payload[offset:refs_end], count)
            offset = refs_end
            if service_format == 1:
                offset += count
            elif service_format != 0:
                raise PlaceFormatError(f"Unknown INST object format: {service_format}")
            if offset != len(payload) or class_id in classes:
                raise PlaceFormatError(f"Malformed or duplicate INST class: {class_name}")
            classes[class_id] = {"name": class_name, "count": count, "referents": referents}

        elif tag == b"PROP":
            class_id = struct.unpack_from("<I", payload)[0]
            if class_id not in classes:
                raise PlaceFormatError(f"PROP references unknown class ID {class_id}")
            name, offset = read_string(payload, 4)
            if offset >= len(payload):
                raise PlaceFormatError("PROP has no type ID")
            type_id, raw = payload[offset], payload[offset + 1:]
            count = classes[class_id]["count"]
            if type_id == 0x01:
                values, cursor = [], 0
                for _ in range(count):
                    value, cursor = read_string(raw, cursor)
                    values.append(value)
                if cursor != len(raw):
                    raise PlaceFormatError(f"Unexpected bytes in string property {name}")
            elif type_id == 0x02:
                if len(raw) != count:
                    raise PlaceFormatError(f"Invalid bool property {name}")
                values = [bool(value) for value in raw]
            elif type_id == 0x04:
                values = float_array(raw, count)
            elif type_id in (0x0b, 0x12):
                values = deinterleave_u32(raw, count)
            elif type_id == 0x0e:
                values = vector3_array(raw, count)
            elif type_id == 0x10:
                values = cframe_array(raw, count)
            else:
                continue
            properties.setdefault(class_id, {})[name] = values

        elif tag == b"PRNT":
            if len(payload) < 5 or payload[0] != 0:
                raise PlaceFormatError("Unsupported or truncated PRNT chunk")
            count = struct.unpack_from("<I", payload, 1)[0]
            if len(payload) != 5 + count * 8:
                raise PlaceFormatError("Invalid PRNT chunk length")
            children = read_referents(payload[5:5 + count * 4], count)
            parents = read_referents(payload[5 + count * 4:], count)
            hierarchy = list(zip(children, parents))

    for class_id, values in properties.items():
        classes[class_id]["properties"] = values
    return classes, hierarchy


def convert_place(data: bytes) -> dict[str, Any]:
    if data.startswith(b"\x1f\x8b"):
        try:
            data = gzip.decompress(data)
        except OSError as exc:
            raise PlaceFormatError("Invalid gzipped RBXL input") from exc
    header, all_chunks = chunks(data)
    classes, hierarchy = parse_classes(all_chunks)
    if len(classes) != header["class_count"]:
        raise PlaceFormatError("Header class count does not match INST chunks")
    if sum(item["count"] for item in classes.values()) != header["instance_count"]:
        raise PlaceFormatError("Header instance count does not match INST chunks")
    if len(hierarchy) != header["instance_count"]:
        raise PlaceFormatError("PRNT count does not match the place header")

    workspace_refs = {
        ref for item in classes.values() if item["name"] == "Workspace"
        for ref in item["referents"]
    }
    parent_by_child = dict(hierarchy)
    part_classes = [(cid, item) for cid, item in classes.items() if item["name"] == "Part"]
    if len(part_classes) != 1 or part_classes[0][1]["count"] != 1:
        raise PlaceFormatError("Expected exactly one Part instance in this Baseplate")
    _, part = part_classes[0]
    if parent_by_child.get(part["referents"][0]) not in workspace_refs:
        raise PlaceFormatError("Baseplate Part is not parented directly to Workspace")
    props = part.get("properties", {})

    def one(name: str) -> Any:
        values = props.get(name)
        if values is None or len(values) != 1:
            raise PlaceFormatError(f"Missing or ambiguous Baseplate property: {name}")
        return values[0]

    name = one("Name")
    anchored, can_collide = one("Anchored"), one("CanCollide")
    cframe, size = one("CFrame"), one("size")
    shape, brick_color = one("shape"), one("BrickColor")
    material, transparency = one("Material"), one("Transparency")
    if not anchored or not can_collide:
        raise PlaceFormatError("The imported Baseplate must be anchored and collidable")
    if transparency != 0.0:
        raise PlaceFormatError("Transparent Parts are not supported by the current renderer")
    if shape not in SHAPES:
        raise PlaceFormatError(f"Unsupported Part.Shape value: {shape}")
    if brick_color not in BRICK_COLORS:
        raise PlaceFormatError(f"BrickColor {brick_color} has no verified RGB mapping")
    if material not in MATERIAL_ROUGHNESS:
        raise PlaceFormatError(f"Material enum {material} has no renderer mapping")
    if any(component <= 0 for component in size):
        raise PlaceFormatError("Part.Size must be positive")

    color = BRICK_COLORS[brick_color]
    instance = {
        "name": name,
        "className": "Part",
        "shape": SHAPES[shape],
        "position": [round(v, 6) for v in cframe["position"]],
        "size": [round(v, 6) for v in size],
        "rotation": [round(v, 6) for v in cframe["rotation"]],
        "color": [round(v / 255.0, 6) for v in color],
        "roughness": MATERIAL_ROUGHNESS[material],
        "metallic": 0.0,
    }
    return {"format": "instance-scene", "version": 1, "instances": [instance]}


def load_place(path: Path) -> dict[str, Any]:
    return convert_place(path.read_bytes())


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--report", type=Path)
    args = parser.parse_args()
    try:
        result = load_place(args.input)
        rendered = json.dumps(result, indent=2) + "\n"
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(rendered, encoding="utf-8")
        report = {
            "input": str(args.input),
            "output": str(args.output),
            "imported_instances": len(result["instances"]),
            "source_instance": result["instances"][0],
            "source_bytes": args.input.stat().st_size,
            "import_status": "passed",
            "scope": "static anchored Part geometry only; no player, scripts, or runtime physics",
        }
        report_text = json.dumps(report, indent=2) + "\n"
        print(report_text, end="")
        if args.report:
            args.report.parent.mkdir(parents=True, exist_ok=True)
            args.report.write_text(report_text, encoding="utf-8")
        return 0
    except Exception as exc:
        print(f"RBXL IMPORT FAILED: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
