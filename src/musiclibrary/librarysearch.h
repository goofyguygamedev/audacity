/*
* Audacity: A Digital Audio Editor
*
* daw/main: search and filters for the Library panel (ADR-0021)
*/
#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace au::musiclibrary {
//! One entry the Library panel can find: a pattern now, sounds later
struct LibraryItem {
    std::string key;    //!< stable id for favourites and recents (see libraryKey)
    std::string name;   //!< "Velvet melody"
    std::string genre;  //!< "Neo-Soul"
    std::string kind;   //!< "Pads"
    std::string role;   //!< "pad"
    std::string source; //!< "generated", "recorded", "user"
    std::vector<std::string> tags;
    int bars = 0;
    int beatsPerBar = 4;
};

//! What the panel shows; empty fields match everything
struct LibraryFilter {
    std::string text;              //!< words, all of which must match (name, genre, kind, role, tags, synonyms)
    std::string genre;             //!< exact genre, case-insensitive
    std::string kind;              //!< exact kind, case-insensitive
    std::vector<std::string> tags; //!< all required; "-tag" excludes
    int beatsPerBar = 0;           //!< 0 = any time signature
};

//! "Neo-Soul/Pads/03-velvet-pad.mid" in lower case with '/' separators: the same file in another install
//! folder keeps its favourite mark
std::string libraryKey(const std::string& genre, const std::string& kind, const std::string& fileName);

//! Lower-case words of a query; common phrases are joined first ("r&b" -> "rnb", "drum and bass" -> "dnb")
std::vector<std::string> searchTokens(const std::string& text);

//! a and b differ by at most one insertion, deletion, substitution or swap of neighbours
bool withinOneEdit(const std::string& a, const std::string& b);

//! The tags a search word stands for ("mellow" -> relaxed, "sad" -> dark, "live" -> human); empty if none
std::vector<std::string> tagsForWord(const std::string& word);

//! How well an item matches every token: 0 = at least one token matches nothing
int matchScore(const LibraryItem& item, const std::vector<std::string>& tokens);

//! The candidates (indices into items) that pass the filter. Without text they keep the candidates'
//! order; with text the best matches come first (ties keep the candidates' order).
std::vector<size_t> searchLibrary(const std::vector<LibraryItem>& items, const LibraryFilter& filter,
                                  const std::vector<size_t>& candidates);

//! All indices of items, in order
std::vector<size_t> allIndices(const std::vector<LibraryItem>& items);
}
