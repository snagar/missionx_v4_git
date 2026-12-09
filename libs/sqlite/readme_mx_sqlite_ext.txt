Mission-X plugin
================
The plugin is using the "extension-functions.h" file since we embedd it into the plugin.
The file itself is self contain, it does not share code with the plugin.

Command Line:
=============
# Linux
gcc -O2 -fPIC -shared mx_sqlite_ext.c -o mx_sqlite_ext.so -lm
# macOS
clang -O2 -fPIC -dynamiclib mx_sqlite_ext.c -o mx_sqlite_ext.dylib
# Windows (Developer Command Prompt, 64-bit like SQLiteStudio)
cl /O2 /LD mx_sqlite_ext.c /Fe:mx_sqlite_ext.dll


CMAKE file
==========
add_library(mx_sqlite_ext MODULE libs/sqlite/sqlite/mx_sqlite_ext.c)
set_target_properties(mx_sqlite_ext PROPERTIES PREFIX "")
if (UNIX)
  target_link_libraries(mx_sqlite_ext PRIVATE m)
endif()

