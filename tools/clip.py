"""Pack and unpack PaperEngine schemaVersion 1 clips."""
import argparse
import json
from pathlib import Path
import tempfile

MAX_DIMENSION = 2**31 - 1
MAX_DURATION_MS = 2**53 - 1
MAX_TOTAL_MS = (2**63 - 1) // 1000


def integer(value, maximum, field):
    if type(value) is not int or not 1 <= value <= maximum:
        raise ValueError(f"{field}: expected an integer in 1..{maximum}")
    return value


def header(document):
    if type(document.get("schemaVersion")) is not int or document["schemaVersion"] != 1:
        raise ValueError("unsupported schemaVersion")
    width = integer(document["width"], MAX_DIMENSION, "width")
    height = integer(document["height"], MAX_DIMENSION, "height")
    metadata = document.get("metadata", {})
    if not isinstance(metadata, dict) or any(not isinstance(v, str) for v in metadata.values()):
        raise ValueError("metadata must contain text values")
    return width, height


def verify_rows(rows, width, height, label, pad=False):
    if not isinstance(rows, list) or len(rows) != height:
        raise ValueError(f"{label}: expected {height} rows")
    for number, row in enumerate(rows, 1):
        if not isinstance(row, str) or len(row) > width or (not pad and len(row) != width):
            raise ValueError(f"{label}, row {number}: expected {width} cells")
        for column, character in enumerate(row, 1):
            if not " " <= character <= "~":
                raise ValueError(f"{label}, row {number}, column {column}: expected printable ASCII")
    return [row.ljust(width) for row in rows] if pad else rows


def validate(document):
    width, height = header(document)
    if not isinstance(document["frames"], list) or not document["frames"]:
        raise ValueError("expected at least one frame")
    total = 0
    for index, frame in enumerate(document["frames"], 1):
        total += integer(frame["durationMs"], MAX_DURATION_MS, f"frame {index} durationMs")
        if total > MAX_TOTAL_MS:
            raise ValueError("combined clip duration overflows")
        verify_rows(frame["rows"], width, height, f"frame {index}")


def read(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def commit(path, contents):
    temporary = None
    try:
        with tempfile.NamedTemporaryFile(mode="w", encoding="utf-8", newline="\n",
                                         dir=path.parent, delete=False) as output:
            temporary = Path(output.name)
            output.write(contents)
        temporary.replace(path)
    finally:
        if temporary is not None:
            temporary.unlink(missing_ok=True)


def dump(document):
    return json.dumps(document, ensure_ascii=False, indent=2) + "\n"


def pack(manifest, output, pad):
    document = read(manifest)
    width, height = header(document)
    frames = []
    for entry in document["frames"]:
        source = manifest.parent / entry["file"]
        text = source.read_bytes().decode("utf-8-sig").replace("\r\n", "\n")
        rows = text.removesuffix("\n").split("\n")
        frames.append({"durationMs": entry["durationMs"],
                       "rows": verify_rows(rows, width, height, source, pad)})
    document["frames"] = frames
    validate(document)
    commit(output, dump(document))


def unpack(clip, directory):
    document = read(clip)
    validate(document)
    directory.mkdir(parents=True, exist_ok=False)
    for number, frame in enumerate(document["frames"], 1):
        name = f"frame-{number:04d}.txt"
        commit(directory / name, "\n".join(frame.pop("rows")) + "\n")
        frame["file"] = name
    commit(directory / "manifest.json", dump(document))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="action", required=True)
    p = commands.add_parser("pack")
    p.add_argument("manifest", type=Path)
    p.add_argument("clip", type=Path)
    p.add_argument("--pad", action="store_true")
    p = commands.add_parser("unpack")
    p.add_argument("clip", type=Path)
    p.add_argument("directory", type=Path)
    args = parser.parse_args()
    try:
        if args.action == "pack":
            pack(args.manifest, args.clip, args.pad)
        else:
            unpack(args.clip, args.directory)
    except (OSError, ValueError, KeyError, TypeError, AttributeError) as error:
        parser.exit(2, f"{error}\n")


if __name__ == "__main__":
    main()
