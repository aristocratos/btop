# Translating btop

btop uses GNU gettext on Linux. English strings are used when a translation is
missing. The current catalog covers the help screen, parts of the options screen, and
selected main-panel labels. Other interface text still needs to be marked and
translated.

To add a language, copy `btop.pot` to `<language>.po`, set the `Language` header,
and translate the `msgstr` entries. Use a language code such as `sv`, `de`, or
`fr`. CMake discovers all `locale/*.po` files and installs their compiled
catalogs. The Makefile does the same during `make install` when `msgfmt` is
available.

Regenerate the template after marking new interface strings with `N_("...")`
for static strings or `I18n::tr("...")` for strings translated at the call site:

```sh
xgettext --language=C++ --from-code=UTF-8 --keyword=N_ --keyword=tr \
  --output=locale/btop.pot src/btop_menu.cpp src/btop_draw.cpp
```

Keep internal identifiers, configuration keys, URLs, and formatting control
sequences out of translations. The options screen has fixed column widths, so
check translated strings in an 80-column terminal.

For a build without installation, compile the catalog and set its directory:

```sh
mkdir -p build/sv/LC_MESSAGES
msgfmt -o build/sv/LC_MESSAGES/btop.mo locale/sv.po
LC_ALL=sv_SE.UTF-8 BTOP_LOCALEDIR="$PWD/build" ./build/btop
```
