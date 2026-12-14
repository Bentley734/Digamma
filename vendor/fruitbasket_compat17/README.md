# FruitBasket Compat17 Live app SDK

The headers and layout compiler come from the `FruitBasket-compat17-upstream-live` source snapshot. The snapshot credits Nick’s Works ([hadobedo](https://github.com/hadobedo)) for [FruitBasket](https://github.com/hadobedo/FruitBasket) and [Bentley734](https://github.com/Bentley734) for the compatibility changes. It identifies the application protocol as revision 3 and the SDK version as 0.1 in `sdk/runtime/proto.h`.

The bundled client adds a matching heartbeat for ten pictures and, under `FB_DIGAMMA_HD`, sends all nine skin tiles as one generation. The compat17 HD host accepts these groups alongside the original one-picture and five-picture layouts. The other SDK files are unchanged.

The [GNU GPL version 3](LICENSE) covers this subset. It contains the application client, its four SDK headers and the Python modules needed to compile Digamma’s layout. Digamma supplies the artwork and generates `app_gen.h`, `screen.h` and `pictures.h` during the build.

The layout compiler needs Python, Pillow and NumPy. Point `FRUITBASKET` at this directory for the Compat17 layout and leave `GTA6_UI_DIR` unset. The optional SDK audit, About page, host runtime, installer and game files are outside this subset.
