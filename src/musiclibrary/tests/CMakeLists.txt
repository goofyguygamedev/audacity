#
# Audacity: A Digital Audio Editor
#
# daw/main: Library panel search
#

set(MODULE_TEST musiclibrary_tests)

set(MODULE_TEST_SRC
    ${CMAKE_CURRENT_LIST_DIR}/librarysearch_tests.cpp
    )

set(MODULE_TEST_LINK
    musiclibrary
    )

include(SetupGTest)
