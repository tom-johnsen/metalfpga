# Writes OUT, a C++ file with the text of every file in FILES (separated by |),
# so that the programs run anywhere and always with the headers they were built
# with.
string(REPLACE "|" ";" FILES "${FILES}")
set(text "// Made by cmake/EmbedHeaders.cmake.\n#include \"runtime/embedded_headers.hh\"\n\nnamespace gpga {\n\nconst EmbeddedHeader kEmbeddedHeaders[] = {\n")
file(WRITE "${OUT}.new" "${text}")
foreach(path IN LISTS FILES)
  get_filename_component(name "${path}" NAME)
  file(READ "${path}" content)
  file(APPEND "${OUT}.new" "{\"${name}\", R\"gpga_text(")
  file(APPEND "${OUT}.new" "${content}")
  file(APPEND "${OUT}.new" ")gpga_text\"},\n")
endforeach()
file(APPEND "${OUT}.new" "{nullptr, nullptr}};\n\n}  // namespace gpga\n")
file(RENAME "${OUT}.new" "${OUT}")
