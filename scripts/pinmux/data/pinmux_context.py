import logging
from pathlib import Path

from scripts.pinmux.data.path_manager import PathManager
from scripts.pinmux.data.pin_data import PinData
from scripts.pinmux.data.pinmux_data import PinmuxData
from scripts.pinmux.data.pinmux_function import PinmuxAlias, PinmuxFunction
from scripts.pinmux.data.pinmux_identifier import PinmuxIdentifier, PinmuxType
from scripts.pinmux.data.pinmux_name import PinmuxAliasName, PinmuxFunctionName, PortName, PortPinName
from scripts.pinmux.data.port_data import PortData
from scripts.readers.config_reader import ConfigReader
from scripts.readers.yaml_reader import YamlReader


from benedict.core import merge


from typing import Any, Generator


logger = logging.getLogger(__name__)


class PinmuxContext:
    """Represent the context in which the given PinmuxData can be interpreted."""

    id: PinmuxIdentifier
    ports: dict[PortName, PortData]
    functions: dict[PinmuxFunctionName, PinmuxFunction]
    aliases: dict[PinmuxAliasName, PinmuxAlias]
    unavailable_aliases: dict[PinmuxAliasName, PinmuxFunctionName]
    """Required aliases whose function is not enabled, so they cannot be assigned."""

    def __init__(self, path_manager: PathManager, chip_config: ConfigReader, build_config: ConfigReader) -> None:
        self.path_manager = path_manager
        self.chip_config = chip_config
        self.build_config = build_config
        self.id = PinmuxIdentifier()
        self.ports = {}
        self.functions = {}
        self.aliases = {}
        self.unavailable_aliases = {}

    @property
    def port_names(self) -> set[PortName]:
        return self.ports.keys()

    @property
    def function_names(self) -> set[PinmuxFunctionName]:
        return self.functions.keys()

    @property
    def alias_names(self) -> set[PinmuxAliasName]:
        return self.aliases.keys()

    @property
    def default_pinmux_data(self) -> "PinmuxData":
        """Calculate the default pinmux from the function's 'default' property."""

        data = PinmuxData()
        data.id = self.id

        for function_name, function_data in self.functions.items():
            if function_data.default is not None and function_data.default.is_valid(self):
                data.pinmux[function_data.default] = function_name

        for alias_name, alias in self.aliases.items():
            if alias.default is None or not alias.default.is_valid(self):
                continue

            function = data.pinmux.get(alias.default)

            if alias.function is not None and function is None:
                if alias.function not in alias.default.get(self).supported_functions:
                    logger.warning(f"Default pin {alias.default} of {alias_name} does not support {alias.function}")
                    continue

                if not self.functions[alias.function].repeatable and alias.function in data.pinmux.values():
                    logger.warning(f"Default pin {alias.default} of {alias_name} conflicts with {alias.function} default")
                    continue

                data.pinmux[alias.default] = function = alias.function

            if alias.function not in (None, function):
                logger.warning(f"Default pin {alias.default} of {alias_name} has the {function} function by default")
                continue

            data.aliases[alias_name] = alias.default

        data.reconcile_aliases(self)

        return data

    def alias_candidates(self, alias_name: PinmuxAliasName) -> list[PortPinName]:
        """List the pins which the given alias can be bound to."""

        function = self.aliases[alias_name].function

        return sorted([pin.full_name for port in self.ports.values() if not port.disabled
                       for pin in port.pins.values() if function is None or function in pin.supported_functions])


    @property
    def soc_pinmux_dir(self) -> Path:
        """packages/<core>/soc/<soc_series>/pinmux/ - the restructure that
        introduced packages/ moved this out from under soc/<soc_series>/
        directly, and made the package (CONFIG_TLK_CORE) a separate path
        segment since one package can host more than one soc_series."""

        return self.path_manager.root_dir / "packages" / self.id.core / "soc" / self.id.soc_series / "pinmux"

    @property
    def board_pinmux_dir(self) -> Path:
        """packages/<core>/boards/<board>/pinmux/."""
        
        if not self.id.has_board:
            return Path()
        
        return self.path_manager.root_dir / "packages" / self.id.core / "boards" / self.id.board / "pinmux"
    
    def read_ports(self) -> None:
        data_yaml_path = self.soc_pinmux_dir / "pinmux.yaml"
        data_yaml = YamlReader(data_yaml_path)
        ports = data_yaml.data.get("pinmux", {}).get("port", {})
        if not isinstance(ports, dict):
            logger.error(f"Cannot read port data in {data_yaml.path}")
            return

        data_yaml_override_path = self.soc_pinmux_dir / f"pinmux_{self.id.case.lower()}.yaml"
        data_yaml_override = YamlReader(data_yaml_override_path)
        ports_override = data_yaml_override.data.get("pinmux", {}).get("port", {})
        if isinstance(ports_override, dict) and ports_override:
            merge(ports, ports_override)

        def listify(v: Any)-> list[str]:
            if v is None:
                return []
            if isinstance(v, str):
                return [v]
            if isinstance(v, list):
                return [str(x) for x in v]
            return [str(v)]

        def get_functions_starting_with(parts: set[str]) -> Generator[PinmuxFunctionName, Any, None]:
            for part in parts:
                for function in self.function_names:
                    if function.startswith(part.upper()):
                        yield function

        for port_name, port_entry in ports.items():
            if not isinstance(port_name, str) or len(port_name) != 2 or port_name[0] != "p":
                logger.warning(f"Unknown port entry with key '{port_name}'")
                continue

            if port_entry == "delete":
                continue

            if not isinstance(port_entry, dict):
                logger.warning(f"Unknown port entry with key '{port_name}'")
                continue

            port = PortData(port_name[1].upper(), self)
            
            port.disabled = not self.build_config.configs.get(f"TLK_GPIO_PORT_{port.name}", False)

            port_ex = listify(port_entry.get("exclude"))
            # port_in = listify(port_entry.get("include")) # unsupported feature for now

            if "all" in port_ex:
                port_functions = set()
            else:
                port_functions = set(self.function_names) - set(get_functions_starting_with(port_ex))

            pins = port_entry.get("pins", {})

            if not isinstance(pins, dict):
                logger.warning(f"Cannot load pins in port '{port_name}'")
                continue

            for pin_name, pin_entry in pins.items():
                if not isinstance(pin_name, str) or len(pin_name) != 2 or pin_name[0] != "p":
                    logger.warning(f"Unknown pin entry with key '{pin_name}' in {port_name}")
                    continue

                if pin_entry == "delete":
                    continue

                pin_functions = set(port_functions)

                if pin_entry is not None:
                    if not isinstance(pin_entry, dict):
                        logger.warning(f"Unknown port entry with key '{port_name}'")
                        continue

                    pin_ex = listify(pin_entry.get("exclude"))
                    pin_in = listify(pin_entry.get("include"))

                    if "all" in pin_ex:
                        pin_functions.clear()
                    else:
                        pin_functions -= set(get_functions_starting_with(pin_ex))

                    if "all" in pin_in:
                        pin_functions = set(self.function_names)
                    else:
                        pin_functions |= set(get_functions_starting_with(pin_in))

                pin = PinData(port, pin_name[1].upper(), sorted(pin_functions))
                port.pins[pin.name] = pin

            if len(port.pins):
                self.ports[port_name[1].upper()] = port

    def read_functions(self) -> None:
        yaml_path = self.soc_pinmux_dir / "function.yaml"
        yaml = YamlReader(yaml_path).data

        if self.id.type == PinmuxType.BOARD:
            board_yaml_path = self.board_pinmux_dir / "function.yaml"
            board_yaml = YamlReader(board_yaml_path).data

            merge(yaml, board_yaml)

        nested_functions: dict[str, dict] = yaml.get("pinmux", {}).get("function", {})

        if not nested_functions:
            logger.error(f"Nothing to load for {self.id.name}")
            return

        for group, functions in nested_functions.items():
            for subname, function_data in functions.items():
                function = PinmuxFunction()
                function.name = f"{group}_{subname}".upper()
                function.reg_value = function_data.get("reg_value")
                function.depends_on = function_data.get("depends_on", "GPIO")

                if function_data.get("default") is not None:
                    function.default = PortPinName(function_data.get("default"))

                function.optional = function_data.get("optional", False)
                function.repeatable = function_data.get("repeatable", False)

                if not self.build_config.configs.get(function.depends_on, None):
                    logger.info(f"Skipping {function.name} function...")
                    continue

                self.functions[function.name] = function

        nested_aliases: dict[str, dict] = yaml.get("pinmux", {}).get("alias", {}) or {}

        for group, aliases in nested_aliases.items():
            for subname, alias_data in aliases.items():
                alias = PinmuxAlias()
                alias.name = PinmuxAliasName(f"{group}_{subname}".upper())
                alias.depends_on = alias_data.get("depends_on", "GPIO")

                if alias_data.get("function") is not None:
                    alias.function = PinmuxFunctionName(str(alias_data.get("function")).upper())

                if alias_data.get("default") is not None:
                    alias.default = PortPinName(alias_data.get("default"))

                alias.optional = alias_data.get("optional", False)

                if not self.build_config.configs.get(alias.depends_on, None):
                    logger.info(f"Skipping {alias.name} alias...")
                    continue

                # Only an alias of its own non-repeatable function may share the function name: it always
                # sits on that function's pin, so its macros are the function's ones.
                if alias.name in self.functions and (alias.function != alias.name or self.functions[alias.name].repeatable):
                    logger.error(f"Alias {alias.name} clashes with the function of the same name")
                    continue

                if alias.function is not None and alias.function not in self.functions:
                    if not alias.optional:
                        self.unavailable_aliases[alias.name] = alias.function
                    logger.warning(f"Skipping {alias.name} alias since {alias.function} function is not enabled...")
                    continue

                self.aliases[alias.name] = alias

    def read_id(self) -> None:
        """Read the identifier from the chip_config."""

        if self.chip_config.configs.get("TLK_BOARD_IS_SELECTED", False):
            self.id.board = self.chip_config.configs.get("TLK_BOARD")

        self.id.soc_series = self.chip_config.configs.get("TLK_SOC_SERIES", "")
        if not self.id.soc_series:
            logger.error("CONFIG_TLK_SOC_SERIES not found")
            return

        self.id.core = self.chip_config.configs.get("TLK_CORE", "")
        if not self.id.core:
            logger.error("CONFIG_TLK_CORE not found")
            return

        self.id.soc = self.chip_config.configs.get("TLK_SOC", "")
        if not self.id.soc:
            logger.error("CONFIG_TLK_SOC not found")
            return

        self.id.case = self.chip_config.configs.get("TLK_CASE", "")
        if not self.id.case:
            logger.error("CONFIG_TLK_CASE not found")
            return
    
    def apply_pinmux(self, pinmux: PinmuxData) -> None:
        """Syncronize the given pinmux with PinData's selected function property."""

        for port_pin, function in pinmux.pinmux.items():
            port_pin.get(self).selected_function = function

        self.apply_aliases(pinmux)

    def apply_aliases(self, pinmux: PinmuxData) -> None:
        """Syncronize the given pinmux aliases with PinData's aliases property."""

        for port in self.ports.values():
            for pin in port.pins.values():
                pin.aliases = tuple(pinmux.aliases_of(pin.full_name))

    def select_alias(self, alias_name: PinmuxAliasName, port_pin: PortPinName | None, pinmux: PinmuxData) -> None:
        """Bind the alias to the given pin (unbind if None), selecting the alias function on it if needed."""

        pinmux.aliases.pop(alias_name, None)

        if port_pin is not None:
            pin = port_pin.get(self)
            function = self.aliases[alias_name].function

            if function is not None and pin.selected_function != function:
                pin.select_function(function, pinmux)

            pinmux.aliases[alias_name] = port_pin

        pinmux.reconcile_aliases(self)
        self.apply_aliases(pinmux)