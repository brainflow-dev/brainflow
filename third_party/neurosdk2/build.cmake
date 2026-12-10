# Use the pinned vendor checkout when present. Source archives and non-recursive
# clones fetch only the binaries needed for the target into the build directory.
function (brainflow_neurosdk2_file path name sha256)
    set (source "${CMAKE_CURRENT_LIST_DIR}/${sdk_platform}/${path}")
    set (staged "${CMAKE_CURRENT_BINARY_DIR}/neurosdk2/${name}")
    if (EXISTS "${source}")
        file (SHA256 "${source}" actual_hash)
        if (NOT actual_hash STREQUAL sha256)
            message (FATAL_ERROR "Unexpected NeuroSDK2 binary: ${source}")
        endif ()
        configure_file ("${source}" "${staged}" COPYONLY)
    else ()
        file (MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/neurosdk2")
        file (DOWNLOAD
            "https://raw.githubusercontent.com/BrainbitLLC/${sdk_repo}/${sdk_revision}/${path}"
            "${staged}" EXPECTED_HASH "SHA256=${sha256}" TLS_VERIFY ON)
    endif ()
    set (sdk_files ${sdk_files} "${staged}" PARENT_SCOPE)
endfunction ()

set (sdk_files)
if (MSVC AND MSVC_CXX_ARCHITECTURE_ID MATCHES "^(X86|x64)$")
    set (sdk_platform windows)
    set (sdk_repo neurosdk2-cpp)
    set (sdk_revision c10abc74fb61e7ece64b6ef165b284f8048a768d)
    if (CMAKE_SIZEOF_VOID_P EQUAL 8)
        brainflow_neurosdk2_file (neurosdk2-x64.dll neurosdk2-x64.dll
            0f11fa32795512f0e8a9bb100c10a4ea169f305ced750de1263534842466569e)
    else ()
        brainflow_neurosdk2_file (neurosdk2-x32.dll neurosdk2-x32.dll
            2f65aee8def262d5da988721fcb1386f35e795f63159bf1163d8d8ec388b9eeb)
    endif ()
elseif (CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    set (sdk_platform macos)
    set (sdk_repo apple_neurosdk2)
    set (sdk_revision c0c3dacb1a81e1c47e5dc2372d3eb19bc3d910d5)
    brainflow_neurosdk2_file (macos/libneurosdk2.dylib libneurosdk2.dylib
        77566bfe0de41b64277461e6902692fedc580ac39c105aea76f80044cdd6fca4)
elseif (CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SIZEOF_VOID_P EQUAL 8
        AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$")
    include (CheckSymbolExists)
    check_symbol_exists (__GLIBC__ "features.h" BRAINFLOW_HAS_GLIBC)
    if (BRAINFLOW_HAS_GLIBC)
        set (sdk_platform linux)
        set (sdk_repo linux_neurosdk2)
        set (sdk_revision 9f09ad459078042d7a93c116411d1c410ebf03b5)
        brainflow_neurosdk2_file (raw_lib/libneurosdk2.so libneurosdk2.so
            f57092f6ab1c1f2e7dc28ea773acb6813dcef5fa86f043ce8a5292fbee493d88)
        # Keep this private dependency out of the application's libc++abi search path.
        brainflow_neurosdk2_file (raw_lib/dependencies/libc++abi.so.1 libneurosdk2-cxxabi.so
            d5c1f43f6ba9bb81e5e7548e2c3e2ce004e74b73a536e0bcded8b48dba6a7532)
    endif ()
endif ()

if (sdk_files)
    list (APPEND sdk_files "${CMAKE_CURRENT_LIST_DIR}/neurosdk2-NOTICES.txt")
    add_custom_command (TARGET ${BOARD_CONTROLLER_NAME} POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${sdk_files} "$<TARGET_FILE_DIR:${BOARD_CONTROLLER_NAME}>"
        VERBATIM)
    install (FILES ${sdk_files} DESTINATION lib)
    if (BRAINFLOW_COPY_TO_PACKAGE_DIRS)
        foreach (destination
                python_package/brainflow/lib
                csharp_package/brainflow/brainflow/lib
                java_package/brainflow/src/main/resources
                julia_package/brainflow/lib
                matlab_package/brainflow/lib
                nodejs_package/brainflow/lib
                rust_package/brainflow/lib)
            file (COPY ${sdk_files} DESTINATION "${CMAKE_CURRENT_SOURCE_DIR}/${destination}")
        endforeach ()
    endif ()
endif ()
