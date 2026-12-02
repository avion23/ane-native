add_executable(ane_whistle main.cpp frontend.cpp encoder.cpp decoder.cpp)
target_compile_definitions(ane_whistle PRIVATE ACCELERATE_NEW_LAPACK)
target_compile_options(ane_whistle PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(ane_whistle PRIVATE ane::ane_native "-framework Accelerate")

if(PROJECT_IS_TOP_LEVEL AND BUILD_TESTING)
  find_program(ANE_UV uv REQUIRED)
  set(model "${CMAKE_CURRENT_BINARY_DIR}/synthetic")
  set(clips "")
  foreach(n 160 1279 1440 2721 48000 160159 160160 479999 480000)
    list(APPEND clips "${model}/case_${n}.wav")
  endforeach()
  add_test(NAME whistle.export COMMAND ${ANE_UV} run --script "${CMAKE_CURRENT_SOURCE_DIR}/export.py"
           --synthetic 0 --cases --max-tokens 32 --out "${model}")
  add_test(NAME whistle.synthetic COMMAND ane_whistle --model "${model}" --runs 3 --check "${model}" ${clips})
  add_test(NAME whistle.too_long COMMAND ane_whistle --model "${model}" "${model}/case_480001.wav")
  set_tests_properties(whistle.export PROPERTIES FIXTURES_SETUP whistle_model LABELS whistle TIMEOUT 600)
  set_tests_properties(whistle.synthetic PROPERTIES FIXTURES_REQUIRED whistle_model LABELS whistle TIMEOUT 600
                       RESOURCE_LOCK ane_model_stage)
  set_tests_properties(whistle.too_long PROPERTIES FIXTURES_REQUIRED whistle_model LABELS whistle TIMEOUT 60
                       PASS_REGULAR_EXPRESSION "case_480001.wav: expected 160 to 480000 samples")
endif()
