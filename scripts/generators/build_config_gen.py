"""
Make a default build.config, the Build Config of all the CPUs, run with the Kconfig environment of
cmake/modules/orchestrator.cmake. Each CPU's part of it: scripts/generators/cpu_build_config_gen.py.
1. The Kconfig defaults.
2. --input: files applied over them (prj.conf of the applications, a slave's has its prefix already).
3. --set: values over all of these (TLK_CPU_N22=y: a slave with an application is on).

Usage: build_config_gen.py <Kconfig.build> <build.config>
                           [--input <file> ...] [--set NAME=VALUE ...]
"""

import argparse
from pathlib import Path

import kconfiglib


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("kconfig", type=Path, help="The entry, Kconfig.build")
    parser.add_argument("config", type=Path, help="build.config")
    parser.add_argument("--input", action="append", default=[], help="Values over the defaults")
    parser.add_argument("--set", action="append", default=[], help="A value to set: NAME=VALUE")
    args = parser.parse_args()

    kconf = kconfiglib.Kconfig(str(args.kconfig.resolve()), warn=False)

    # 2.
    for path in args.input:
        kconf.load_config(path, replace=False)

    # 3.
    for item in args.set:
        name, value = item.split("=", 1)
        kconf.syms[name].set_value(value)

    kconf.write_config(str(args.config), save_old=False)


if __name__ == "__main__":
    main()
