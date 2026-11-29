cmake_minimum_required(VERSION 3.16)
project(s2m_browser C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

file(GLOB_RECURSE NS_WAPCAPLET_SRC third_party/netsurf/libwapcaplet/src/*.c)
file(GLOB_RECURSE NS_PARSERUTILS_SRC third_party/netsurf/libparserutils/src/*.c)
file(GLOB_RECURSE NS_CSS_SRC third_party/netsurf/libcss/src/*.c)
list(REMOVE_ITEM NS_CSS_SRC
  ${CMAKE_SOURCE_DIR}/third_party/netsurf/libcss/src/parse/properties/css_property_parser_gen.c)

add_library(ns_wapcaplet STATIC ${NS_WAPCAPLET_SRC})
target_include_directories(ns_wapcaplet PUBLIC third_party/netsurf/libwapcaplet/include)

add_library(ns_parserutils STATIC ${NS_PARSERUTILS_SRC})
target_include_directories(ns_parserutils PUBLIC
  third_party/netsurf/libparserutils/include
  third_party/netsurf/libparserutils/src)
target_compile_definitions(ns_parserutils PRIVATE WITHOUT_ICONV_FILTER)
target_link_libraries(ns_parserutils PUBLIC ns_wapcaplet)

add_library(ns_css STATIC ${NS_CSS_SRC})
target_include_directories(ns_css PUBLIC
  third_party/netsurf/libcss/include
  third_party/netsurf/libcss/src)
target_compile_definitions(ns_css PRIVATE
  "_ALIGNED=__attribute__((aligned))" STMTEXPR=1)
target_link_libraries(ns_css PUBLIC ns_parserutils ns_wapcaplet)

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
  src/css.c
  src/ui.c
  src/url.c
  src/http.c
)
target_include_directories(s2m_core PUBLIC include PRIVATE assets src)
target_compile_options(s2m_core PRIVATE -Wall -Wextra -Wno-unused-parameter)
target_compile_definitions(s2m_core PRIVATE S2M_HOST)
target_link_libraries(s2m_core PUBLIC ns_css)

add_executable(s2m-host src/host_main.c)
target_link_libraries(s2m-host PRIVATE s2m_core m)
target_compile_options(s2m-host PRIVATE -Wall -Wextra -Wno-unused-parameter)

enable_testing()
add_executable(s2m-tests tests/test_core.c)
target_link_libraries(s2m-tests PRIVATE s2m_core m)
target_compile_options(s2m-tests PRIVATE -Wall -Wextra -Wno-unused-parameter)
add_test(NAME core COMMAND s2m-tests)
