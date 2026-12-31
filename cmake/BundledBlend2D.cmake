# BundledBlend2D.cmake | cmake/BundledBlend2D.cmake | rev 1.10.0
# Scope upstream options to the rasterizer. It builds AsmJit directly into
# its static library on supported CPUs unless BLEND2D_NO_JIT is enabled.
function(pdf4qt_add_blend2d)
    set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
    set(CMAKE_AUTOMOC OFF)
    set(CMAKE_AUTOUIC OFF)
    set(CMAKE_AUTORCC OFF)
    set(BLEND2D_STATIC ON)
    set(BLEND2D_TEST OFF)
    set(BLEND2D_DEMOS OFF)
    set(BLEND2D_NO_INSTALL ON)
    set(BLEND2D_NO_NATVIS ON)
    set(BLEND2D_EXTERNAL_ASMJIT OFF)
    set(ASMJIT_DIR "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../third_party/asmjit")
    set(ASMJIT_EMBED ON)
    set(ASMJIT_TEST OFF)
    set(ASMJIT_NO_NATVIS ON)
    add_subdirectory(third_party/blend2d EXCLUDE_FROM_ALL)
    set_property(DIRECTORY third_party/blend2d PROPERTY QT_EXCLUDE_FROM_TRANSLATION ON)
    set_target_properties(blend2d PROPERTIES POSITION_INDEPENDENT_CODE ON)

    # Upstream appends -O2 after the toolchain flags. Honor the optimization
    # level selected by Makefile.msys2, including a user override of OPTFLAGS.
    if(MINGW)
        separate_arguments(release_flags NATIVE_COMMAND "${CMAKE_CXX_FLAGS_RELEASE}")
        list(FILTER release_flags INCLUDE REGEX "^-O([0-3sgz]|fast)$")
        target_compile_options(blend2d PRIVATE "$<$<CONFIG:Release>:${release_flags}>")
    endif()
endfunction()

pdf4qt_add_blend2d()
