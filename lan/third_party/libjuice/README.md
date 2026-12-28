libjuice 1.7.6 by Paul-Louis Ageneau, unchanged, from https://github.com/paullouisageneau/libjuice (MPL-2.0, see LICENSE). It finds a way between two homes for `../../far.cpp`.
Build each `src/*.c` with `-DJUICE_STATIC -DUSE_NETTLE=0 -Iinclude/juice -Iinclude`, and link pthread, or ws2_32 and bcrypt on Windows.
