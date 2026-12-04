#!/usr/bin/env python3
"""Create the offline WEB5 final publication packages and review bundle."""
from __future__ import annotations

import argparse
import hashlib
import os
from pathlib import Path, PurePosixPath
import shutil
import subprocess
import tempfile
import zipfile
import re
import posixpath

HEX_SHA256 = "924800fbe8ffde1c82abe41489adc1a69aba1e2848e7ea4b95a63f0db27d0d07"
LICENSE_SHA256 = "907e9f5ac24cba6ce2523cd2a66d6ba143e082c685344dfa8d30ef12f67410a0"
PACKAGE_NAMES = ("WEB5_v042_beginner_package.zip", "WEB5_v042_developer_source.zip", "WEB5_v042_internal_review.zip")
COMBINED_NAME = "WEB5_release_clearance_review_20261204.zip"
PUBLIC_LICENSE_NAMES = [
    "MPLUS_LICENSE_E",
    "APACHE-2.0_ZEPHYR.txt",
    "BSD-3-Clause_Nordic_ST.txt",
    "BSD-3-Clause_ST_LIS2MDL.txt",
    "GCC_RUNTIME_LIBRARY_EXCEPTION.txt",
    "NEWLIB_LICENSE.txt",
    "LicenseRef-Nordic-5-Clause.txt",
]


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def git(repo: Path, *args: str) -> str:
    return subprocess.run(["git", "-C", str(repo), *args], check=True,
                          stdout=subprocess.PIPE, text=True).stdout.strip()


def read_manifest(repo: Path) -> list[str]:
    entries: list[str] = []
    for raw in (repo / "docs/publication/PUBLIC_MANIFEST_v042.txt").read_text(encoding="utf-8").splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        path = PurePosixPath(line)
        if path.is_absolute() or ".." in path.parts or "." in path.parts or "\\" in line:
            raise ValueError(f"invalid manifest path: {line}")
        if line in entries:
            raise ValueError(f"duplicate manifest path: {line}")
        entries.append(line)
    return entries


def git_files(repo: Path, *args: str) -> set[str]:
    return {item for item in git(repo, *args).splitlines() if item}


def validate_repository(repo: Path, commit: str, tag: str, entries: list[str], precommit: bool, verify_tag: bool = True) -> None:
    if git(repo, "rev-parse", "HEAD") != commit:
        raise ValueError("actual HEAD does not equal --commit")
    if verify_tag and git(repo, "rev-parse", f"{tag}^{{commit}}") != commit:
        raise ValueError("--tag does not resolve to HEAD")
    if git(repo, "diff", "--name-only") and not precommit:
        raise ValueError("tracked working tree has unstaged changes; stage pre-commit inputs first")
    tracked = git_files(repo, "ls-files")
    staged = git_files(repo, "diff", "--cached", "--name-only")
    for name in entries:
        path = repo / name
        if not path.is_file() or path.is_symlink():
            raise ValueError(f"manifest member is missing, symlink, or not a file: {name}")
        if name not in tracked and name not in staged and not precommit:
            raise ValueError(f"untracked source dependency in manifest: {name}")


def safe_member(name: str) -> None:
    path = PurePosixPath(name)
    if not name or path.is_absolute() or ".." in path.parts or "\\" in name:
        raise ValueError(f"unsafe archive path: {name}")


def write_zip(destination: Path, members: list[tuple[Path, str]]) -> list[str]:
    names: set[str] = set()
    destination.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(destination, "w", compression=zipfile.ZIP_DEFLATED) as archive:
        for source, archive_name in members:
            safe_member(archive_name)
            if archive_name in names:
                raise ValueError(f"duplicate archive path: {archive_name}")
            if source.is_symlink() or not source.is_file():
                raise ValueError(f"unsafe archive source: {source}")
            names.add(archive_name)
            archive.write(source, archive_name)
    with zipfile.ZipFile(destination) as archive:
        if archive.testzip() is not None or len(archive.infolist()) != len(names):
            raise ValueError("zip integrity failure")
        if set(archive.namelist()) != names or any(info.file_size == 0 for info in archive.infolist()):
            raise ValueError("archive member validation failure")
    return sorted(names)


def files_under(root: Path) -> list[tuple[Path, str]]:
    return [(path, path.relative_to(root).as_posix()) for path in sorted(root.rglob("*")) if path.is_file()]


def markdown_without_fences(text: str) -> str:
    lines: list[str] = []
    fenced = False
    for line in text.splitlines():
        if line.lstrip().startswith("```") or line.lstrip().startswith("~~~"):
            fenced = not fenced
            continue
        if not fenced:
            lines.append(line)
    return "\n".join(lines)


def anchor_slug(value: str) -> str:
    value = re.sub(r"<[^>]+>", "", value).lower()
    value = re.sub(r"[^\w\- ]", "", value, flags=re.UNICODE)
    return re.sub(r"\s+", "-", value.strip())


def validate_markdown_links(root: Path, members: set[str]) -> int:
    checked = 0
    link_re = re.compile(r"!?\[[^\]]*\]\(([^)]+)\)")
    for name in sorted(member for member in members if member.lower().endswith((".md", ".markdown"))):
        text = markdown_without_fences((root / name).read_text(encoding="utf-8"))
        headings = {anchor_slug(match.group(1)) for match in re.finditer(r"^#{1,6}\s+(.+?)\s*#*\s*$", text, re.MULTILINE)}
        for match in link_re.finditer(text):
            target = match.group(1).strip().split(None, 1)[0].strip("<>")
            if not target or re.match(r"^(?:https?://|mailto:)", target, re.IGNORECASE):
                continue
            path_part, separator, fragment = target.partition("#")
            if not path_part:
                path_name = name
            else:
                path_name = posixpath.normpath(posixpath.join(posixpath.dirname(name), path_part))
            if path_name.startswith("../") or path_name == ".." or path_name not in members:
                raise ValueError(f"broken local Markdown link in {name}: {target}")
            if separator and fragment and path_name == name and anchor_slug(fragment) not in headings:
                raise ValueError(f"broken Markdown fragment in {name}: {target}")
            if separator and fragment and path_name != name:
                target_text = markdown_without_fences((root / path_name).read_text(encoding="utf-8"))
                target_headings = {anchor_slug(item.group(1)) for item in re.finditer(r"^#{1,6}\s+(.+?)\s*#*\s*$", target_text, re.MULTILINE)}
                if anchor_slug(fragment) not in target_headings:
                    raise ValueError(f"broken Markdown fragment in {name}: {target}")
            checked += 1
    return checked


def validate_runtime_modules(repo: Path) -> None:
    webapp = repo / "webapp"
    imports = re.compile(r'(?:from|src=|href=)[\\s\"\']*[./]*([^\"\'?#]+)')
    for source in sorted(webapp.glob("*.js")):
        for match in imports.finditer(source.read_text(encoding="utf-8")):
            name = match.group(1)
            if name.endswith(".js") and not (webapp / name).is_file():
                raise ValueError(f"missing Web app runtime module: {name}")
    if not (webapp / "style.css").is_file() or not (webapp / "index.html").is_file():
        raise ValueError("Web app entrypoint or stylesheet is missing")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--repo-root", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True, help="final package destination")
    parser.add_argument("--evidence-dir", type=Path, required=True)
    parser.add_argument("--hex", type=Path, required=True)
    parser.add_argument("--commit", required=True)
    parser.add_argument("--tag", required=True)
    parser.add_argument("--precommit", action="store_true",
                        help="validate current worktree inputs before the human commit")
    parser.add_argument("--dry-run", action="store_true",
                        help="validate package inputs without creating ZIPs or requiring a final tag/evidence")
    args = parser.parse_args()
    repo, out, evidence, hex_path = (p.resolve() for p in (args.repo_root, args.out, args.evidence_dir, args.hex))
    entries = read_manifest(repo)
    validate_repository(repo, args.commit, args.tag, entries, args.precommit, verify_tag=not args.dry_run)
    validate_runtime_modules(repo)
    if sha256(hex_path) != HEX_SHA256:
        raise ValueError("firmware SHA-256 does not match the verified v0.42 HEX")
    license_path = repo / "licenses/MPLUS_LICENSE_E"
    if sha256(license_path) != LICENSE_SHA256:
        raise ValueError("MPLUS_LICENSE_E SHA-256 does not match the approved text")
    if args.dry_run:
        print("PACKAGE_DRY_RUN=PASS")
        print("ZIP_CREATION=NOT_RUN")
        print("FINAL_TAG_VERIFICATION=NOT_RUN")
        print("HUMAN_REVIEW_EVIDENCE=REQUIRED_FOR_FINAL_INTERNAL_REVIEW")
        return 0
    required = ["human_review_gate.txt", "dependency_license_report.md", "release_gates_host.log"]
    if any(not (evidence / name).is_file() or not (evidence / name).stat().st_size for name in required):
        raise ValueError("required internal evidence is missing or empty")

    out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="web5-v042-packages-", dir=out.parent) as temp_name:
        staging = Path(temp_name)
        source_names = write_zip(staging / PACKAGE_NAMES[1], [(repo / name, name) for name in entries])
        with zipfile.ZipFile(staging / PACKAGE_NAMES[1]) as archive:
            developer_root = staging / "developer"
            archive.extractall(developer_root)
        developer_members = set(source_names)
        # The source template links from the beginner ZIP root; other developer Markdown uses source-root context.
        developer_link_members = developer_members - {"docs/publication/BEGINNER_README.md"}
        developer_links = validate_markdown_links(developer_root, developer_link_members)

        beginner = staging / "beginner"
        (beginner / "README.md").parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(repo / "docs/publication/BEGINNER_README.md", beginner / "README.md")
        for name in ["LICENSE", "THIRD_PARTY_NOTICES.md"]:
            (beginner / name).parent.mkdir(parents=True, exist_ok=True); shutil.copyfile(repo / name, beginner / name)
        for name in ["QUICK_START.md", "LICENSE_SCOPE.md", "THIRD_PARTY_LICENSE_AUDIT.md"]:
            target = beginner / "docs/publication" / name; target.parent.mkdir(parents=True, exist_ok=True); shutil.copyfile(repo / "docs/publication" / name, target)
        for name in PUBLIC_LICENSE_NAMES:
            target = beginner / "licenses" / name; target.parent.mkdir(parents=True, exist_ok=True); shutil.copyfile(repo / "licenses" / name, target)
        target = beginner / "firmware/zephyr.hex"; target.parent.mkdir(parents=True, exist_ok=True); shutil.copyfile(hex_path, target)
        (beginner / "firmware/zephyr.hex.sha256").write_text(f"{HEX_SHA256}  zephyr.hex\n", encoding="ascii")
        webapp = beginner / "webapp"; webapp.mkdir(parents=True)
        runtime_names = ["app.js", "bitmap-core.js", "FONT_ATTRIBUTION.md", "glyph-core.js", "glyph-data.js", "index.html", "style.css", "ui-core.js", "web2-serial.js"]
        for name in runtime_names:
            shutil.copyfile(repo / "webapp" / name, webapp / name)
        beginner_names = write_zip(staging / PACKAGE_NAMES[0], files_under(beginner))
        with zipfile.ZipFile(staging / PACKAGE_NAMES[0]) as archive:
            beginner_root = staging / "beginner-extracted"
            archive.extractall(beginner_root)
        beginner_links = validate_markdown_links(beginner_root, set(beginner_names))

        review = staging / "review"
        for path in sorted(evidence.iterdir()):
            if path.is_file() and path.name not in {"codex.log", "codex_prompt.md", "release_gates_package.log"}:
                target = review / path.name; target.parent.mkdir(parents=True, exist_ok=True); shutil.copyfile(path, target)
        review_names = write_zip(staging / PACKAGE_NAMES[2], files_under(review))
        report = evidence / "package_validation_report.md"
        report.write_text("\n".join(["# Package validation report", "", f"HEAD={args.commit}", f"TAG={args.tag}", f"FIRMWARE_SHA256={HEX_SHA256}", f"MPLUS_LICENSE_SHA256={LICENSE_SHA256}", f"DEVELOPER_MEMBERS={len(source_names)}", f"BEGINNER_MEMBERS={len(beginner_names)}", f"INTERNAL_REVIEW_MEMBERS={len(review_names)}", f"DEVELOPER_MARKDOWN_LINKS={developer_links}", f"BEGINNER_MARKDOWN_LINKS={beginner_links}", "ZIP_INTEGRITY=PASS", "DUPLICATE_MEMBERS=NONE", "TRAVERSAL=REJECTED", "SYMLINKS=REJECTED", "NONEMPTY_MEMBERS=PASS", "RUNTIME_MODULE_CLOSURE=PASS", "MARKDOWN_LOCAL_LINKS=PASS", ""]), encoding="utf-8")
        shutil.copyfile(report, review / report.name)
        (staging / PACKAGE_NAMES[2]).unlink(); review_names = write_zip(staging / PACKAGE_NAMES[2], files_under(review))
        combined = staging / COMBINED_NAME
        combined_members = [(staging / name, f"packages/{name}") for name in PACKAGE_NAMES]
        combined_members += [(path, f"evidence/{path.name}") for path in sorted(review.iterdir())]
        write_zip(combined, combined_members)
        for name in (*PACKAGE_NAMES, combined.name): os.replace(staging / name, out / name)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
