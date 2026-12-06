#!/usr/bin/env python3
"""Write a minimal deterministic corpus for the product-line grammar."""

import argparse
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    args = parser.parse_args()
    args.directory.mkdir(parents=True, exist_ok=True)
    maximums = b"ABCDEFGHIJKLMNO," + b"N" * 63 + b",9223372036854775807,2147483647\r\n"
    records = {
        "normal": b"book,Testing in C,4999,10",
        "normalized": b" book ,Notes,0,0\r\n",
        "no-description": b"A,,1,1\n",
        "maximum-fields": maximums,
        "maximum-line": maximums.rjust(128, b" "),
        "incomplete": b"A,Notes,0",
    }
    for name, record in records.items():
        (args.directory / name).write_bytes(record)


if __name__ == "__main__":
    main()
