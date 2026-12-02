cmake_minimum_required(VERSION 3.21)

project(PySmartIndent VERSION 0.1.0 LANGUAGES CXX)

add_library(PySmartIndent SHARED src/PySmartIndent.cpp src/PySmartIndent.def src/PySmartIndent.rc)
target_compile_features(PySmartIndent PRIVATE cxx_std_17)
target_compile_definitions(PySmartIndent PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN)
target_link_libraries(PySmartIndent PRIVATE user32)

if(MSVC)
    target_compile_options(PySmartIndent PRIVATE /W4 /permissive- /utf-8)
else()
    # For MinGW/GCC (MSYS2): Link statically to avoid missing DLL errors
    # -static links against static versions of libraries
    target_link_options(PySmartIndent PRIVATE -static -static-libgcc -static-libstdc++ -Wl,--subsystem,windows)
endif()

set_target_properties(PySmartIndent PROPERTIES
    OUTPUT_NAME "PySmartIndent"
    PREFIX ""
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/package/PySmartIndent"
)
