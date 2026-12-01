from scripts.pinmux.data.pinmux_name import PinmuxAliasName, PinmuxFunctionName, PortPinName


class PinmuxFunction:
    """Describe the pinmux function."""

    name: PinmuxFunctionName
    reg_value: int | None = None
    depends_on: str
    default: PortPinName | None = None
    optional: bool = False
    repeatable: bool = False

class PinmuxAlias:
    """
    Describe the pinmux alias - a label for the pin wired to something on
    the board (LED, key, connector), bound to at most one pin. A pin carries
    a single function but may carry several aliases, as long as every alias
    that requires a function requires the pin's one.
    """

    name: PinmuxAliasName
    function: PinmuxFunctionName | None = None
    depends_on: str
    default: PortPinName | None = None
    optional: bool = False
