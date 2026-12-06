#
# Audacity: A Digital Audio Editor
#

set(MODULE_TEST effects_builtin_tests)

set(MODULE_TEST_SRC
    ${CMAKE_CURRENT_LIST_DIR}/environment.cpp
    ${CMAKE_CURRENT_LIST_DIR}/DynamicRangeProcessorHistory_tests.cpp
    ${CMAKE_CURRENT_LIST_DIR}/dawdsp_tests.cpp
    )

set(MODULE_TEST_LINK
    au3wrap
    effects_builtin_collection
    )

set(MODULE_TEST_INCLUDE
    ${CMAKE_CURRENT_LIST_DIR}/.. # daw/main: "delay/delayeffect.h" etc.
    )

set(MODULE_TEST_DATA_ROOT ${CMAKE_CURRENT_LIST_DIR})

include(SetupGTest)
