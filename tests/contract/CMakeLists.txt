# One program for each promise of the README. Every case works in a folder of its
# own. No case has a time limit.
add_library(cxf_contract_support OBJECT ../support/test_harness.cpp ../support/child_process.cpp)
target_link_libraries(cxf_contract_support PRIVATE commissioning_fabric cxf_project_warnings
                                                   cxf_sanitizers Threads::Threads)
target_include_directories(cxf_contract_support PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/..")

foreach(subject IN ITEMS evidence binding activation replay journal snapshot input tool)
  set(contract_target cxf_contract_${subject})
  if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${contract_target}.cpp")
    continue()
  endif()
  add_executable(${contract_target} ${contract_target}.cpp
                                    $<TARGET_OBJECTS:cxf_contract_support>)
  target_link_libraries(${contract_target} PRIVATE commissioning_fabric cxf_project_warnings
                                                   cxf_sanitizers Threads::Threads)
  target_include_directories(${contract_target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/..")
  if(subject STREQUAL "tool")
    target_compile_definitions(
      ${contract_target} PRIVATE CXF_CLI_PATH="$<TARGET_FILE:commissioning-fabric>"
    )
  endif()
  add_test(NAME cxf.contract.${subject} COMMAND ${contract_target})
endforeach()
