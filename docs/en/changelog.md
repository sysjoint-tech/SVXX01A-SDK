# Changelog

> [中文版](../变更日志.md)

This file records changes in each release of the SV4401A/SV6301A SDK. For version numbers, ABI, and compatibility conventions, see [Versioning and Compatibility](versioning-and-compatibility.md).

Later releases append sections to this file by version number. Compatibility between old ELFs and new firmware is maintained wherever possible.



## 0.8.0-sdk-0.1.0

Initial release; there are no earlier versions.

- Public interfaces are provided in four categories: operating system, LVGL, sweep settings, and measurement data acquisition, together with public headers and 6 runnable examples.
- Building, debugging, and address queries all use the cross-platform script `tools/sdk.py` (subcommands `build` / `examples` / `debug` / `query`), common to Windows and Linux.
- Offline address query: converts addresses in exception reports back to source file line numbers; the tool can only perform offline location and cannot single-step or set breakpoints.
- The [export list](../exported_symbols.txt) lists 1089 dynamic symbols provided by both SV4401A and SV6301A.



