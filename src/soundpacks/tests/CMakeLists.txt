#
# Audacity: A Digital Audio Editor
#
# daw/main: optional sound packs
#

set(MODULE_TEST soundpacks_tests)

set(MODULE_TEST_SRC
    ${CMAKE_CURRENT_LIST_DIR}/soundpacks_tests.cpp
    )

set(MODULE_TEST_LINK
    soundpacks
    )

include(SetupGTest)

target_compile_definitions(soundpacks_tests PRIVATE DAW_SOUNDPACKS_CATALOG="${CMAKE_SOURCE_DIR}/share/soundpacks/catalog.json")
