function(add_verovio_python_module verovio_target)
    message(STATUS "***** Building Verovio as Python module *****")

    # clear out policies
    cmake_policy(SET CMP0078 NEW)
    cmake_policy(SET CMP0086 NEW)

    find_package(SWIG REQUIRED)
    include(${SWIG_USE_FILE})
    set(CMAKE_SWIG_FLAGS "")
    set(verovio_python_sabi_version "3.10")
    find_package(Python COMPONENTS Interpreter Development.Module Development.SABIModule REQUIRED)

    if(${SWIG_VERSION} VERSION_GREATER_EQUAL "4.1.0")
        list(APPEND CMAKE_SWIG_FLAGS "-doxygen")
    else()
        list(APPEND CMAKE_SWIG_FLAGS "-py3;-DPY3")
    endif()

    set_source_files_properties(../bindings/python/verovio.i PROPERTIES CPLUSPLUS ON)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/verovio")
    set(CMAKE_SWIG_OUTDIR "${CMAKE_CURRENT_BINARY_DIR}/verovio")

    message(STATUS "***** Building for Python ${Python_VERSION} *****")
    string(REPLACE "." ";" verovio_python_sabi_version_list "${verovio_python_sabi_version}")
    list(GET verovio_python_sabi_version_list 0 verovio_python_sabi_major)
    list(GET verovio_python_sabi_version_list 1 verovio_python_sabi_minor)
    math(EXPR verovio_python_limited_api_hex
         "(${verovio_python_sabi_major} << 24) + (${verovio_python_sabi_minor} << 16)"
         OUTPUT_FORMAT HEXADECIMAL)
    if(DEFINED Python_SOSABI AND NOT "${Python_SOSABI}" STREQUAL "")
        set(verovio_python_module_suffix ".${Python_SOSABI}${CMAKE_SHARED_MODULE_SUFFIX}")
    elseif(WIN32)
        set(verovio_python_module_suffix ".pyd")
    else()
        set(verovio_python_module_suffix ".abi3${CMAKE_SHARED_MODULE_SUFFIX}")
    endif()
    message(STATUS "***** Python extension ABI mode: stable ABI ${verovio_python_sabi_version}+ *****")

    swig_add_library(_verovio LANGUAGE python TYPE MODULE SOURCES ../bindings/python/verovio.i)
    set_property(TARGET _verovio PROPERTY SWIG_USE_TARGET_INCLUDE_DIRECTORIES TRUE)
    target_link_libraries(_verovio PRIVATE ${verovio_target} Python::SABIModule)
    target_compile_definitions(_verovio PRIVATE Py_LIMITED_API=${verovio_python_limited_api_hex})
    set_property(TARGET _verovio APPEND PROPERTY SWIG_COMPILE_DEFINITIONS
                 Py_LIMITED_API=${verovio_python_limited_api_hex})
    set_target_properties(_verovio PROPERTIES
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/verovio"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/verovio"
        PREFIX ""
        SUFFIX "${verovio_python_module_suffix}"
    )

    install(TARGETS _verovio
            RUNTIME DESTINATION verovio
            LIBRARY DESTINATION verovio
    )
    install(FILES
            "${CMAKE_CURRENT_BINARY_DIR}/verovio/verovio.py"
            "../bindings/python/__init__.py"
            "../bindings/python/py.typed"
            "../bindings/python/verovio.pyi"
            DESTINATION verovio
    )
endfunction()
