#!/usr/bin/env python3
"""Compatibility entry point for the shared Eden smoke test."""

import runpy
from pathlib import Path

runpy.run_path(str(Path(__file__).resolve().parents[1] / "eden-smoke-test.py"), run_name="__main__")
