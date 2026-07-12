#----------------------------------------------------------------
# Generated CMake target import file for configuration "Release".
#----------------------------------------------------------------

# Commands may need to know the format version.
set(CMAKE_IMPORT_FILE_VERSION 1)

# Import target "eui::neo" for configuration "Release"
set_property(TARGET eui::neo APPEND PROPERTY IMPORTED_CONFIGURATIONS RELEASE)
set_target_properties(eui::neo PROPERTIES
  IMPORTED_LINK_INTERFACE_LANGUAGES_RELEASE "C;CXX"
  IMPORTED_LOCATION_RELEASE "${_IMPORT_PREFIX}/lib/eui_neo.lib"
  )

list(APPEND _cmake_import_check_targets eui::neo )
list(APPEND _cmake_import_check_files_for_eui::neo "${_IMPORT_PREFIX}/lib/eui_neo.lib" )

# Import target "eui::freetype" for configuration "Release"
set_property(TARGET eui::freetype APPEND PROPERTY IMPORTED_CONFIGURATIONS RELEASE)
set_target_properties(eui::freetype PROPERTIES
  IMPORTED_LINK_INTERFACE_LANGUAGES_RELEASE "C;RC"
  IMPORTED_LOCATION_RELEASE "${_IMPORT_PREFIX}/lib/freetype.lib"
  )

list(APPEND _cmake_import_check_targets eui::freetype )
list(APPEND _cmake_import_check_files_for_eui::freetype "${_IMPORT_PREFIX}/lib/freetype.lib" )

# Import target "eui::png_static" for configuration "Release"
set_property(TARGET eui::png_static APPEND PROPERTY IMPORTED_CONFIGURATIONS RELEASE)
set_target_properties(eui::png_static PROPERTIES
  IMPORTED_LINK_INTERFACE_LANGUAGES_RELEASE "C"
  IMPORTED_LOCATION_RELEASE "${_IMPORT_PREFIX}/lib/libpng16_static.lib"
  )

list(APPEND _cmake_import_check_targets eui::png_static )
list(APPEND _cmake_import_check_files_for_eui::png_static "${_IMPORT_PREFIX}/lib/libpng16_static.lib" )

# Import target "eui::eui_zlib" for configuration "Release"
set_property(TARGET eui::eui_zlib APPEND PROPERTY IMPORTED_CONFIGURATIONS RELEASE)
set_target_properties(eui::eui_zlib PROPERTIES
  IMPORTED_LINK_INTERFACE_LANGUAGES_RELEASE "C"
  IMPORTED_LOCATION_RELEASE "${_IMPORT_PREFIX}/lib/eui_zlib.lib"
  )

list(APPEND _cmake_import_check_targets eui::eui_zlib )
list(APPEND _cmake_import_check_files_for_eui::eui_zlib "${_IMPORT_PREFIX}/lib/eui_zlib.lib" )

# Import target "eui::harfbuzz" for configuration "Release"
set_property(TARGET eui::harfbuzz APPEND PROPERTY IMPORTED_CONFIGURATIONS RELEASE)
set_target_properties(eui::harfbuzz PROPERTIES
  IMPORTED_LINK_INTERFACE_LANGUAGES_RELEASE "CXX"
  IMPORTED_LOCATION_RELEASE "${_IMPORT_PREFIX}/lib/harfbuzz.lib"
  )

list(APPEND _cmake_import_check_targets eui::harfbuzz )
list(APPEND _cmake_import_check_files_for_eui::harfbuzz "${_IMPORT_PREFIX}/lib/harfbuzz.lib" )

# Import target "eui::eui_md4c" for configuration "Release"
set_property(TARGET eui::eui_md4c APPEND PROPERTY IMPORTED_CONFIGURATIONS RELEASE)
set_target_properties(eui::eui_md4c PROPERTIES
  IMPORTED_LINK_INTERFACE_LANGUAGES_RELEASE "C"
  IMPORTED_LOCATION_RELEASE "${_IMPORT_PREFIX}/lib/eui_md4c.lib"
  )

list(APPEND _cmake_import_check_targets eui::eui_md4c )
list(APPEND _cmake_import_check_files_for_eui::eui_md4c "${_IMPORT_PREFIX}/lib/eui_md4c.lib" )

# Import target "eui::glad" for configuration "Release"
set_property(TARGET eui::glad APPEND PROPERTY IMPORTED_CONFIGURATIONS RELEASE)
set_target_properties(eui::glad PROPERTIES
  IMPORTED_LINK_INTERFACE_LANGUAGES_RELEASE "C"
  IMPORTED_LOCATION_RELEASE "${_IMPORT_PREFIX}/lib/glad.lib"
  )

list(APPEND _cmake_import_check_targets eui::glad )
list(APPEND _cmake_import_check_files_for_eui::glad "${_IMPORT_PREFIX}/lib/glad.lib" )

# Import target "eui::glfw" for configuration "Release"
set_property(TARGET eui::glfw APPEND PROPERTY IMPORTED_CONFIGURATIONS RELEASE)
set_target_properties(eui::glfw PROPERTIES
  IMPORTED_LINK_INTERFACE_LANGUAGES_RELEASE "C"
  IMPORTED_LOCATION_RELEASE "${_IMPORT_PREFIX}/lib/glfw3.lib"
  )

list(APPEND _cmake_import_check_targets eui::glfw )
list(APPEND _cmake_import_check_files_for_eui::glfw "${_IMPORT_PREFIX}/lib/glfw3.lib" )

# Commands beyond this point should not need to know the version.
set(CMAKE_IMPORT_FILE_VERSION)
