# DLU changes to Lua 5.1.5

Source: the official lua-5.1.5.tar.gz from lua.org (sha256 2640fc56a795f29d28ef15e13c34a47e223960b0240e8cb0a82d9b0738695333).
Only `src/` is kept, without the stand-alone programs (`lua.c`, `luac.c`, `print.c`).

- Built as C++ (`thirdparty/lua/CMakeLists.txt`): errors are C++ exceptions, so destructors run when a Lua error
  unwinds through C++ code. Include `lua.h` directly; never wrap it in `extern "C"`.
- `luaconf.h`: `lua_Number` is `float`, as in the original game's script engine (`DLU_LUA_DOUBLE` switches back to
  `double` for debugging only). Numbers print with `%.14g`; strings convert with `strtof`.
- `luaconf.h`: `LUAI_MAXCCALLS` is 130 (nested C calls), as in the original game's engine.
- lua.org bug fix for 5.1.5: "When loading a file, Lua may call the reader function again after it returned end of
  input" (`lzio.h`, `lzio.c`).
