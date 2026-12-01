from collections import defaultdict
from pathlib import Path
import logging
import re

from scripts.pinmux.data.pinmux_error import ConflictedPinsError, MismatchedAliasError, UnassignedFunctionError, UnavailableAliasError
from scripts.pinmux.data.pinmux_name import PinmuxAliasName, PinmuxFunctionName, PortPinName
from scripts.pinmux.data.pinmux_identifier import PinmuxIdentifier, PinmuxType


from typing import TYPE_CHECKING


if TYPE_CHECKING:
    from scripts.pinmux.data.pinmux_context import PinmuxContext


logger = logging.getLogger(__name__)


# PXX=FUNCTION(ALIAS1,ALIAS2), PXX=FUNCTION or PXX=(ALIAS) for function-less aliases
LINE_PATTERN = re.compile(r"^(P[A-Z][0-7])\s*=\s*([A-Z0-9_]*)\s*(?:\(([A-Z0-9_,\s]*)\))?$")


def parse_line(line: str) -> tuple[PortPinName, PinmuxFunctionName | None, list[PinmuxAliasName]] | None:
    """Parse a single .pinmux line, return None if it is malformed."""

    m = LINE_PATTERN.match(line.strip())

    if not m:
        return None

    port_pin, function, aliases = m.groups()
    aliases = [PinmuxAliasName(a.strip()) for a in (aliases or "").split(",") if a.strip()]

    if not function and not aliases:
        return None

    return PortPinName(port_pin), PinmuxFunctionName(function) if function else None, aliases


class PinmuxData:
    """Represent the complete pinmux configuration unit."""

    id: PinmuxIdentifier
    pinmux: dict[PortPinName, PinmuxFunctionName]
    aliases: dict[PinmuxAliasName, PortPinName]

    def __init__(self) -> None:
        self.id = PinmuxIdentifier()
        self.pinmux = {}
        self.aliases = {}

    def __eq__(self, other) -> bool:
        return (isinstance(other, PinmuxData) and self.id == other.id
                and self.pinmux == other.pinmux and self.aliases == other.aliases)

    @property
    def reversed(self) -> defaultdict[PinmuxFunctionName, set[PortPinName]]:
        """Calculate the reversed one-to-many relation between the functions and pins."""

        reversed: defaultdict[PinmuxFunctionName, set[PortPinName]] = defaultdict(set)

        for port_pin, function in self.pinmux.items():
            reversed[function].add(port_pin)

        return reversed

    def reverse_lookup(self, _function: PinmuxFunctionName) -> set[PortPinName]:
        """Search for pins that select the given function."""

        return set([port_pin for port_pin, function in self.pinmux.items() if function == _function])

    def aliases_of(self, _port_pin: PortPinName) -> list[PinmuxAliasName]:
        """Search for aliases bound to the given pin."""

        return sorted([alias for alias, port_pin in self.aliases.items() if port_pin == _port_pin])

    def reconcile_aliases(self, context: "PinmuxContext") -> None:
        """
        Keep every alias on a pin with its function. An alias of a non-repeatable function
        follows that function when it sits on a single pin (a required one gets bound there
        even if it was unbound), otherwise the alias is unbound.
        """

        for alias in context.aliases.values():
            if alias.function is None:
                continue

            port_pin = self.aliases.get(alias.name)

            if port_pin is not None and self.pinmux.get(port_pin) == alias.function:
                continue

            if port_pin is None and alias.optional:
                continue

            port_pins = self.reverse_lookup(alias.function)

            if not context.functions[alias.function].repeatable and len(port_pins) == 1:
                self.aliases[alias.name] = port_pins.pop()
            else:
                self.aliases.pop(alias.name, None)

    def is_valid(self, context: "PinmuxContext") -> bool:
        """Check if pinmux is valid in the given context."""
        try:
            return self.validate(context)
        except:
            return False

    def validate(self, context: "PinmuxContext") -> bool:
        """Return True if pinmux is valid in the given context, otherwise throw PinmuxError."""

        reversed = self.reversed

        conflicted = dict((function, port_pins) for function, port_pins in reversed.items() 
                          if not context.functions[function].repeatable and len(port_pins) > 1)
        
        if len(conflicted.items()):
            raise ConflictedPinsError(conflicted)

        mismatched = dict((alias, port_pin) for alias, port_pin in self.aliases.items()
                          if context.aliases[alias].function not in (None, self.pinmux.get(port_pin)))

        if len(mismatched):
            raise MismatchedAliasError(mismatched)

        if len(context.unavailable_aliases):
            raise UnavailableAliasError(context.unavailable_aliases)

        required_functions = set([f.name for f in context.functions.values() if not f.optional])
        required_aliases = set([a.name for a in context.aliases.values() if not a.optional])

        left = (required_functions - set(reversed.keys())) | (required_aliases - set(self.aliases.keys()))

        if len(left):
            raise UnassignedFunctionError(left)
        
        return True

    def override_by(self, other: "PinmuxData", context: "PinmuxContext") -> None:
        """Merge the given pinmux with current with priority to the given one."""

        for pin_port, function in other.pinmux.items():
            if function not in context.function_names:
                logger.warning(f"Rejected {function} since it is not in the context")
            else:
                if not context.functions[function].repeatable and function in self.pinmux.values():
                    for _port_pin in self.reverse_lookup(function):
                        self.pinmux.pop(_port_pin)

                self.pinmux[pin_port] = function

        for alias, port_pin in other.aliases.items():
            if alias not in context.alias_names:
                logger.warning(f"Rejected {alias} alias since it is not in the context")
            else:
                self.aliases[alias] = port_pin

        self.reconcile_aliases(context)

    def read(self, file: str | Path, context: "PinmuxContext") -> None:
        """Read the .pinmux file with a proper identifier in the file name."""

        file_name = Path(file).name
        file_pattern = re.compile(r"^((\w+)\.(board|soc))?\.pinmux$")
        file_match = file_pattern.match(file_name)

        if not file_match:
            logger.error(f"Cannot get metadata from file name {file_name}")
            return None

        prefix, id_name, id_type = file_match.groups()

        if prefix is not None:
            self.id = PinmuxIdentifier(PinmuxType[id_type.upper()], id_name.upper())

        with open(file) as f:
            for lineno, line in enumerate(f, 1):
                if not line.strip():
                    continue

                parsed = parse_line(line)

                if parsed is None:
                    logger.warning(f"Cannot read {file}:{lineno}")
                    continue

                port_pin, function, aliases = parsed

                if port_pin.port not in context.port_names:
                    logger.warning(f"Unknown port '{port_pin.port}' {file}:{lineno}")
                    continue

                if context.ports[port_pin.port].disabled:
                    logger.warning(f"Port '{port_pin.port}' is disabled {file}:{lineno}")
                    continue

                if function is not None and function not in context.function_names:
                    logger.info(f"Function '{function}' is not in context {file}:{lineno}")
                    function = None

                if function in self.pinmux.values() and not context.functions[function].repeatable:
                    logger.warning(f"Cannot repeat the '{function}' function {file}:{lineno}")
                    function = None

                if function is not None:
                    self.pinmux[port_pin] = function

                for alias in aliases:
                    if alias not in context.alias_names:
                        logger.info(f"Alias '{alias}' is not in context {file}:{lineno}")
                        continue

                    if alias in self.aliases:
                        logger.warning(f"Cannot repeat the '{alias}' alias {file}:{lineno}")
                        continue

                    if context.aliases[alias].function not in (None, function):
                        logger.warning(f"Alias '{alias}' requires the '{context.aliases[alias].function}' function {file}:{lineno}")
                        continue

                    self.aliases[alias] = port_pin

    def write(self, file: str | Path) -> None:
        """Write the .pinmux file."""

        port_pins = list(self.pinmux.keys())
        port_pins += sorted(set(self.aliases.values()) - set(port_pins))

        with open(file, "wt") as f:
            for port_pin in port_pins:
                aliases = self.aliases_of(port_pin)
                maybe_aliases = f"({','.join(aliases)})" if aliases else ""
                f.write(f"{port_pin}={self.pinmux.get(port_pin, '')}{maybe_aliases}\n")

    def write_header(self, file: str | Path, context: "PinmuxContext") -> None:
        """Write the C header file for UniSDK."""

        with open(file, "wt") as f:
            def write_pair(name: PinmuxFunctionName | PinmuxAliasName, port_pin: PortPinName, index: int | None = None):
                maybe_index = "" if index is None else f"_{index}"
                f.write(f"#define PINMUX_{name}{maybe_index} 1\n")
                f.write(f"#define PINMUX_{name}{maybe_index}_PORT TLK_GPIO_PORT_{port_pin.port}\n")
                f.write(f"#define PINMUX_{name}{maybe_index}_PIN TLK_GPIO_PIN_{port_pin.pin}\n")

            reversed = self.reversed
            for function, port_pins in reversed.items():
                if context.functions[function].repeatable:
                    for index, port_pin in enumerate(sorted(port_pins)):
                        write_pair(function, port_pin, index)
                    f.write(f"#define PINMUX_{function}_COUNT {len(port_pins)}\n")
                else:
                    port_pin = port_pins.pop()
                    write_pair(function, port_pin)

            for function in sorted(context.function_names - reversed.keys()):
                if context.functions[function].repeatable:
                    f.write(f"#define PINMUX_{function}_COUNT 0\n")

            for alias, port_pin in sorted(self.aliases.items()):
                # An alias named after its own function is already written as that function.
                if alias not in context.function_names:
                    write_pair(alias, port_pin)
