#!/usr/bin/env python3
"""Compatibility entrypoint: runs scripts/dev/finish_todo.py with the same arguments."""

import os
import sys
from pathlib import Path

target = Path(__file__).resolve().parent / "dev" / "finish_todo.py"
os.execv(sys.executable, [sys.executable, str(target), *sys.argv[1:]])
