# Bridges

`GenericContainer` converts to and from several formats and languages. Each
bridge is optional and is enabled at configure time (`GENERIC_CONTAINER_ENABLE_JSON`,
`..._YAML`, `..._TOML`, `..._LUA`, see the
[installation guide](doxygen/html/_install)).

::::{grid} 1 2 2 3
:gutter: 3

:::{grid-item-card} JSON
:link: doxygen/html/group___j_s_o_n
:link-type: doc

Read and write JSON text; `nlohmann::json` conversion.
:::

:::{grid-item-card} YAML
:link: doxygen/html/group___y_a_m_l
:link-type: doc

Read and write YAML through fkYAML.
:::

:::{grid-item-card} TOML
:link: doxygen/html/group___t_o_m_l
:link-type: doc

Read and write TOML through toml++.
:::

:::{grid-item-card} Lua
:link: doxygen/html/_lua
:link-type: doc

Embedded interpreter, Lua tables to containers and back
([API](doxygen/html/group___l_u_a)).
:::

:::{grid-item-card} MATLAB
:link: doxygen/html/_matlab
:link-type: doc

Conversion between `mxArray` and `GenericContainer` in MEX files.
:::

:::{grid-item-card} C, FFI and Ruby
:link: doxygen/html/_c_interface
:link-type: doc

A stable C ABI, an FFI layer and the Ruby binding
([API](doxygen/html/group___g_c)).
:::

::::
