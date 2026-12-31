# CMakeLists.txt | third_party/image-filter/CMakeLists.txt | rev 1.10.0
set_property(DIRECTORY PROPERTY QT_EXCLUDE_FROM_TRANSLATION ON)

add_library(Pdf4QtImageFilter STATIC
    boxfilter/boxfilter.cpp
    guided/fast_guided_filter.cpp
    grid/fast_bilateral_filter.cpp
    lattice/permutohedral_bilateral_filter.cpp
    propagated/propagated_filter.cpp
    sharpen/contrast_adaptive.cpp
    sharpen/domain_transform.cpp
)
target_include_directories(Pdf4QtImageFilter PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(Pdf4QtImageFilter PRIVATE cxx_std_11)
if(NOT PDF4QT_ENABLE_SIMD)
    target_compile_definitions(Pdf4QtImageFilter PRIVATE IMAGE_FILTER_DISABLE_SIMD)
endif()
set_target_properties(Pdf4QtImageFilter PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
    UNITY_BUILD OFF
    AUTOMOC OFF
    AUTOUIC OFF
    AUTORCC OFF
)

configure_file(THIRD_PARTY_NOTICES.md
    "${CMAKE_BINARY_DIR}/${PDF4QT_INSTALL_LICENSES_DIR}/image-filter-NOTICES.md" COPYONLY)
install(FILES THIRD_PARTY_NOTICES.md DESTINATION "${PDF4QT_INSTALL_LICENSES_DIR}"
    RENAME image-filter-NOTICES.md)
