"""
Parse all YAML files once and store the parsed data in a Python pickle file.
Usage: yaml_cache_gen.py <output.pkl> <file1.yaml> <file2.yaml> ...

Files of the same name are merged in the given order, as for their header
(cmake/modules/yaml_helper.cmake).

The output file contains the already parsed Python data structure,
so other scripts can load it directly with pickle.load() without parsing
the YAML files again.

To use the generated file:
    with open("properties.pkl", "rb") as f:
        properties = pickle.load(f)
"""

import argparse
import pickle
from pathlib import Path

import yaml
from benedict.core import merge


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("output", type=Path)
    parser.add_argument("yaml_files", nargs="+", type=Path)

    args = parser.parse_args()

    merged = {}

    for yaml_file in args.yaml_files:
        with yaml_file.open("r", encoding="utf-8") as file:
            merge(merged.setdefault(yaml_file.name, {}), yaml.safe_load(file) or {})

    properties = {}
    sources = {}

    for name, data in merged.items():
        # A key defined in two different files would silently lose one of them
        for key in data:
            if key in sources:
                raise SystemExit(f"yaml_cache_gen.py: '{key}' is defined both in {sources[key]} and in {name}")
            sources[key] = name

        properties.update(data)

    args.output.parent.mkdir(parents=True, exist_ok=True)

    with args.output.open("wb") as file:
        pickle.dump(
            properties,
            file,
            protocol=pickle.HIGHEST_PROTOCOL,
        )


if __name__ == "__main__":
    main()