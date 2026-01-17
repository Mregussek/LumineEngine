#!/usr/bin/env python
"""
LumineEngine runner script.

This module provides a CLI for generating, building, and running
the LumineEngine project using CMake presets.
"""

from __future__ import annotations

import argparse
import json
import logging
import platform
import subprocess
import sys
from collections.abc import Sequence
from dataclasses import dataclass
from enum import Enum
from pathlib import Path


class BuildMode(Enum):
    """Build configuration mode."""

    RELEASE = "release"
    DEBUG = "debug"


class GraphicsAPI(Enum):
    """Supported graphics APIs."""

    VULKAN = "vulkan"
    DIRECTX12 = "dx12"


class Architecture(Enum):
    """Target architecture configuration."""

    X64 = "x64"
    X86 = "x86"

    @property
    def vs_arch(self) -> str:
        """Return the Visual Studio architecture identifier."""
        match self:
            case Architecture.X64:
                return "amd64"
            case Architecture.X86:
                return "x86"

    @property
    def vs_host_arch(self) -> str:
        """Return the Visual Studio host architecture identifier."""
        match self:
            case Architecture.X64:
                return "amd64"
            case Architecture.X86:
                return "amd64"  # Cross-compile from x64 host


class PlatformOS(Enum):
    """Supported operating systems."""

    WIN64 = "win64"
    LINUX64 = "linux64"

    @property
    def architecture(self) -> Architecture:
        """Return the target architecture for this platform."""
        match self:
            case PlatformOS.WIN64 | PlatformOS.LINUX64:
                return Architecture.X64


class RunnerError(Exception):
    """Base exception for runner errors."""

    pass


class PresetNotFoundError(RunnerError):
    """Raised when a CMake preset cannot be found."""

    def __init__(self, required_params: set[str]) -> None:
        self.required_params = required_params
        super().__init__(f"No valid preset found for: {required_params}")


class CommandExecutionError(RunnerError):
    """Raised when a command execution fails."""

    def __init__(self, command: str, return_code: int, stderr: str = "") -> None:
        self.command = command
        self.return_code = return_code
        self.stderr = stderr
        super().__init__(
            f"Command '{command}' failed with code {return_code}"
            + (f": {stderr}" if stderr else "")
        )


def ensure_path_exists(path: Path | str) -> None:
    path = Path(path)
    if not path.exists():
        raise FileNotFoundError(path)


def get_subdirectories(path: Path) -> list[Path]:
    return [entry for entry in path.iterdir() if entry.is_dir()]


@dataclass(frozen=True)
class RunnerArgs:

    generate: bool
    build: bool
    clean: bool
    run: bool
    open_ide: bool
    mode: BuildMode
    graphics: GraphicsAPI

    @classmethod
    def from_cli(cls, args: Sequence[str] | None = None) -> RunnerArgs:
        parser = argparse.ArgumentParser(description="LumineEngine runner script")
        parser.add_argument(
            "-m", "--mode",
            choices=[m.value for m in BuildMode],
            default=BuildMode.RELEASE.value,
            help=f"Specify generate/build mode (default: {BuildMode.RELEASE.value})",
        )
        parser.add_argument(
            "-g", "--graphics",
            choices=[g.value for g in GraphicsAPI],
            default=GraphicsAPI.VULKAN.value,
            help=f"Specify graphics API (default: {GraphicsAPI.VULKAN.value})",
        )
        parser.add_argument(
            "--generate",
            action="store_true",
            help="Generates the project (--graphics flag dependent)",
        )
        parser.add_argument(
            "--build",
            action="store_true",
            help="Builds the project (--graphics flag dependent, call --generate before!)",
        )
        parser.add_argument(
            "--clean",
            action="store_true",
            help="Cleans the build project (--graphics flag dependent)",
        )
        parser.add_argument(
            "--run",
            action="store_true",
            help="Runs the sandbox",
        )
        parser.add_argument(
            "--open",
            action="store_true",
            help="Opens the project in IDE (Visual Studio)",
        )

        parsed = parser.parse_args(args)
        return cls(
            generate=parsed.generate,
            build=parsed.build,
            clean=parsed.clean,
            run=parsed.run,
            open_ide=parsed.open,
            mode=BuildMode(parsed.mode),
            graphics=GraphicsAPI(parsed.graphics),
        )


class PlatformDetector:

    @staticmethod
    def get_current() -> PlatformOS:
        system = platform.system().lower()
        if system == "windows":
            return PlatformOS.WIN64
        if system == "linux":
            return PlatformOS.LINUX64
        raise RunnerError(f"Unsupported platform: {system}")

    @staticmethod
    def is_windows() -> bool:
        return platform.system().lower() == "windows"


class CMakePresetsParser:

    DEFAULT_PRESETS_FILE = Path("CMakePresets.json")

    def __init__(self, presets_file: Path | None = None) -> None:
        presets_path = presets_file or self.DEFAULT_PRESETS_FILE
        ensure_path_exists(presets_path)

        logging.debug(f"Loading CMake presets from {presets_path}...")

        with presets_path.open("r", encoding="utf-8") as file:
            presets = json.load(file)

        if not presets:
            raise RunnerError(f"Could not load CMake presets from {presets_path}")

        def filter_visible(preset_list: list[dict]) -> list[dict]:
            return [p for p in preset_list if not p.get("hidden", False)]

        self._build_presets = filter_visible(presets.get("buildPresets", []))
        self._configure_presets = filter_visible(presets.get("configurePresets", []))

        logging.debug(f"Loaded {len(self._configure_presets)} configure presets")
        logging.debug(f"Loaded {len(self._build_presets)} build presets")

    def get_configure_preset(
        self, platform_os: PlatformOS, mode: BuildMode, graphics_api: GraphicsAPI
    ) -> str:
        preset = self._find_preset(
            self._configure_presets,
            {platform_os.value, mode.value, graphics_api.value},
        )
        logging.info(f"Selected configure preset: {preset}")
        return preset

    def get_build_preset(
        self, platform_os: PlatformOS, mode: BuildMode, graphics_api: GraphicsAPI
    ) -> str:
        preset = self._find_preset(
            self._build_presets,
            {platform_os.value, mode.value, graphics_api.value},
        )
        logging.info(f"Selected build preset: {preset}")
        return preset

    @staticmethod
    def _find_preset(presets: list[dict], required_params: set[str]) -> str:
        logging.debug(f"Finding preset for {required_params}...")

        for preset in presets:
            name = preset.get("name", "")
            name_parts = set(name.split("_"))
            if required_params.issubset(name_parts):
                logging.debug(f"Found matching preset: {name}")
                return name

        raise PresetNotFoundError(required_params)


@dataclass(frozen=True)
class CMakeCommands:

    @staticmethod
    def generate(preset: str) -> list[str]:
        return ["cmake", f"--preset={preset}"]

    @staticmethod
    def build(preset: str) -> list[str]:
        return ["cmake", "--build", f"--preset={preset}"]

    @staticmethod
    def fresh(preset: str) -> list[str]:
        return ["cmake", "--fresh", f"--preset={preset}"]


class WindowsRunner:

    DEFAULT_VS_BASE_PATHS: list[Path] = [
        Path("C:/Program Files/Microsoft Visual Studio/18")
    ]
    DEFAULT_SANDBOX_FILENAME: str = "LumineSandbox.exe"

    def __init__(self, platform_os: PlatformOS) -> None:
        self._platform_os = platform_os
        vs_base = self._find_vs_base_path()
        vs_edition = self._find_vs_edition(vs_base)
        self._vs_dev_cmd = self._find_dev_cmd(vs_edition)

    def run_dev_command(
        self, command: list[str], *, wait: bool = True,
    ) -> None:
        cmd_str = " ".join(command)
        arch = self._platform_os.architecture
        dev_command = (
            f'cmd.exe /c ""{self._vs_dev_cmd}" '
            f'-arch={arch.vs_arch} -host_arch={arch.vs_host_arch} && {cmd_str}"'
        )
        logging.info(f"Running dev command: {cmd_str}\n")

        process = subprocess.Popen(
            dev_command,
            stdout=subprocess.PIPE if wait else None,
            stderr=subprocess.STDOUT if wait else None,
            text=True,
            encoding="utf-8",
            errors="replace",
            bufsize=1
        )

        if wait:
            assert process.stdout is not None
            for line in process.stdout:
                print(line, end="", flush=True)

            process.wait()

            if process.returncode != 0:
                raise CommandExecutionError(cmd_str, process.returncode)

            logging.info(f"Command '{cmd_str}' executed successfully.")

    def run_sandbox(self, build_mode: BuildMode) -> None:
        sandbox = (
            Path.cwd() / "build" / "bin" / build_mode.value / self.DEFAULT_SANDBOX_FILENAME
        )
        ensure_path_exists(sandbox)

        logging.info(f"Running: {sandbox}\n")
        subprocess.run([str(sandbox)], check=True)

    def open_visual_studio(self) -> None:
        self.run_dev_command(["devenv", "."], wait=False)

    def _find_vs_base_path(self) -> Path:
        logging.debug("Searching for VS base path...")

        for base_path in self.DEFAULT_VS_BASE_PATHS:
            if base_path.exists():
                logging.debug(f"Found VS base path: {base_path}")
                return base_path

        raise FileNotFoundError("Visual Studio 2022 installation")

    def _find_vs_edition(self, vs_base: Path) -> Path:
        """Find an installed VS edition."""
        logging.debug("Searching for VS edition...")

        editions = get_subdirectories(vs_base)
        if not editions:
            raise FileNotFoundError(f"VS edition in {vs_base}")

        edition = editions[0]
        logging.debug(f"Found VS edition: {edition}")
        return edition

    def _find_dev_cmd(self, vs_edition: Path) -> Path:
        """Find the VsDevCmd.bat path."""
        logging.debug("Searching for VsDevCmd.bat...")

        dev_cmd = vs_edition / "Common7" / "Tools" / "VsDevCmd.bat"
        ensure_path_exists(dev_cmd)

        logging.debug(f"Found VsDevCmd.bat: {dev_cmd}")
        return dev_cmd


def configure_logging() -> None:
    script_name = Path(__file__).name
    logging.basicConfig(
        level=logging.INFO,
        format=f"{script_name} %(asctime)s -%(levelname)s- %(message)s",
        datefmt="%H:%M:%S",
    )


def main() -> int:
    configure_logging()

    try:
        platform_os = PlatformDetector.get_current()
    except RunnerError as e:
        logging.error(str(e))
        return 1

    if not PlatformDetector.is_windows():
        logging.error("Only Windows is currently supported.")
        return 1

    runner = WindowsRunner(platform_os)
    args = RunnerArgs.from_cli()
    cmake_presets = CMakePresetsParser()

    try:
        if args.open_ide:
            runner.open_visual_studio()
            return 0

        if args.clean:
            clean_preset = cmake_presets.get_configure_preset(
                platform_os, args.mode, args.graphics
            )
            runner.run_dev_command(CMakeCommands.fresh(clean_preset))
            return 0

        if args.generate:
            conf_preset = cmake_presets.get_configure_preset(
                platform_os, args.mode, args.graphics
            )
            runner.run_dev_command(CMakeCommands.generate(conf_preset))

        if args.build:
            build_preset = cmake_presets.get_build_preset(
                platform_os, args.mode, args.graphics
            )
            runner.run_dev_command(CMakeCommands.build(build_preset))

        if args.run:
            runner.run_sandbox(args.mode)

    except RunnerError as e:
        logging.error(str(e))
        return 1

    return 0


if __name__ == "__main__":
    sys.exit(main())
