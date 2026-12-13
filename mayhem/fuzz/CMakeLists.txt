# Mayhem fuzz harnesses for AzCore, added to the engine build via O3DE_EXTERNAL_SUBDIRS
# (mayhem/build.sh). Each harness is built twice: a libFuzzer binary and a run-once
# "-standalone" reproducer linked against the object in FUZZ_STANDALONE_MAIN_OBJ.
set(FUZZ_HARNESSES json_serialization object_stream settings_registry lua_script dom_patch console config_parse compressor_stream regex)

# AZStd::regex inverts its match_flag_type bit flags with operator~ (std/string/regex_impl.h:128), which
# yields a value outside that unscoped enum's range, so UBSan's `enum` check halts on every
# regex_search/regex_match. That one check is relaxed for the two sources that instantiate the matcher
# (the regex harness and the oracle); ASan and the rest of UBSan stay on and halting. The same report
# still surfaces through json_serialization, which reaches the matcher from AzCore's own code.
set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/regex.cpp ${CMAKE_CURRENT_SOURCE_DIR}/oracle.cpp
    PROPERTIES COMPILE_OPTIONS "-fno-sanitize=enum")

foreach(h ${FUZZ_HARNESSES})
    foreach(variant fuzzer standalone)
        set(tgt o3de_${h}_${variant})
        file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/${tgt}_files.cmake
            "set(FILES ${CMAKE_CURRENT_SOURCE_DIR}/${h}.cpp ${CMAKE_CURRENT_SOURCE_DIR}/fuzz_common.h ${CMAKE_CURRENT_SOURCE_DIR}/lua_fixture.h ${CMAKE_CURRENT_SOURCE_DIR}/assert_crash.h ${FUZZ_LSAN_OFF_SRC})\n")
        ly_add_target(
            NAME ${tgt} EXECUTABLE
            NAMESPACE AZ
            FILES_CMAKE ${CMAKE_CURRENT_BINARY_DIR}/${tgt}_files.cmake
            BUILD_DEPENDENCIES PRIVATE AZ::AzCore
        )
        set_target_properties(${tgt} PROPERTIES UNITY_BUILD OFF)
        if(variant STREQUAL "fuzzer")
            separate_arguments(fuzz_engine UNIX_COMMAND "${FUZZ_ENGINE_LINK}")
            target_link_libraries(${tgt} PRIVATE ${fuzz_engine})
        else()
            target_link_libraries(${tgt} PRIVATE ${FUZZ_STANDALONE_MAIN_OBJ})
        endif()
    endforeach()
endforeach()

# Known-answer oracle used by mayhem/test.sh.
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/o3de_oracle_files.cmake
    "set(FILES ${CMAKE_CURRENT_SOURCE_DIR}/oracle.cpp ${CMAKE_CURRENT_SOURCE_DIR}/fuzz_common.h ${CMAKE_CURRENT_SOURCE_DIR}/lua_fixture.h ${CMAKE_CURRENT_SOURCE_DIR}/assert_crash.h ${FUZZ_LSAN_OFF_SRC})\n")
ly_add_target(
    NAME o3de_oracle EXECUTABLE
    NAMESPACE AZ
    FILES_CMAKE ${CMAKE_CURRENT_BINARY_DIR}/o3de_oracle_files.cmake
    BUILD_DEPENDENCIES PRIVATE AZ::AzCore
)
set_target_properties(o3de_oracle PROPERTIES UNITY_BUILD OFF)
