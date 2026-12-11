#!/usr/bin/env python3
"""Compatibility entrypoint: runs scripts/checks/check_failing_tests_doc.py with the same arguments."""

import os
import sys
from pathlib import Path

target = Path(__file__).resolve().parent / "checks" / "check_failing_tests_doc.py"
os.execv(sys.executable, [sys.executable, str(target), *sys.argv[1:]])
