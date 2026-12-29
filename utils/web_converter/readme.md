# Web converter

`webConverter.py` minifies and gzips the sources in `web_interface/` into
`esp8266_deauther/data/web/` and regenerates `esp8266_deauther/webfiles.h` (the PROGMEM
arrays and `copyWebFiles()` used when `WEB_USE_SPIFFS` is enabled).

```sh
# from the repository root
python3 utils/web_converter/webConverter.py
python3 utils/web_converter/webConverter.py --check   # verify without writing (CI)
```

**Notes**

- Python 3 standard library only; no third-party packages or network access are needed.
  The vendored `css_html_js_minify` HTML/CSS minifiers are used, and its optional
  `anglerfish` import is stubbed out automatically.
- Files are gzipped deterministically (`mtime=0`, maximum compression), so rebuilding
  without source changes produces byte-identical assets.
- All `.lang` files are validated as JSON before being embedded; an invalid language
  file aborts the build. All web source files are listed explicitly in `webConverter.py`
  (HTML/JS) or discovered in sorted order (CSS, extra `.lang`).
- New entries are wired into `esp8266_deauther/wifi.cpp` routes (`/ids.html`, `/js/ids.js`
  are already registered).
- `.json` state files in `web_interface/` are not copied; the firmware writes state files
  at runtime.
- `.gitignore` does not hide `data/web`; commit the regenerated assets and `webfiles.h`
  together with the source changes.

The original converter was based on work by [@xdavidhu](http://github.com/xdavidhu/).