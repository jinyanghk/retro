file(READ "${INPUT_SPV}" HEX_CONTENT HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])([0-9a-f][0-9a-f])([0-9a-f][0-9a-f])([0-9a-f][0-9a-f])"
       "0x\\4\\3\\2\\1," WORDS "${HEX_CONTENT}")

file(WRITE "${OUTPUT_HEADER}"
"#pragma once\n"
"#include <cstdint>\n"
"#include <cstddef>\n\n"
"static const uint32_t ${VAR_NAME}[] = {\n"
"    ${WORDS}\n"
"};\n"
"static constexpr size_t ${VAR_NAME}_size = sizeof(${VAR_NAME});\n"
)
