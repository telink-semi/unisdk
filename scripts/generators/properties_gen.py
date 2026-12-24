"""
Property descriptions in YAML files rules:

"""

import sys
import yaml
import re

from pathlib import Path

from benedict.core import merge

INPUT_FILE = ""
OUT_FILE   = ""

#  Custom YAML integer constructor that preserves hexadecimal values as strings.
def construct_int_keeping_hex(loader, node):
    value_str = loader.construct_scalar(node)
    
    # Check if it matches the hex pattern
    if re.match(r'^0x[0-9a-fA-F]+$', value_str):
        return value_str
    
    return yaml.SafeLoader.construct_yaml_int(loader, node)

# Custom loader based on SafeLoader.  
# We create our own loader so we can modify how YAML values are interpreted.
class MySafeLoader(yaml.SafeLoader):
    pass

# Register a custom constructor for the YAML integer tag.  
# This replaces the default handling of integers so we can keep hex values unchanged.
MySafeLoader.add_constructor(
    'tag:yaml.org,2002:int',
    construct_int_keeping_hex
)

# Logging helper
def log(message, is_error=False):
    print(f"[properties_gen.py]: {INPUT_FILE} {message}")
    if is_error:
        sys.exit(1)

# Recursively parse nested YAML dict/list into a list of #define strings
def emit_defines(prefix, value, out):
    if isinstance(value, dict):
        # Recurse into each key, extending the define prefix
        for key, value in value.items():
            emit_defines(prefix + [key], value, out)

    elif isinstance(value, list):
        # Add elements count then each indexed element
        define_base = "UNISDK_" + "_".join(str(p).upper() for p in prefix)
        out.append(f"#define {define_base}_COUNT {len(value)}")
        
        for i, elem in enumerate(value):
            emit_defines(prefix + [i], elem, out)

    else:
        # Single element — Add a single #define
        define = "UNISDK_" + "_".join(str(p).upper() for p in prefix)
        # 1/0, not true/false: also right in #if without stdbool.h (e.g. in .S)
        if isinstance(value, bool):
            value = 1 if value else 0

        out.append(f"#define {define} {value}")

# Build the full header content from parsed YAML data
def generate_header(data):
    if not isinstance(data, dict):
        log("Top-level YAML must be a dict", is_error=True)

    defines = []
    for key, value in data.items():
        emit_defines([key], value, defines)

    lines = []
    lines.append("// Auto-generated from YAML")
    lines.append("")
    for define in defines:
        lines.append(define)
    lines.append("")

    return "\n".join(lines)

def main():
    if len(sys.argv) < 3:
        log("Usage: properties_gen.py <input.yaml>... <output.h>", is_error=True)

    global INPUT_FILE, OUT_FILE
    INPUT_FILE = " + ".join(sys.argv[1:-1])
    OUT_FILE   = sys.argv[-1]

    # Read and parse the input YAML files: each one is merged into the ones before it
    data = {}
    for input_file in sys.argv[1:-1]:
        try:
            with open(input_file, "r") as f:
                merge(data, yaml.load(f, Loader=MySafeLoader) or {})
        except FileNotFoundError:
            log(f"File not found: {input_file}", is_error=True)
        except yaml.YAMLError as e:
            log(f"YAML parse error: {e}", is_error=True)
        except Exception as e:
            log(f"Failed to read input: {e}", is_error=True)

    if not data:
        log("Empty or null YAML — nothing to generate")
        return

    # Generate header content
    try:
        content = generate_header(data)
    except SystemExit:
        raise
    except Exception as e:
        log(f"Failed to generate header: {e}", is_error=True)

    # Write output header file, only if it changed: the header is shared by the CPUs' builds
    try:
        out_file = Path(OUT_FILE)
        if not out_file.is_file() or out_file.read_text() != content:
            out_file.write_text(content)
    except Exception as e:
        log(f"Failed to write output: {e}", is_error=True)

    log("Generated")

if __name__ == "__main__":
    main()
