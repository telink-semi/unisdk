"""
Preprocess Kconfig templates: keep or drop `if {key} ... endif` blocks (`if {!key}`: the
opposite), expand ${...} macros from the merged properties (yaml_cache_gen.py) and expand
`for ... endfor` blocks. Used by kconfig_tree_gen.py on every Kconfig file it reads.
"""

import re


def get_yaml_value(properties, key):
    """Resolve a dotted/indexed key such as chip.memory.rom.size or bar[2]
    against the properties dict loaded from the pickle cache."""
    parts = key.split('.')
    val = properties
    for part in parts:
        m = re.match(r"(\w+)\[(\d+)\]$", part)
        if m:
            name, idx = m.group(1), int(m.group(2))
            if isinstance(val, dict) and name in val and isinstance(val[name], list):
                val = val[name]
                if 0 <= idx < len(val):
                    val = val[idx]
                else:
                    return None
            else:
                return None
        else:
            if isinstance(val, dict) and part in val:
                val = val[part]
            else:
                return None
    return val


def expand_if_blocks(template_text, properties):
    """Keep `if {key}` ... `endif` blocks whose key is true in properties (e.g. plic.supported),
    `if {!key}` ones whose key is false or missing, drop the others. Kconfig's own `if` blocks
    may be nested inside."""
    output_lines = []
    lines = template_text.splitlines()
    i = 0
    while i < len(lines):
        m_if = re.match(r"if\s+\{(!?)([A-Za-z0-9_.\[\]]+)\}$", lines[i].strip())

        if not m_if:
            output_lines.append(lines[i])
            i += 1
            continue

        # The matching endif: each endif closes the innermost if of either kind
        depth = 0
        end = i + 1
        while end < len(lines):
            if re.match(r"if\b", lines[end].strip()):
                depth += 1
            elif re.match(r"endif\b", lines[end].strip()):
                if depth == 0:
                    break
                depth -= 1
            end += 1
        else:
            raise SystemExit(f"parse_kconfig.py: '{lines[i].strip()}' has no endif")

        if bool(get_yaml_value(properties, m_if.group(2))) != bool(m_if.group(1)):
            output_lines.append(expand_if_blocks("\n".join(lines[i + 1:end]), properties))

        i = end + 1

    return "\n".join(output_lines)


def expand_macros(text, properties):
    """Replace ${key} occurrences with values resolved from properties."""

    def repl(match):
        key = match.group(1)

        if key.endswith(".count"):
            val = get_yaml_value(properties, key[:-6])
            if isinstance(val, list):
                return str(len(val))

        val = get_yaml_value(properties, key)

        if isinstance(val, list):
            return ",".join(str(item) for item in val)

        if isinstance(val, bool):
            return 'y' if val else 'n'

        if val is not None:
            return str(val)

        return match.group(0)

    return re.sub(r"\$\{([A-Za-z0-9_.\[\]]+)\}", repl, text)


def extract_block(lines, start_idx):
    """Extract lines up to the matching endfor, supporting nesting."""
    block_lines = []
    i = start_idx
    nest_level = 0
    while i < len(lines):
        line = lines[i]
        if re.match(r"for\s+\w+\s+in\s+range\s+\d+\s+\d+", line.strip()) or \
           re.match(r"for\s+\w+\s+in\s*\[.+\]", line.strip()):
            nest_level += 1
        elif line.strip().startswith("endfor"):
            if nest_level == 0:
                break
            nest_level -= 1
        block_lines.append(line)
        i += 1
    return block_lines, i


def expand_for_loops(template_text, properties):
    """Expand `for x in range a b` / `for x in [a, b, c]` ... `endfor` blocks."""
    output_lines = []
    lines = template_text.splitlines()
    i = 0
    while i < len(lines):
        line = lines[i]
        m_range = re.match(r"for\s+(\w+)\s+in\s+range\s+(\d+)\s+(\d+)", line.strip())
        m_list = re.match(r"for\s+(\w+)\s+in\s*\[(.+)\]", line.strip())

        if m_range:
            var_name, start, end = m_range.groups()
            start, end = int(start), int(end)
            block_lines, block_end = extract_block(lines, i + 1)
            for val in range(start, end):
                block_text = '\n'.join(
                    bl.replace(f"{{{var_name}}}", str(val)) for bl in block_lines
                )
                # Resolve the macros of this item first, e.g. an inner loop's ${list[{k}]}
                block_text = expand_macros(block_text, properties)
                output_lines.append(expand_for_loops(block_text, properties))
            i = block_end

        elif m_list:
            var_name, values = m_list.groups()
            items = [v.strip() for v in values.split(',')]
            block_lines, block_end = extract_block(lines, i + 1)
            for val in items:
                block_text = '\n'.join(
                    bl.replace(f"{{{var_name}}}", val) for bl in block_lines
                )
                block_text = expand_macros(block_text, properties)
                output_lines.append(expand_for_loops(block_text, properties))
            i = block_end

        elif line.strip().startswith("endfor"):
            pass
        else:
            output_lines.append(line)

        i += 1
    return "\n".join(output_lines)


TEMPLATE_RE = re.compile(r"^\s*(?:if\s+\{!?[\w.\[\]]+\}|for\s+\w+\s+in\b)|\$\{", re.M)


def is_template(text):
    """A template: it has an `if {key}`, a `for` loop or a ${key} (a plain Kconfig file parses to itself)."""
    return bool(TEMPLATE_RE.search(text))


def parse(text, properties):
    """The template filled from the properties."""
    # Drop the if-blocks of what the properties don't have, before their ${...} references
    text = expand_if_blocks(text, properties)
    # First macro pass (resolves plain ${...} references)
    text = expand_macros(text, properties)
    # Expand for-loops (may introduce new ${...} references via {var} substitution)
    text = expand_for_loops(text, properties)
    # Second macro pass, to resolve macros produced by the for-loop expansion
    return expand_macros(text, properties)
