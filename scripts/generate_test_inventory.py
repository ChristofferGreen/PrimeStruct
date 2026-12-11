#!/usr/bin/env python3
"""Compatibility entrypoint: runs scripts/codegen/generate_test_inventory.py with the same arguments."""

import os
import sys
from pathlib import Path

target = Path(__file__).resolve().parent / "codegen" / "generate_test_inventory.py"
os.execv(sys.executable, [sys.executable, str(target), *sys.argv[1:]])
