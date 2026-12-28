# Convierte un archivo en un arreglo de C++: el plugin lleva dentro sus imágenes y sus letras y no depende de archivos sueltos.
#   cmake -DIN=bg_a.jpg -DOUT=bg_a.cpp -DNAME=bg_a -P embed.cmake
file(READ "${IN}" hex HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${hex}")
string(REGEX REPLACE "((0x[0-9a-f][0-9a-f],){32})" "\\1\n" bytes "${bytes}")
file(SIZE "${IN}" size)
file(WRITE "${OUT}" "#include <cstddef>\nnamespace vox::assets {\nextern const unsigned char ${NAME}[];\nextern const std::size_t ${NAME}_size;\nconst unsigned char ${NAME}[] = {\n${bytes}\n};\nconst std::size_t ${NAME}_size = ${size};\n}\n")
