import argparse
import re
import shutil
import sys
from pathlib import Path

SOFTWARE_FOLDER = Path(__file__).resolve().parent
CMAKE_FILE = SOFTWARE_FOLDER / "CMakeLists.txt"
SOURCE_PATTERN = re.compile(r"[\w./-]+\.(?:cpp|h|hpp|qrc|ui)\b")
SKIPPED_FOLDER_PREFIXES = ("build", ".")


def read_expected_paths():
    text = CMAKE_FILE.read_text(encoding="utf-8")
    return sorted({SOFTWARE_FOLDER / match for match in SOURCE_PATTERN.findall(text)})


def is_skipped(path):
    relative_parts = path.relative_to(SOFTWARE_FOLDER).parts[:-1]
    return any(part.lower().startswith(SKIPPED_FOLDER_PREFIXES) for part in relative_parts)


def find_candidates(file_name, expected_path):
    return [
        path for path in SOFTWARE_FOLDER.rglob(file_name)
        if path.is_file() and path != expected_path and not is_skipped(path)
    ]


def newest(paths):
    return max(paths, key=lambda path: path.stat().st_mtime)


def plan_move(expected_path):
    candidates = find_candidates(expected_path.name, expected_path)
    if not candidates:
        return None
    source = newest(candidates)
    if expected_path.exists() and expected_path.stat().st_mtime >= source.stat().st_mtime:
        return None
    return source, expected_path


def apply_move(source, destination):
    destination.parent.mkdir(parents=True, exist_ok=True)
    shutil.move(str(source), str(destination))


def describe(path):
    return str(path.relative_to(SOFTWARE_FOLDER))


def report_missing(expected_paths):
    missing = [path for path in expected_paths if not path.exists()]
    for path in missing:
        print(f"MISSING  {describe(path)}")
    return missing


def main():
    parser = argparse.ArgumentParser(description="Move source files to the folders listed in CMakeLists.txt.")
    parser.add_argument("--dry-run", action="store_true", help="Show what would move without moving anything.")
    arguments = parser.parse_args()

    if not CMAKE_FILE.exists():
        sys.exit(f"CMakeLists.txt not found in {SOFTWARE_FOLDER}")

    expected_paths = read_expected_paths()
    moves = [move for move in map(plan_move, expected_paths) if move]

    for source, destination in moves:
        print(f"{'WOULD MOVE' if arguments.dry_run else 'MOVED'}  {describe(source)}  ->  {describe(destination)}")
        if not arguments.dry_run:
            apply_move(source, destination)

    missing = [] if arguments.dry_run else report_missing(expected_paths)
    print(f"\n{len(moves)} file(s) {'to move' if arguments.dry_run else 'moved'}, {len(missing)} missing.")


if __name__ == "__main__":
    main()
