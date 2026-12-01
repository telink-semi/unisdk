from .pin_widget import PinWidget

from textual.app import ComposeResult
from textual.screen import ModalScreen
from textual.widgets import OptionList
from textual.widgets.option_list import Option

from rich.text import Text


ALIAS_PREFIX = "alias:"
"""Prefix of the alias option ids, since an alias may be named after its function."""


class FunctionSelectScreen(ModalScreen[str]):
    """Popup for selecting a pin function and toggling the pin aliases."""

    def __init__(self, pin_widget: PinWidget) -> None:
        super().__init__()
        self.pin_widget = pin_widget

    def compose(self) -> ComposeResult:
        sorted_functions = sorted(self.pin_widget.pin.supported_functions)
        options = [Option(f, id=f) for f in sorted_functions]
        options.insert(0, Option("NONE", id=None))

        pin = self.pin_widget.pin
        aliases = sorted((alias for alias in self.app.manager.context.aliases.values()
                          if alias.function is None or alias.function in pin.supported_functions),
                         key=lambda alias: alias.name)

        if aliases:
            options.append(None)

        for alias in aliases:
            # Text, so that "[x]" is not parsed as markup; selecting an alias of another function selects it too.
            prompt = Text(f"[{'x' if alias.name in pin.aliases else ' '}] {alias.name}")
            if alias.function is not None:
                prompt.append(f" ({alias.function})", style="dim")
            options.append(Option(prompt, id=f"{ALIAS_PREFIX}{alias.name}"))

        option_list = OptionList(*options)
        option_list.border_title = f"Select function or toggle alias for {pin.full_name}"

        if self.pin_widget.pin.selected_function in sorted_functions:
            option_list.highlighted = sorted_functions.index(self.pin_widget.pin.selected_function) + 1

        yield option_list

    def on_option_list_option_selected(self, event: OptionList.OptionSelected) -> None:
        option_id = event.option.id
        pin = self.pin_widget.pin

        if option_id is not None and option_id.startswith(ALIAS_PREFIX):
            alias = option_id.removeprefix(ALIAS_PREFIX)
            port_pin = None if alias in pin.aliases else pin.full_name
            self.app.manager.context.select_alias(alias, port_pin, self.app.manager.current_pinmux)
        else:
            pin.select_function(option_id, self.app.manager.current_pinmux)

        self.dismiss(option_id)

    def on_mount(self) -> None:
        self.query_one(OptionList).focus()
