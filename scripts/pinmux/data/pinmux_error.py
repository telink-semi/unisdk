from scripts.pinmux.data.pinmux_name import PinmuxAliasName, PinmuxFunctionName, PortPinName


class PinmuxError(Exception):
    """Base class for all pinmux-related errors."""


class ConflictedPinsError(PinmuxError):
    def __init__(self, conflicts: dict[PinmuxFunctionName, set[PortPinName]]) -> None:
        self.conflicts = conflicts
        super().__init__(f"Conflicted pins detected: {self.stringified_conflicts}")
    
    @property
    def stringified_conflicts(self) -> str:
        return "; ".join([f"{function}: {', '.join(port_pins)}" for function, port_pins in self.conflicts.items()])


class UnassignedFunctionError(PinmuxError):
    def __init__(self, unassigned: set[PinmuxFunctionName]) -> None:
        self.unassigned = unassigned
        super().__init__(f"Unassigned mux detected: {self.stringified_functions}")
    
    @property
    def stringified_functions(self) -> str:
        return ", ".join(self.unassigned)


class UnavailableAliasError(PinmuxError):
    def __init__(self, unavailable: dict[PinmuxAliasName, PinmuxFunctionName]) -> None:
        self.unavailable = unavailable
        super().__init__(f"Required alias function is not enabled: {self.stringified_aliases}")

    @property
    def stringified_aliases(self) -> str:
        return "; ".join([f"{alias} needs {function}" for alias, function in self.unavailable.items()])


class MismatchedAliasError(PinmuxError):
    def __init__(self, mismatched: dict[PinmuxAliasName, PortPinName]) -> None:
        self.mismatched = mismatched
        super().__init__(f"Alias function mismatch detected: {self.stringified_aliases}")

    @property
    def stringified_aliases(self) -> str:
        return "; ".join([f"{alias}: {port_pin}" for alias, port_pin in self.mismatched.items()])
