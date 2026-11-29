cmake_minimum_required(VERSION 3.16)
project(s2m_browser C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_library(s2m_core STATIC
  src/arena.c
  src/html.c
  src/layout.c
  src/render.c
  src/dump.c
  src/chrome.c
  src/image.c
  src/settings.c
  src/textinput.c
  src/emoji.c
  src/ui.c
  src/url.c
  src/http.c
)
target_include_directories(s2m_core PUBLIC include PRIVATE assets src)
target_compile_options(s2m_core PRIVATE -Wall -Wextra -Wno-unused-parameter)
target_compile_definitions(s2m_core PRIVATE S2M_HOST)

add_executable(s2m-host src/host_main.c)
target_link_libraries(s2m-host PRIVATE s2m_core m)
target_compile_options(s2m-host PRIVATE -Wall -Wextra -Wno-unused-parameter)

enable_testing()
add_executable(s2m-tests tests/test_core.c)
target_link_libraries(s2m-tests PRIVATE s2m_core m)
target_compile_options(s2m-tests PRIVATE -Wall -Wextra -Wno-unused-parameter)
add_test(NAME core COMMAND s2m-tests)
