# Réglages propres à la 3DS, appliqués au code de SuperTux (voir build.sh).
# devkitARM définit int32_t comme « long », SuperTux suppose « int » (32 bits
# dans les deux cas). Et _GNU_SOURCE expose M_PI, fd_set, etc.
add_compile_options(
  "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-U__INT32_TYPE__ -D__INT32_TYPE__=int>"
  "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-U__UINT32_TYPE__ \"-D__UINT32_TYPE__=unsigned int\">"
  "$<$<COMPILE_LANGUAGE:CXX>:-D_GNU_SOURCE>")
