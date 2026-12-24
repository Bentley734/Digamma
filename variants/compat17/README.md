# Legacy compat17 layout experiment

These files preserve an unfinished alternative to the current FruitBasket layout. For current PS5 builds use the [main build instructions](../../README.md#source-and-verification).

To inspect this experiment, start from a separate [v0.4.17 checkout](https://github.com/Bentley734/Digamma/tree/v0.4.17). Copy `compat_layout.py`, `theme_art.py`, `PS5.md` and `tests/compat_layout_test.py` to their corresponding paths there. Links in the historical PS5 guide assume that checkout.

The snapshot imports `compat_icon_picker` from `ps5_menu.py`. That helper is missing from both the saved work and the v0.4.17 tree. As a result, `python tests/compat_layout_test.py` fails during layout startup. The main build is independent of these experimental files.
