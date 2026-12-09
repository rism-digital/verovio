# Vendored nlohmann/json

- Upstream: <https://github.com/nlohmann/json>
- Version: `3.12.0` (`55f93686c01528224f448c19128836e7df245f72`)
- License: MIT, see `LICENSE.MIT`

This checkout holds the unmodified upstream amalgamated header as `json.hpp`.
Verovio uses `nlohmann::json` directly for JSON parsing, values, and
serialization. Inputs must use standard
JSON syntax, including double-quoted keys and strings and no trailing commas.
