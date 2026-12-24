cmake_minimum_required(VERSION 3.15)

file(READ "../include/vrv/vrvdef.h" VRVDEF_H)

string(REGEX MATCH "#define VERSION_MAJOR ([0-9]+)" _ ${VRVDEF_H})
set(VRV_VERSION_MAJOR ${CMAKE_MATCH_1})

string(REGEX MATCH "#define VERSION_MINOR ([0-9]+)" _ ${VRVDEF_H})
set(VRV_VERSION_MINOR ${CMAKE_MATCH_1})

string(REGEX MATCH "#define VERSION_REVISION ([0-9]+)" _ ${VRVDEF_H})
set(VRV_VERSION_REVISION ${CMAKE_MATCH_1})

project(Verovio VERSION ${VRV_VERSION_MAJOR}.${VRV_VERSION_MINOR}.${VRV_VERSION_REVISION})

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

if (APPLE)
    set(CMAKE_MACOSX_RPATH ON)
endif (APPLE)

option(VRV_DYNAMIC_CAST         "Enable <dynamic_cast>"                        OFF)
option(NO_DARMS_SUPPORT         "Disable DARMS support"                        ON)
option(NO_PAE_SUPPORT           "Disable Plaine & Easie support"               OFF)
option(NO_ABC_SUPPORT           "Disable ABC support"                          OFF)
option(NO_GABC_SUPPORT          "Disable GABC support"                         OFF)
option(NO_MUSICXML_SUPPORT      "Disable MusicXML support"                     OFF)
option(NO_MXL_SUPPORT           "Disable compressed MusicXML support"          OFF)
option(NO_HUMDRUM_SUPPORT       "Disable Humdrum support"                      OFF)
option(MUSICXML_DEFAULT_HUMDRUM "Enable MusicXML to Humdrum by default"        OFF)
option(NO_EDIT_SUPPORT          "Disable editor code"                          OFF)
option(NO_RUNTIME               "Disable runtime clock support"                ON)
option(BUILD_AS_LIBRARY         "Build Verovio as library"                     OFF)
option(BUILD_SHARED_LIBS        "Build shared libraries"                        ON)
option(BUILD_CLI                "Also build the CLI with BUILD_AS_LIBRARY"     OFF)
option(BUILD_AS_ANDROID_LIBRARY "Build Verovio as library for Android"         OFF)
option(USE_SYSTEM_VEROVIO       "Build Python bindings against an installed Verovio via pkg-config" OFF)
option(USE_PAE_OLD_PARSER       "Use old PAE parser"                           OFF)

if (BUILD_AS_PYTHON)
    include(VerovioPython.cmake)
    if (USE_SYSTEM_VEROVIO)
        # Use only the installed headers and definitions, before adding any in-tree ones.
        find_package(PkgConfig REQUIRED)
        pkg_check_modules(Verovio REQUIRED IMPORTED_TARGET "verovio=${PROJECT_VERSION}")
        add_verovio_python_module(PkgConfig::Verovio)
        return()
    endif()
endif()

if (NO_HUMDRUM_SUPPORT AND MUSICXML_DEFAULT_HUMDRUM)
    message(FATAL_ERROR "Default MusicXML to Humdrum cannot be enabled by default without Humdrum support")
endif()

include(GNUInstallDirs)

# Sets the compile-time value for the RESOURCE_DIR macro in the source code.
add_compile_definitions(RESOURCE_DIR="${CMAKE_INSTALL_FULL_DATADIR}/verovio")

include_directories(
    ../include
    ../include/vrv
    ../libmei/dist
    ../libmei/addons
)

if(WIN32)
    include_directories(../include/win32)
endif()

# Keep the library and consumers of installed headers in sync, including the layout of vrv::Toolkit.
set(verovio_public_definitions "")
if(MSVC)
    add_compile_options(/bigobj)
    add_definitions(/W2)
    add_definitions(/wd4244)          # suppress warning of possible loss of precision
    list(APPEND verovio_public_definitions NO_PAE_SUPPORT) # Windows regex support differs.
    list(APPEND verovio_public_definitions USE_PAE_OLD_PARSER)
    add_definitions(/std:c++20)
else()
    # Keep independently compiled runtime-font code removable when a build does
    # not exercise every decoder or shaping entry point. This is particularly
    # important for the HarfBuzz amalgamation, which is otherwise one large
    # linker atom on native builds.
    add_compile_options(-ffunction-sections -fdata-sections)
    if(APPLE)
        add_link_options(-Wl,-dead_strip)
    else()
        add_link_options(-Wl,--gc-sections)
    endif()

    if(CMAKE_BUILD_TYPE MATCHES Debug)
        message(STATUS "Enabling debug information")
        add_definitions(-g)
        add_definitions(-DDEBUG)
    endif()

    add_definitions(-Wall -W -pedantic -Wno-unused-parameter)

    # extra warnings similar to Xcode compiling settings (most probably covered by -Wall):
    # https://github.com/llvm-mirror/clang/blob/master/include/clang/Basic/DiagnosticGroups.td
    # non-gcc: add_definitions(-Wblock-capture-autoreleasing)
    # non-gcc: add_definitions(-Wbool-conversion)
    # non-gcc: add_definitions(-Wconstant-conversion)
    add_definitions(-Wdeprecated-declarations)
    add_definitions(-Wempty-body)
    # non-gcc: add_definitions(-Wenum-conversion)
    # non-gcc: add_definitions(-Winfinite-recursion)
    # non-gcc (ObjC only): add_definitions(-Wint-conversion)
    add_definitions(-Winvalid-offsetof)
    # non-gcc: add_definitions(-Wmove)
    # non-gcc: add_definitions(-Wno-c++11-extensions)
    # non-gcc: add_definitions(-Wno-comma)
    add_definitions(-Wno-conversion)
    # non-gcc: add_definitions(-Wno-exit-time-destructors)
    add_definitions(-Wno-float-conversion)
    # non-gcc: add_definitions(-Wno-four-char-constants)
    add_definitions(-Wno-missing-braces)
    add_definitions(-Wno-missing-field-initializers)
    # non-gcc (ObjC only): add_definitions(-Wno-missing-prototypes)
    # non-gcc: add_definitions(-Wno-newline-eof)
    # non-gcc: add_definitions(-Wno-non-virtual-dtor)
    add_definitions(-Wno-overloaded-virtual)
    # non-gcc: add_definitions(-Wno-semicolon-before-method-body)
    add_definitions(-Wno-shadow)
    add_definitions(-Wno-sign-conversion)
    add_definitions(-Wno-trigraphs)
    add_definitions(-Wno-unknown-pragmas)
    add_definitions(-Wno-unused-label)
    # non-gcc: add_definitions(-Wnon-literal-null-conversion)
    # non-gcc: add_definitions(-Wobjc-literal-conversion)
    add_definitions(-Wparentheses)
    # non-gcc: add_definitions(-Wrange-loop-analysis)
    # non-gcc: add_definitions(-Wshorten-64-to-32)
    # non-gcc: (ObjC only: add_definitions(-Wstrict-prototypes)
    add_definitions(-Wswitch)
    add_definitions(-Wuninitialized)
    add_definitions(-Wunreachable-code)
    add_definitions(-Wunused-function)
    add_definitions(-Wunused-value)
    add_definitions(-Wunused-variable)
endif()

execute_process(
    COMMAND ../tools/get_git_commit.sh
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    OUTPUT_VARIABLE GIT_COMMIT
)

if(VRV_DYNAMIC_CAST)
    list(APPEND verovio_public_definitions VRV_DYNAMIC_CAST)
endif()

if(NO_DARMS_SUPPORT)
    list(APPEND verovio_public_definitions NO_DARMS_SUPPORT)
endif()

if(NO_PAE_SUPPORT)
    list(APPEND verovio_public_definitions NO_PAE_SUPPORT)
elseif(USE_PAE_OLD_PARSER)
    list(APPEND verovio_public_definitions USE_PAE_OLD_PARSER)
endif()

if(NO_ABC_SUPPORT)
    list(APPEND verovio_public_definitions NO_ABC_SUPPORT)
endif()

if(NO_GABC_SUPPORT)
    add_definitions(-DNO_GABC_SUPPORT)
endif()

if(NO_MUSICXML_SUPPORT)
    list(APPEND verovio_public_definitions NO_MUSICXML_SUPPORT)
endif()

if(NO_MXL_SUPPORT)
    add_definitions(-DNO_MXL_SUPPORT)
endif()

if(NO_HUMDRUM_SUPPORT)
    list(APPEND verovio_public_definitions NO_HUMDRUM_SUPPORT)
else()
    if (MUSICXML_DEFAULT_HUMDRUM)
        add_definitions(-DMUSICXML_DEFAULT_HUMDRUM)
    endif()
endif()

if(NO_EDIT_SUPPORT)
    list(APPEND verovio_public_definitions NO_EDIT_SUPPORT)
endif()

if(NO_RUNTIME)
    list(APPEND verovio_public_definitions NO_RUNTIME)
endif()

list(REMOVE_DUPLICATES verovio_public_definitions)
add_compile_definitions(${verovio_public_definitions})

option(USE_SYSTEM_HARFBUZZ "Use installed HarfBuzz" OFF)
option(USE_SYSTEM_HUMLIB "Use installed humlib" OFF)
option(USE_SYSTEM_JSON "Use installed nlohmann/json" OFF)
option(USE_SYSTEM_MIDIFILE "Use installed midifile" OFF)
option(USE_SYSTEM_MINIZ_CPP "Use installed miniz-cpp" OFF)
option(USE_SYSTEM_PUGIXML "Use installed pugixml" OFF)
option(USE_SYSTEM_TUNING_LIBRARY "Use installed tuning-library" OFF)
option(USE_SYSTEM_ZLIB "Use installed zlib for XML ID checksums" OFF)
option(USE_SYSTEM_WOFF2 "Use installed WOFF2 and its Brotli decoder" OFF)

if (NOT NO_HUMDRUM_SUPPORT)
    if (USE_SYSTEM_HUMLIB)
        find_package(PkgConfig REQUIRED)
        pkg_check_modules(Humlib REQUIRED IMPORTED_TARGET humlib)
        list(APPEND verovio_public_libs PkgConfig::Humlib)
        list(APPEND verovio_public_requires humlib)
        # Both libraries expose pugixml types in their headers.
        set(USE_SYSTEM_PUGIXML ON)
    else()
        include_directories(../include/hum)
        file(GLOB hum_SRC "../src/hum/*.cpp")
    endif()
endif()

if (USE_SYSTEM_HARFBUZZ)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(HarfBuzz REQUIRED IMPORTED_TARGET harfbuzz>=11.2)
    list(APPEND verovio_private_libs PkgConfig::HarfBuzz)
    list(APPEND verovio_private_requires harfbuzz)
else()
    include_directories(../external/harfbuzz/src)
    list(APPEND verovio_external_SRC ../external/harfbuzz/src/verovio-harfbuzz.cc)

    set_source_files_properties(../external/harfbuzz/src/verovio-harfbuzz.cc PROPERTIES
        COMPILE_DEFINITIONS "HB_LEAN;HB_MINI;HB_OPTIMIZE_SIZE_MORE;HB_CONFIG_OVERRIDE_H=\"verovio-hb-config.h\""
    )

    if(NOT MSVC)
        # -Oz is supported by Clang and GCC >= 12 only, fall back to -Os otherwise
        include(CheckCXXCompilerFlag)
        check_cxx_compiler_flag("-Oz" VRV_CXX_HAS_OZ)
        if(VRV_CXX_HAS_OZ)
            set(VRV_HARFBUZZ_OPT "-Oz;-Wno-format-pedantic")
        else()
            set(VRV_HARFBUZZ_OPT "-Os;-Wno-format-pedantic")
        endif()
        set_source_files_properties(../external/harfbuzz/src/verovio-harfbuzz.cc
            PROPERTIES COMPILE_OPTIONS "${VRV_HARFBUZZ_OPT}")
    endif()

    if(EMSCRIPTEN)
        # HarfBuzz promotes its own warnings from inside hb.hh, overriding command
        # line controls on newer Clang. Keep the exception local to HarfBuzz.
        set_property(SOURCE ../external/harfbuzz/src/verovio-harfbuzz.cc
            APPEND PROPERTY COMPILE_DEFINITIONS
            "HB_NO_PRAGMA_GCC_DIAGNOSTIC_ERROR;HB_NO_PRAGMA_GCC_DIAGNOSTIC_WARNING")
        set_property(SOURCE ../external/harfbuzz/src/verovio-harfbuzz.cc
            APPEND PROPERTY COMPILE_OPTIONS "-Wno-unused-template;-Wno-format-pedantic")
    endif()
endif()

if (USE_SYSTEM_WOFF2)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(WOFF2 REQUIRED IMPORTED_TARGET libwoff2dec)
    list(APPEND verovio_private_libs PkgConfig::WOFF2)
    list(APPEND verovio_private_requires libwoff2dec)
else()
    include_directories(../external/woff2/include ../external/woff2/src ../external/brotli/c/include)
    add_compile_definitions(BROTLI_STATIC)
    list(APPEND verovio_external_SRC ../external/woff2/src/verovio-woff2.cc ../external/brotli/c/verovio-brotli.c)

    if(NOT MSVC)
        set_source_files_properties(
            ../external/woff2/src/verovio-woff2.cc
            ../external/brotli/c/verovio-brotli.c
            PROPERTIES COMPILE_OPTIONS "-Os"
        )
    endif()
endif()

if (USE_SYSTEM_PUGIXML)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(PugiXML REQUIRED IMPORTED_TARGET pugixml)
    list(APPEND verovio_public_libs PkgConfig::PugiXML)
    list(APPEND verovio_public_requires pugixml)
else()
    include_directories(../external/pugixml/src)
    list(APPEND verovio_external_SRC ../external/pugixml/src/pugixml.cpp)
    file(GLOB pugixml_HEADERS "../external/pugixml/src/*.hpp")
    # Make pugixml use charconv from standard library to parse floats. Otherwise,
    # the default function used, strtod, may not work properly when the locale is
    # not "C", as the decimal separator may not be a dot (such as in French or
    # German locale).
    if(NOT APPLE)
        add_compile_definitions(PUGIXML_CHARCONV_FLOAT)
    endif()
endif()

if (USE_SYSTEM_JSON)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(JSON REQUIRED IMPORTED_TARGET nlohmann_json)
    list(APPEND verovio_public_libs PkgConfig::JSON)
    list(APPEND verovio_public_requires nlohmann_json)
    # Keep the existing include spelling in Verovio's public headers.
    set(json_HEADER "${CMAKE_CURRENT_BINARY_DIR}/json.hpp")
    file(GENERATE OUTPUT "${json_HEADER}" CONTENT "#include <nlohmann/json.hpp>\n")
    include_directories("${CMAKE_CURRENT_BINARY_DIR}")
else()
    set(json_HEADER "${CMAKE_CURRENT_SOURCE_DIR}/../external/json/json.hpp")
    include_directories(../external/json)
endif()

if (USE_SYSTEM_MIDIFILE)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(MidiFile REQUIRED IMPORTED_TARGET midifile)
    list(APPEND verovio_public_libs PkgConfig::MidiFile)
    list(APPEND verovio_public_requires midifile)
else()
    include_directories(../external/midifile/include)
    file(GLOB MidiFile_HEADERS "../external/midifile/include/*.h")
    file(GLOB midi_SRC "../external/midifile/src/*.cpp")
endif()

if (USE_SYSTEM_TUNING_LIBRARY)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(Tuning REQUIRED IMPORTED_TARGET tuning-library)
    list(APPEND verovio_public_libs PkgConfig::Tuning)
    list(APPEND verovio_public_requires tuning-library)
else()
    include_directories(../external/tuning-library/include)
    file(GLOB Tuning_HEADERS "../external/tuning-library/include/*.h")
endif()

if (USE_SYSTEM_MINIZ_CPP)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(MinizCpp REQUIRED IMPORTED_TARGET miniz-cpp)
    list(APPEND verovio_private_libs PkgConfig::MinizCpp)
    list(APPEND verovio_private_requires miniz-cpp)
else()
    include_directories(../external/miniz-cpp)
    file(GLOB MinizCpp_HEADERS "../external/miniz-cpp/*.hpp")
endif()

file(GLOB verovio_SRC "../src/*.cpp")
file(GLOB libmei_dist_SRC "../libmei/dist/*.cpp")
file(GLOB libmei_addons_SRC "../libmei/addons/*.cpp")

if (USE_SYSTEM_ZLIB)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(Zlib REQUIRED IMPORTED_TARGET zlib>=1.2.9)
    list(APPEND verovio_private_libs PkgConfig::Zlib)
    list(APPEND verovio_private_requires zlib)
    add_compile_definitions(VRV_USE_ZLIB_CRC32)
else()
    include_directories(../external/crc)
    file(GLOB crc_SRC "../external/crc/*.cpp")
    file(GLOB crc_HEADERS "../external/crc/*.h")
endif()

set(external_HEADERS
    ${crc_HEADERS}
    ${MinizCpp_HEADERS}
    ${Tuning_HEADERS}
    ${MidiFile_HEADERS}
    ${pugixml_HEADERS}
    ${json_HEADER}
)

# Add header files to custom target, otherwise they are not shown in some IDEs (e.g. QtCreator)
file(GLOB_RECURSE LibFiles "../include/*.h")
add_custom_target(headers SOURCES ${LibFiles} ${external_HEADERS})

set(all_SRC
    ${verovio_SRC}
    ${libmei_dist_SRC}
    ${libmei_addons_SRC}
    ${hum_SRC}
    ${verovio_external_SRC}
    ${crc_SRC}
    ${midi_SRC}
)

##################
# Native library #
##################

if (BUILD_AS_LIBRARY OR BUILD_AS_ANDROID_LIBRARY)
    if (BUILD_AS_ANDROID_LIBRARY)
        add_library(verovio SHARED ../tools/c_wrapper.cpp ${all_SRC})
    else()
        add_library(verovio ../tools/c_wrapper.cpp ${all_SRC})
        if (BUILD_CLI)
            add_executable(verovio-cli ../tools/main.cpp)
            target_link_libraries(verovio-cli PRIVATE verovio)
            set_target_properties(verovio-cli PROPERTIES OUTPUT_NAME verovio)
            install(TARGETS verovio-cli RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
        endif()
    endif()
    if (WIN32 AND BUILD_SHARED_LIBS)
        set_target_properties(verovio PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)
    endif()
    if (BUILD_SHARED_LIBS AND NOT BUILD_AS_ANDROID_LIBRARY)
        # Do not assume ABI compatibility between different releases.
        set_target_properties(verovio PROPERTIES VERSION ${PROJECT_VERSION})
    endif()
    # list all headers to be copied for all installation
    file(GLOB_RECURSE all_HEADERS "../include/*/*.h*" "../libmei/*/*.h*" "../tools/c_wrapper.h")
    if (USE_SYSTEM_HUMLIB AND NOT NO_HUMDRUM_SUPPORT)
        list(FILTER all_HEADERS EXCLUDE REGEX "/include/hum/")
    endif()
    list(APPEND all_HEADERS ${external_HEADERS})

    set(VEROVIO_PC_DEFINES "")
    foreach(flag IN LISTS verovio_public_definitions)
        string(APPEND VEROVIO_PC_DEFINES " -D${flag}")
    endforeach()
    list(JOIN verovio_public_requires " " VEROVIO_PC_REQUIRES)
    # Only static consumers need to resolve the engine's private libraries.
    if (NOT BUILD_SHARED_LIBS)
        list(JOIN verovio_private_requires " " VEROVIO_PC_REQUIRES_PRIVATE)
    endif()
    configure_file(verovio.pc.in verovio.pc @ONLY)

###########
# WASM BC #
###########

elseif (BUILD_AS_WASM)
    if (EMSCRIPTEN_VERSION VERSION_LESS "3.1.27")
        message(FATAL_ERROR "You need em++ 3.1.27 or greater")
    endif()
    message(STATUS "***** Building Verovio as WASM BC *****")
    add_library(verovio STATIC ../tools/c_wrapper.cpp ${all_SRC})

#################
# Python module #
#################

elseif (BUILD_AS_PYTHON)
    add_library(verovio STATIC ${all_SRC})
    add_verovio_python_module(verovio)

#####################
# Command-line tool #
#####################

else()
    message(STATUS "***** Building Verovio as command-line tool *****")
    add_executable(verovio ../tools/main.cpp ${all_SRC})

endif()

if (verovio_public_libs)
    target_link_libraries(verovio PUBLIC ${verovio_public_libs})
endif()
if (verovio_private_libs)
    target_link_libraries(verovio PRIVATE ${verovio_private_libs})
endif()

if (BUILD_AS_ANDROID_LIBRARY)
    find_library(log-lib log)
    # Setting for the linker to align segments at 16 KB (0x4000)
    set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} -Wl,-z,max-page-size=0x4000")
    target_link_libraries(verovio PRIVATE ${log-lib})
endif()

if (BUILD_AS_PYTHON)
    install(
        DIRECTORY ../data/
        DESTINATION verovio/data
        FILES_MATCHING PATTERN "*.xml" PATTERN "*.svg" PATTERN "*.css" PATTERN "*.json"
            PATTERN "*.otf" PATTERN "*.ttf" PATTERN "*.woff2" PATTERN "*.txt" PATTERN "*.pb" PATTERN "*.md"
    )
else()
    install(TARGETS verovio
            # for executables and dll on Win
            RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
            # shared libraries
            LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
            # for static libraries
            ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
            # public headers
            INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    )
    install(
        DIRECTORY ../data/
        DESTINATION ${CMAKE_INSTALL_DATADIR}/verovio
        FILES_MATCHING PATTERN "*.xml" PATTERN "*.svg" PATTERN "*.css" PATTERN "*.json"
            PATTERN "*.otf" PATTERN "*.ttf" PATTERN "*.woff2" PATTERN "*.txt" PATTERN "*.pb" PATTERN "*.md"
    )
endif()

if (BUILD_AS_LIBRARY)
    install(FILES ${all_HEADERS} DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/verovio)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/verovio.pc DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig)
endif()
