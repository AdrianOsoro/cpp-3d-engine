stb_image 2.34 by Sean Barrett and others, public domain or MIT License (`LICENSE`): reads PNG and JPEG. Unchanged from
<https://github.com/nothings/stb>, commit 1da9ade1e66195252114f5da497f244704a6c58d.
`convert.cmake` compares `stb_image.h` with its checksum. Its authors say that it is not made for files from attackers, so only the converter
may include it (`tests/layers.cmake` sees to that), and `picture.cpp` allows it two formats, a largest size and a largest piece of memory.
