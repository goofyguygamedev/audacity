# daw/main: daw_sf3pack, compresses a SoundFont to SF3 for the optional sound packs (ADR-0022).
# A developer tool: built with the unit tests, not installed.
add_executable(daw_sf3pack
    ${CMAKE_CURRENT_LIST_DIR}/main.cpp
    ${CMAKE_CURRENT_LIST_DIR}/../../internal/gameexport/soundfontsubset.cpp
    ${CMAKE_CURRENT_LIST_DIR}/../../internal/gameexport/vorbisencoder.cpp
)
target_include_directories(daw_sf3pack PRIVATE ${CMAKE_CURRENT_LIST_DIR}/../..)
target_link_libraries(daw_sf3pack PRIVATE Ogg::ogg Vorbis::vorbis)
set_target_properties(daw_sf3pack PROPERTIES CXX_STANDARD 17)
