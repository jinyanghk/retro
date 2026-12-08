import argparse
import os
from pathlib import Path

# Folders and files to ignore automatically
IGNORE_DIRS = {
    ".git", ".vscode", ".github", "build", "__pycache__", "misc", "docs", "tools"
}

IGNORE_FILES = {
    "logo.png", "README.md", ".gitignore"
}

SOURCE_EXTS = {
    ".h", ".hpp", ".c", ".cpp", ".cc", ".cxx",
    ".vert", ".frag", ".geom", ".comp", ".glsl",
    ".cmake", ".json", ".py", ".in"
}

HEADER_EXTS = {".h", ".hpp", ".cmake", ".in", ".json"}


def should_include(path: Path, rel_str: str, headers_only: bool, filters: list[str]) -> bool:
    if path.name in IGNORE_FILES:
        return False

    is_cmake = path.name == "CMakeLists.txt"
    ext = path.suffix.lower()

    if not is_cmake and ext not in SOURCE_EXTS:
        return False

    if headers_only and not is_cmake and ext not in HEADER_EXTS:
        return False

    if filters:
        low_rel = rel_str.lower()
        if not any(f.lower() in low_rel for f in filters):
            return False

    return True


def build_tree(root: Path) -> str:
    lines = ["PROJECT TREE:", f"{root.name}/"]
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames[:] = sorted(d for d in dirnames if d not in IGNORE_DIRS)
        rel_dir = Path(dirpath).relative_to(root)
        depth = 0 if str(rel_dir) == "." else len(rel_dir.parts)
        indent = "  " * depth

        if str(rel_dir) != ".":
            lines.append(f"{indent}{rel_dir.name}/")

        sub_indent = "  " * (depth + 1)
        for fname in sorted(filenames):
            if fname in IGNORE_FILES:
                continue
            fpath = Path(dirpath) / fname
            if fname == "CMakeLists.txt" or fpath.suffix.lower() in SOURCE_EXTS:
                lines.append(f"{sub_indent}{fname}")
    return "\n".join(lines)


def main():
    parser = argparse.ArgumentParser(description="Bundle retro FPS source code into a single text file for review.")
    parser.add_argument("-r", "--root", default=".", help="Project root directory (default: current folder)")
    parser.add_argument("-o", "--output", default="project_bundle.txt", help="Output text file name")
    parser.add_argument("--headers-only", action="store_true", help="Include only CMakeLists.txt, headers, and config files")
    parser.add_argument("--filter", nargs="*", default=[], help="Only include paths matching substring(s), e.g. --filter Render Physics Console")
    args = parser.parse_args()

    root = Path(args.root).resolve()
    out_path = Path(args.output).resolve()

    collected_files = []
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames[:] = sorted(d for d in dirnames if d not in IGNORE_DIRS)
        for fname in sorted(filenames):
            fpath = Path(dirpath) / fname
            if fpath == out_path:
                continue
            rel_str = fpath.relative_to(root).as_posix()
            if should_include(fpath, rel_str, args.headers_only, args.filter):
                collected_files.append((rel_str, fpath))

    total_lines = 0
    sections = []

    for rel_str, fpath in collected_files:
        try:
            content = fpath.read_text(encoding="utf-8", errors="replace")
        except Exception as e:
            content = f"// [ERROR READING FILE: {e}]\n"

        line_count = content.count("\n") + 1
        total_lines += line_count
        sections.append(
            f"\n{'=' * 80}\n"
            f"FILE: {rel_str} ({line_count} lines)\n"
            f"{'=' * 80}\n"
            f"{content.rstrip()}\n"
        )

    header = (
        f"RETRO FPS ENGINE CODE BUNDLE\n"
        f"Root: {root.name}\n"
        f"Mode: {'HEADERS_ONLY' if args.headers_only else 'FULL_SOURCE'}\n"
        f"Filters: {args.filter if args.filter else 'NONE'}\n"
        f"Total Files: {len(collected_files)} | Total Lines: {total_lines}\n"
        f"{'-' * 80}\n"
        f"{build_tree(root)}\n"
        f"{'-' * 80}\n"
    )

    out_path.write_text(header + "".join(sections), encoding="utf-8")
    size_kb = out_path.stat().st_size / 1024.0
    print(f"[DONE] Bundled {len(collected_files)} files ({total_lines} lines, {size_kb:.1f} KB) -> {out_path.name}")


if __name__ == "__main__":
    main()
