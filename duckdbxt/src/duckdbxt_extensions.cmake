# duckdbxt_extensions.cmake - the DuckDB extensions compiled into duckdbxt,
# read by DuckDB's own build (CMakeLists.txt passes it as
# DUCKDB_EXTENSION_CONFIGS). DuckDB adds its core functions and Parquet to
# every build itself (extension/extension_config.cmake), so the one line here
# is JSON. Each is linked in statically; nothing is loaded from disk or the
# network at run time (CMakeLists.txt: DISABLE_EXTENSION_LOAD).
#
# An extension added here is a decision with three more places to change:
# the link list in CMakeLists.txt (_ddx_libs), THIRD-PARTY-LICENSES.md (its
# third-party code), and docs/getting-started.md's list of what is in.
duckdb_extension_load(json)
