# CMakeLists.txt | third_party/toml-c/CMakeLists.txt | rev 1.10.0
# toml-c, upstream revision 6a38d404184a3b399d61821dbfff229579d59a00.
add_library(Pdf4QtToml STATIC toml.c toml.h)
target_include_directories(Pdf4QtToml PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(Pdf4QtToml PRIVATE c_std_17)
set_target_properties(Pdf4QtToml PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
set_property(DIRECTORY PROPERTY QT_EXCLUDE_FROM_TRANSLATION ON)
configure_file(LICENSE "${CMAKE_BINARY_DIR}/${PDF4QT_INSTALL_LICENSES_DIR}/toml-c-LICENSE.txt" COPYONLY)
install(FILES LICENSE DESTINATION "${PDF4QT_INSTALL_LICENSES_DIR}" RENAME toml-c-LICENSE.txt)
