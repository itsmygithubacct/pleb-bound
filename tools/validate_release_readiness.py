#!/usr/bin/env python3
"""Validate the supported package platform and a clean installed run."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import stat
import struct
import subprocess
import tarfile
import tempfile
from typing import Any


ROOT = Path(__file__).resolve().parents[1]
EXPECTED_COMMANDS = {
    "--version",
    "--selftest",
    "--graphics-test",
    "--localization-replay-test",
    "--render-performance-structure-test",
    "--release-readiness-quick-test",
}
LOG_PATTERN = re.compile(
    r"PLEB1 seq=([1-9][0-9]*) "
    r"event=(start|graphics|save|input|audio|terminal|renderer|clock|"
    r"signal|recovery|stop|rotate) "
    r"result=(ok|degraded|failure) code=([0-9]+) "
    r"content=([0-9a-f]{8}) save=([0-9]+)"
)
PERFORMANCE_TIMING_PATTERN = re.compile(
    r"average-us=[0-9]+ p95-us=[0-9]+ worst-us=[0-9]+"
)


class ValidationError(RuntimeError):
    """Raised when a release-readiness requirement is not met."""


def _require_keys(value: dict[str, Any], expected: set[str], label: str) -> None:
    actual = set(value)
    if actual != expected:
        raise ValidationError(
            f"{label} keys differ: expected {sorted(expected)}, "
            f"got {sorted(actual)}"
        )


def validate_contract(contract: dict[str, Any]) -> None:
    _require_keys(
        contract,
        {"schema_version", "contract", "platform", "runtime"},
        "contract",
    )
    if contract["schema_version"] != 1:
        raise ValidationError("unsupported release-readiness schema")
    if contract["contract"] != "pleb-bound-release-readiness-v1":
        raise ValidationError("unexpected release-readiness contract name")

    platform = contract["platform"]
    if not isinstance(platform, dict):
        raise ValidationError("platform must be an object")
    _require_keys(
        platform,
        {
            "operating_system",
            "architecture",
            "executable_format",
            "byte_order",
            "abi",
            "object_type",
            "interpreter",
            "dynamic_dependencies",
            "forbidden_dynamic_tags",
            "require_pie",
            "require_relro",
            "require_non_executable_stack",
        },
        "platform",
    )
    expected_scalars = {
        "operating_system": "linux",
        "architecture": "x86_64",
        "executable_format": "ELF64",
        "byte_order": "little",
        "abi": "System V",
        "object_type": "DYN",
        "interpreter": "/lib64/ld-linux-x86-64.so.2",
    }
    for key, expected in expected_scalars.items():
        if platform[key] != expected:
            raise ValidationError(f"unsupported platform {key}")
    dependencies = platform["dynamic_dependencies"]
    if (
        not isinstance(dependencies, list)
        or dependencies != sorted(set(dependencies))
        or not dependencies
        or not all(
            isinstance(dependency, str)
            and re.fullmatch(r"[A-Za-z0-9.+_-]+", dependency)
            for dependency in dependencies
        )
    ):
        raise ValidationError("dynamic dependency allowlist is invalid")
    tags = platform["forbidden_dynamic_tags"]
    if tags != ["RPATH", "RUNPATH"]:
        raise ValidationError("dynamic-tag denylist is invalid")
    for key in (
        "require_pie",
        "require_relro",
        "require_non_executable_stack",
    ):
        if platform[key] is not True:
            raise ValidationError(f"{key} must be enabled")

    runtime = contract["runtime"]
    if not isinstance(runtime, dict):
        raise ValidationError("runtime must be an object")
    _require_keys(
        runtime,
        {
            "update_hz",
            "soak_hours",
            "soak_updates",
            "quick_updates",
            "state_directory_mode",
            "state_file_mode",
            "runtime_log_max_bytes",
            "state_files",
            "clean_install_commands",
        },
        "runtime",
    )
    if (
        runtime["update_hz"] != 30
        or runtime["soak_hours"] != 24
        or runtime["soak_updates"]
        != runtime["update_hz"] * runtime["soak_hours"] * 60 * 60
        or runtime["quick_updates"] != 36000
    ):
        raise ValidationError("runtime duration contract is inconsistent")
    if (
        runtime["state_directory_mode"] != "0700"
        or runtime["state_file_mode"] != "0600"
        or runtime["runtime_log_max_bytes"] != 16 * 1024
        or runtime["state_files"]
        != ["release-recovery.save", "runtime.log"]
    ):
        raise ValidationError("runtime writable-path contract is invalid")
    commands = runtime["clean_install_commands"]
    if not isinstance(commands, list) or not commands:
        raise ValidationError("clean-install command list is empty")
    seen: set[str] = set()
    for index, command in enumerate(commands):
        if not isinstance(command, dict):
            raise ValidationError(f"command {index} must be an object")
        _require_keys(command, {"arguments", "required_output"}, "command")
        arguments = command["arguments"]
        required_output = command["required_output"]
        if (
            not isinstance(arguments, list)
            or not arguments
            or not all(isinstance(value, str) and value for value in arguments)
            or arguments[0] not in EXPECTED_COMMANDS
            or arguments[0] in seen
        ):
            raise ValidationError(f"command {index} arguments are invalid")
        seen.add(arguments[0])
        for argument in arguments:
            if "{" in argument or "}" in argument:
                if argument != "{state}":
                    raise ValidationError(
                        f"command {index} has an invalid placeholder"
                    )
        if (
            not isinstance(required_output, list)
            or not required_output
            or not all(
                isinstance(value, str)
                and value
                and "\n" not in value
                for value in required_output
            )
        ):
            raise ValidationError(f"command {index} output policy is invalid")
    if seen != EXPECTED_COMMANDS:
        raise ValidationError("clean-install command coverage is incomplete")


def load_contract(path: Path) -> dict[str, Any]:
    try:
        contract = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        raise ValidationError(f"cannot read contract: {exc}") from exc
    if not isinstance(contract, dict):
        raise ValidationError("contract root must be an object")
    validate_contract(contract)
    return contract


def parse_elf_header(binary: bytes) -> dict[str, Any]:
    if len(binary) < 64 or binary[:4] != b"\x7fELF":
        raise ValidationError("executable is not an ELF file")
    if binary[4] != 2:
        raise ValidationError("executable is not ELF64")
    if binary[5] != 1:
        raise ValidationError("executable is not little-endian")
    if binary[6] != 1 or binary[7] != 0:
        raise ValidationError("ELF version or ABI is unsupported")
    object_type, machine = struct.unpack_from("<HH", binary, 16)
    if object_type != 3:
        raise ValidationError("executable is not a PIE-compatible DYN object")
    if machine != 62:
        raise ValidationError("executable is not x86-64")
    return {
        "format": "ELF64",
        "byte_order": "little",
        "abi": "System V",
        "object_type": "DYN",
        "machine": "x86_64",
    }


def parse_readelf(output: str, platform: dict[str, Any]) -> dict[str, Any]:
    interpreter_match = re.search(
        r"\[Requesting program interpreter: ([^\]]+)\]", output
    )
    if not interpreter_match:
        raise ValidationError("ELF interpreter is missing")
    interpreter = interpreter_match.group(1)
    if interpreter != platform["interpreter"]:
        raise ValidationError("ELF interpreter differs from the contract")
    dependencies = sorted(
        re.findall(r"\(NEEDED\).*Shared library: \[([^\]]+)\]", output)
    )
    if dependencies != platform["dynamic_dependencies"]:
        raise ValidationError("dynamic dependencies differ from the allowlist")
    for tag in platform["forbidden_dynamic_tags"]:
        if re.search(rf"\({re.escape(tag)}\)", output):
            raise ValidationError(f"forbidden dynamic tag {tag} is present")
    flags = re.search(r"\(FLAGS_1\)[ \t]+Flags:([^\n]*)", output)
    if not flags or "PIE" not in flags.group(1).split():
        raise ValidationError("PIE dynamic flag is missing")
    if not any(
        line.lstrip().startswith("GNU_RELRO") for line in output.splitlines()
    ):
        raise ValidationError("GNU_RELRO program header is missing")
    stack_lines = [
        line.split()
        for line in output.splitlines()
        if line.lstrip().startswith("GNU_STACK")
    ]
    if len(stack_lines) != 1 or len(stack_lines[0]) < 3:
        raise ValidationError("GNU_STACK program header is missing")
    stack_flags = stack_lines[0][-2]
    if "E" in stack_flags:
        raise ValidationError("executable stack is enabled")
    return {
        "interpreter": interpreter,
        "dynamic_dependencies": dependencies,
        "pie": True,
        "relro": True,
        "executable_stack": False,
    }


def validate_runtime_log(path: Path, maximum: int) -> int:
    try:
        payload = path.read_bytes()
    except OSError as exc:
        raise ValidationError(f"cannot read runtime log: {exc}") from exc
    if not payload or len(payload) > maximum or not payload.endswith(b"\n"):
        raise ValidationError("runtime log size or terminator is invalid")
    try:
        lines = payload.decode("ascii").splitlines()
    except UnicodeDecodeError as exc:
        raise ValidationError("runtime log is not ASCII") from exc
    previous = 0
    for line in lines:
        match = LOG_PATTERN.fullmatch(line)
        if not match:
            raise ValidationError("runtime log record is malformed")
        sequence = int(match.group(1))
        if sequence != previous + 1:
            raise ValidationError("runtime log sequence is not contiguous")
        previous = sequence
    return len(lines)


def normalized_command_output(output: str) -> str:
    """Remove measurements that are informational in structural test mode."""
    return PERFORMANCE_TIMING_PATTERN.sub(
        "average-us=<measured> p95-us=<measured> worst-us=<measured>",
        output,
    )


def _member_name(member: tarfile.TarInfo) -> str:
    name = member.name
    while name.startswith("./"):
        name = name[2:]
    pure = PurePosixPath(name)
    if (
        not name
        or pure.is_absolute()
        or ".." in pure.parts
        or "\\" in name
    ):
        raise ValidationError("archive member path is unsafe")
    return pure.as_posix()


def extract_archive(archive: Path, destination: Path) -> None:
    seen: set[str] = set()
    try:
        source = tarfile.open(archive, "r:gz")
    except (OSError, tarfile.TarError) as exc:
        raise ValidationError(f"cannot open release archive: {exc}") from exc
    with source:
        for member in source.getmembers():
            name = _member_name(member)
            if name in seen:
                raise ValidationError("archive contains a duplicate path")
            seen.add(name)
            if name == ".":
                if not member.isdir():
                    raise ValidationError("archive root is not a directory")
                continue
            target = destination / name
            if member.isdir():
                target.mkdir(parents=True, exist_ok=True)
                os.chmod(target, member.mode & 0o777)
            elif member.isreg():
                target.parent.mkdir(parents=True, exist_ok=True)
                stream = source.extractfile(member)
                if stream is None:
                    raise ValidationError("archive file cannot be read")
                with stream, target.open("xb") as output:
                    shutil.copyfileobj(stream, output)
                os.chmod(target, member.mode & 0o777)
            else:
                raise ValidationError("archive contains a link or special file")


def tree_snapshot(root: Path) -> dict[str, tuple[str, int, int, str]]:
    snapshot: dict[str, tuple[str, int, int, str]] = {}
    for path in sorted(root.rglob("*")):
        relative = path.relative_to(root).as_posix()
        status = path.lstat()
        mode = stat.S_IMODE(status.st_mode)
        if path.is_dir():
            snapshot[relative] = ("directory", mode, 0, "")
        elif path.is_file():
            digest = hashlib.sha256(path.read_bytes()).hexdigest()
            snapshot[relative] = ("file", mode, status.st_size, digest)
        else:
            raise ValidationError("installed tree contains a special entry")
    return snapshot


def make_tree_read_only(root: Path) -> None:
    paths = sorted(root.rglob("*"), key=lambda path: len(path.parts), reverse=True)
    for path in paths:
        if path.is_dir():
            os.chmod(path, 0o555)
        elif path.is_file():
            mode = stat.S_IMODE(path.stat().st_mode)
            os.chmod(path, 0o555 if mode & 0o111 else 0o444)
    os.chmod(root, 0o555)


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for block in iter(lambda: source.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def validate_archive(
    contract: dict[str, Any], archive: Path
) -> dict[str, Any]:
    readelf = shutil.which("readelf")
    if not readelf:
        raise ValidationError("readelf is required for platform validation")
    with tempfile.TemporaryDirectory(prefix="pleb-bound-release-") as temporary:
        workspace = Path(temporary)
        install_root = workspace / "install"
        install_root.mkdir(mode=0o700)
        extract_archive(archive, install_root)
        binary = install_root / "usr/bin/pleb-bound"
        data_root = install_root / "usr/share/pleb-bound"
        if not binary.is_file() or not data_root.is_dir():
            raise ValidationError("installed executable or data tree is missing")
        elf = parse_elf_header(binary.read_bytes()[:64])
        readelf_run = subprocess.run(
            [readelf, "-h", "-l", "-d", "-W", str(binary)],
            check=False,
            text=True,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            timeout=30,
        )
        if readelf_run.returncode != 0:
            raise ValidationError("readelf could not inspect the executable")
        dynamic = parse_readelf(
            readelf_run.stdout, contract["platform"]
        )

        make_tree_read_only(install_root)
        before = tree_snapshot(install_root)
        state_root = workspace / "state"
        state_root.mkdir(mode=0o700)
        home_root = workspace / "home"
        home_root.mkdir(mode=0o700)
        working_directory = workspace / "working"
        working_directory.mkdir(mode=0o500)
        environment = {
            "HOME": str(home_root),
            "XDG_DATA_HOME": str(state_root),
            "PLEB_BOUND_DATA_DIR": str(data_root),
            "LANG": "C",
            "LC_ALL": "C",
            "PATH": "/usr/bin:/bin",
        }
        command_hashes: list[str] = []
        for command in contract["runtime"]["clean_install_commands"]:
            arguments = [
                str(state_root) if value == "{state}" else value
                for value in command["arguments"]
            ]
            completed = subprocess.run(
                [str(binary), *arguments],
                cwd=working_directory,
                env=environment,
                check=False,
                text=True,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                timeout=180,
            )
            combined = completed.stdout + completed.stderr
            if completed.returncode != 0:
                raise ValidationError(
                    f"clean-install command {arguments[0]} failed"
                )
            for required in command["required_output"]:
                if required not in combined:
                    raise ValidationError(
                        f"clean-install command {arguments[0]} "
                        f"missed required output"
                    )
            command_hashes.append(
                hashlib.sha256(
                    normalized_command_output(combined).encode("utf-8")
                ).hexdigest()
            )
        after = tree_snapshot(install_root)
        if before != after:
            raise ValidationError("installed tree changed during clean run")
        if any(home_root.iterdir()) or any(working_directory.iterdir()):
            raise ValidationError("runtime wrote outside the state directory")
        app_state = state_root / "pleb-bound"
        if (
            not app_state.is_dir()
            or stat.S_IMODE(app_state.stat().st_mode)
            != int(contract["runtime"]["state_directory_mode"], 8)
        ):
            raise ValidationError("private state directory mode is invalid")
        actual_state_files = sorted(
            path.name for path in app_state.iterdir() if path.is_file()
        )
        if actual_state_files != contract["runtime"]["state_files"]:
            raise ValidationError("runtime state-file allowlist differs")
        for path in app_state.iterdir():
            if (
                not path.is_file()
                or stat.S_IMODE(path.stat().st_mode)
                != int(contract["runtime"]["state_file_mode"], 8)
            ):
                raise ValidationError("private state file mode is invalid")
        log_records = validate_runtime_log(
            app_state / "runtime.log",
            contract["runtime"]["runtime_log_max_bytes"],
        )
        if log_records != 4:
            raise ValidationError("quick test emitted an unexpected log count")

        report: dict[str, Any] = {
            "schema_version": 1,
            "contract": contract["contract"],
            "archive_sha256": sha256_file(archive),
            "binary_sha256": sha256_file(binary),
            "platform": {**elf, **dynamic},
            "clean_install": {
                "commands": len(command_hashes),
                "command_output_sha256": command_hashes,
                "install_entries": len(before),
                "state_files": actual_state_files,
                "log_records": log_records,
                "tree_unchanged": True,
            },
        }
        canonical = json.dumps(
            report, sort_keys=True, separators=(",", ":")
        ).encode("utf-8")
        report["summary_sha256"] = hashlib.sha256(canonical).hexdigest()
        return report


def write_report(report: dict[str, Any], path: Path) -> None:
    payload = json.dumps(report, indent=2, sort_keys=True) + "\n"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(payload, encoding="utf-8")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--contract",
        type=Path,
        default=ROOT / "packaging/release-readiness.json",
    )
    parser.add_argument("--archive", type=Path, required=True)
    parser.add_argument("--report", type=Path, required=True)
    arguments = parser.parse_args()
    try:
        contract = load_contract(arguments.contract)
        report = validate_archive(contract, arguments.archive)
        write_report(report, arguments.report)
    except ValidationError as exc:
        parser.error(str(exc))
    clean = report["clean_install"]
    platform = report["platform"]
    print(
        "PASS release-readiness-package "
        f"platform=linux/{platform['machine']} "
        f"deps={len(platform['dynamic_dependencies'])} "
        f"commands={clean['commands']} "
        f"state-files={len(clean['state_files'])} "
        f"log-records={clean['log_records']} "
        f"hash={report['summary_sha256']}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
