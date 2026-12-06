#!/usr/bin/env python3
"""Run single-edit business-rule mutants in a temporary build directory."""

import argparse
import os
import shlex
import subprocess
import tempfile
from dataclasses import dataclass
from pathlib import Path


@dataclass(frozen=True)
class Mutation:
    name: str
    module: str
    suite: str
    before: str
    after: str


MUTATIONS = (
    Mutation("reserve_excludes_equal", "product", "product", "quantity > product->stock",
             "quantity >= product->stock"),
    Mutation("sku_drops_form_feed", "product", "product", " || c == '\\f'", ""),
    Mutation("sku_drops_vertical_tab", "product", "product", " || c == '\\v'", ""),
    Mutation("cart_replaces_quantity", "cart", "cart", "line->quantity += quantity",
             "line->quantity = quantity"),
    Mutation("remove_missing_fails", "cart", "cart", "return US_OK;\n}\n\nint64_t us_cart_subtotal",
             "return US_ERR_NOT_FOUND;\n}\n\nint64_t us_cart_subtotal"),
    Mutation("save10_excludes_threshold", "pricing", "pricing", "price.subtotal >= 10000",
             "price.subtotal > 10000"),
    Mutation("vip_requires_one", "pricing", "pricing", "if (vip)", "if (vip == 1)"),
    Mutation("tax_rounds_down", "pricing", "pricing", "* basis_points + 5000",
             "* basis_points + 0"),
    Mutation("shipping_excludes_threshold", "pricing", "pricing", "discounted >= 5000",
             "discounted > 5000"),
    Mutation("order_truncates_username", "order", "order", "username_length + 1",
             "username_length - 1"),
    Mutation("order_omits_snapshot_stock", "order", "order",
             "next.cart.lines[i].product = *cart->lines[i].product;",
             "next.cart.lines[i].product = *cart->lines[i].product;\n"
             "        next.cart.lines[i].product.stock = 0;"),
    Mutation("csv_narrows_price", "files", "files", "\\r\\n\", product->price_cents, product->stock)",
             "\\r\\n\", (int64_t)(uint32_t)product->price_cents, product->stock)"),
)


def flags(name, default=""):
    return shlex.split(os.environ.get(name, default))


def build_and_test(root, temporary, smoke):
    compiler = flags("CC", "cc")
    compile_flags = ["-std=c11", "-O0", "-Wall", "-Wextra", "-Wpedantic", "-Wconversion",
                     "-Wshadow", "-I", root / "include", "-I", root / "src", *flags("CPPFLAGS")]
    link_flags = [*flags("LDFLAGS"), *flags("LDLIBS", "-lcrypto")]

    def compile_object(source, target):
        subprocess.run([*compiler, *compile_flags, "-c", source, "-o", target], check=True)

    def execute(suite_object, objects, name):
        binary = temporary / name
        subprocess.run([*compiler, "-o", binary, suite_object, *objects, *link_flags], check=True)
        return subprocess.run([binary], text=True, capture_output=True, timeout=30)

    originals = {}
    for source in sorted((root / "src").glob("*.c")):
        if source.stem != "main":
            target = temporary / f"{source.stem}.o"
            compile_object(source, target)
            originals[source.stem] = target

    suites = {"main"} if smoke else {mutation.suite for mutation in MUTATIONS}
    suite_objects = {}
    for suite in sorted(suites):
        target = temporary / f"test_{suite}.o"
        compile_object(root / "tests" / f"test_{suite}.c", target)
        suite_objects[suite] = target
        result = execute(target, originals.values(), f"original_{suite}")
        if result.returncode:
            raise RuntimeError(f"Original {suite} suite failed:\n{result.stdout}{result.stderr}")

    killed = 0
    for mutation in MUTATIONS:
        source = (root / "src" / f"{mutation.module}.c").read_text()
        if source.count(mutation.before) != 1:
            raise RuntimeError(f"Expected a unique edit for {mutation.name}")
        mutated = temporary / f"{mutation.name}.c"
        mutated.write_text(source.replace(mutation.before, mutation.after, 1))
        target = temporary / f"{mutation.name}.o"
        compile_object(mutated, target)
        objects = dict(originals, **{mutation.module: target})
        suite = suite_objects["main" if smoke else mutation.suite]
        result = execute(suite, objects.values(), mutation.name)
        if result.returncode == 0:
            print(f"SURVIVED {mutation.name}")
        elif result.returncode == 1 and "[FAIL]" in result.stdout:
            killed += 1
            failed = [line.removeprefix("[FAIL] ") for line in result.stdout.splitlines()
                      if line.startswith("[FAIL] ")]
            print(f"KILLED   {mutation.name}: {', '.join(failed)}")
        else:
            raise RuntimeError(f"Unexpected failure for {mutation.name}:\n{result.stdout}{result.stderr}")
    print(f"Killed {killed}/{len(MUTATIONS)}; survived {len(MUTATIONS) - killed}/{len(MUTATIONS)}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--smoke", action="store_true", help="use the three initial smoke tests")
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory(prefix="unishop-mutation-") as temporary:
        build_and_test(root, Path(temporary), args.smoke)


if __name__ == "__main__":
    main()
