# Host test build: firmware/lib with the native compiler, one executable per tests/test_*.c.

set(UNITY_DIR ${CMAKE_CURRENT_SOURCE_DIR}/unity/src)

add_library(unity STATIC ${UNITY_DIR}/unity.c)
target_include_directories(unity PUBLIC ${UNITY_DIR})

# firmware/lib may still be empty. A static library needs at least one source,
# so an empty glob gives an interface library that only carries the include path.
if(FW_LIB_SOURCES)
    add_library(fwlib STATIC ${FW_LIB_SOURCES})
    target_include_directories(fwlib PUBLIC ${FW_DIR}/lib)
    target_compile_options(fwlib PRIVATE -Wall -Wextra)
    # firmware/lib/app.c includes the generated control_table.h (KTD14, U11).
    target_include_directories(fwlib PRIVATE ${GENERATED_HEADER_DIR})
    add_dependencies(fwlib generate_control_table)
else()
    add_library(fwlib INTERFACE)
    target_include_directories(fwlib INTERFACE ${FW_DIR}/lib)
endif()

file(GLOB TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/test_*.c)

foreach(test_source ${TEST_SOURCES})
    get_filename_component(test_name ${test_source} NAME_WE)
    add_executable(${test_name} ${test_source})
    target_link_libraries(${test_name} PRIVATE fwlib unity)
    target_compile_options(${test_name} PRIVATE -Wall -Wextra)
    add_test(NAME ${test_name} COMMAND ${test_name})
endforeach()

# LED probe protocol (firmware/probe/probe_proto.c): host-independent, but not
# part of firmware/lib, so the operating image never carries it.
if(TARGET test_probe_proto)
    target_sources(test_probe_proto PRIVATE ${FW_DIR}/probe/probe_proto.c)
    target_include_directories(test_probe_proto PRIVATE ${FW_DIR}/probe)
endif()
