/*
* Audacity: A Digital Audio Editor
*
* daw/main: Library panel search, filters and favourites file (ADR-0021)
*/
#include <gtest/gtest.h>

#include "musiclibrary/librarysearch.h"
#include "musiclibrary/libraryuserdata.h"

using namespace au::musiclibrary;

namespace {
LibraryItem item(const std::string& name, const std::string& genre, const std::string& kind, std::vector<std::string> tags,
                 int beatsPerBar = 4)
{
    LibraryItem i;
    i.name = name;
    i.genre = genre;
    i.kind = kind;
    i.tags = std::move(tags);
    i.beatsPerBar = beatsPerBar;
    i.key = libraryKey(genre, kind, name + ".mid");
    return i;
}

std::vector<LibraryItem> sample()
{
    return {
        item("Velvet pad", "Neo-Soul", "Pads", { "relaxed", "sustained", "ensemble", "dark" }),       // 0
        item("Liquid roller", "Drum & Bass", "Drums", { "busy", "rhythmic", "electronic" }),           // 1
        item("Amen break", "Drum & Bass", "Drums", { "busy", "intense", "rhythmic", "fill" }),         // 2
        item("Walking bass", "Jazz", "Bass", { "rhythmic", "single", "acoustic" }),                    // 3
        item("Town waltz", "Video Game & Chiptune", "Melodies", { "cheerful", "single" }, 3),          // 4
        item("Live funk 3", "Funk & Soul", "Drums", { "human", "rhythmic" }),                          // 5
        item("Rainy keys", "Lo-fi", "Chords", { "relaxed", "dark", "sustained" }),                     // 6
        item("Slow strings", "Classical", "Pads", { "relaxed", "sustained", "acoustic", "cheerful" }), // 7
        item("Rolling bass", "Drum & Bass", "Bass", { "busy", "electronic", "dark" }),                 // 8
        item("Late night", "R&B", "Chords", { "relaxed", "sustained", "dark" }),                       // 9
    };
}

std::vector<size_t> find(const std::vector<LibraryItem>& items, LibraryFilter f)
{
    return searchLibrary(items, f, allIndices(items));
}

std::vector<size_t> find(const std::vector<LibraryItem>& items, const std::string& text)
{
    LibraryFilter f;
    f.text = text;
    return find(items, f);
}

bool contains(const std::vector<size_t>& v, size_t x)
{
    return std::find(v.begin(), v.end(), x) != v.end();
}
}

TEST(LibrarySearch, TokensJoinKnownPhrases)
{
    EXPECT_EQ(searchTokens("R&B  Chords"), (std::vector<std::string> { "rnb", "chords" }));
    EXPECT_EQ(searchTokens("drum and bass"), (std::vector<std::string> { "dnb" }));
    EXPECT_EQ(searchTokens("Lo-Fi hip hop"), (std::vector<std::string> { "lofi", "hiphop" }));
    EXPECT_EQ(searchTokens("pad pad, PAD"), (std::vector<std::string> { "pad" }));
    EXPECT_TRUE(searchTokens("  ,. ").empty());
}

TEST(LibrarySearch, EmptyTextKeepsTheCandidateOrder)
{
    const auto items = sample();
    EXPECT_EQ(find(items, "").size(), items.size());
    const std::vector<size_t> order { 9, 3, 0 };
    EXPECT_EQ(searchLibrary(items, LibraryFilter {}, order), order);
}

TEST(LibrarySearch, EveryWordMustMatch)
{
    const auto items = sample();
    EXPECT_EQ(find(items, "dnb rolling"), (std::vector<size_t> { 8 }));
    const auto r = find(items, "dnb bass");    // all three are Drum & Bass; the bass line is named "bass"
    ASSERT_EQ(r.size(), 3u);
    EXPECT_EQ(r[0], 8u);
    EXPECT_TRUE(find(items, "jazz pads").empty());
}

TEST(LibrarySearch, NameMatchesRankAboveGenreMatches)
{
    const auto items = sample();
    // "bass" is the name of 3 and 8, the kind of 3 and 8, and the genre of 1, 2, 8
    const auto r = find(items, "bass");
    ASSERT_EQ(r.size(), 4u);
    EXPECT_TRUE(r[0] == 3u || r[0] == 8u);
    EXPECT_TRUE(r[1] == 3u || r[1] == 8u);
    EXPECT_TRUE(contains({ r[2], r[3] }, 1u));
    EXPECT_TRUE(contains({ r[2], r[3] }, 2u));
}

TEST(LibrarySearch, SynonymsFindTags)
{
    const auto items = sample();
    const auto mellow = find(items, "mellow");
    EXPECT_EQ(mellow.size(), 4u);   // the relaxed ones
    for (const size_t i : { 0u, 6u, 7u, 9u }) {
        EXPECT_TRUE(contains(mellow, i)) << i;
    }
    EXPECT_EQ(find(items, "sad pad"), (std::vector<size_t> { 0 }));
    EXPECT_EQ(find(items, "live"), (std::vector<size_t> { 5 }));
    EXPECT_EQ(find(items, "happy melody"), (std::vector<size_t> { 4 }));
    EXPECT_TRUE(contains(find(items, "game"), 4u));
    EXPECT_TRUE(contains(find(items, "rnb"), 9u));
    EXPECT_TRUE(contains(find(items, "lofi"), 6u));
    EXPECT_TRUE(contains(find(items, "beat"), 5u));
}

TEST(LibrarySearch, PrefixesAndOneTypo)
{
    const auto items = sample();
    EXPECT_TRUE(contains(find(items, "velv"), 0u));
    EXPECT_TRUE(contains(find(items, "strngs"), 7u));     // a missing letter
    EXPECT_TRUE(contains(find(items, "liqiud"), 1u));     // two letters swapped
    EXPECT_TRUE(contains(find(items, "clasical"), 7u));
    EXPECT_TRUE(find(items, "x").empty());     // one letter: whole words only
    EXPECT_TRUE(find(items, "zzzzz").empty());
    EXPECT_TRUE(withinOneEdit("waltz", "walts"));
    EXPECT_TRUE(withinOneEdit("piano", "pinao"));
    EXPECT_FALSE(withinOneEdit("piano", "organ"));
    EXPECT_FALSE(withinOneEdit("pad", "padded"));
}

TEST(LibrarySearch, FiltersCombine)
{
    const auto items = sample();
    LibraryFilter f;
    f.genre = "drum & BASS";
    EXPECT_EQ(find(items, f).size(), 3u);
    f.kind = "drums";
    EXPECT_EQ(find(items, f).size(), 2u);
    f.tags = { "-fill" };
    EXPECT_EQ(find(items, f), (std::vector<size_t> { 1 }));

    LibraryFilter sustained;
    sustained.tags = { "Relaxed", "sustained", "-dark" };
    EXPECT_EQ(find(items, sustained), (std::vector<size_t> { 7 }));

    LibraryFilter waltz;
    waltz.beatsPerBar = 3;
    EXPECT_EQ(find(items, waltz), (std::vector<size_t> { 4 }));
    waltz.text = "town";
    EXPECT_EQ(find(items, waltz), (std::vector<size_t> { 4 }));
}

TEST(LibrarySearch, KeysAreStableAcrossFolders)
{
    EXPECT_EQ(libraryKey("Neo-Soul", "Pads", "03-Velvet.mid"), "neo-soul/pads/03-velvet.mid");
    EXPECT_EQ(libraryKey("Mine", "", "a\\b.mid"), "mine/a/b.mid");
}

TEST(LibraryUserData, RoundTripsAndRejectsJunk)
{
    LibraryUserData data;
    data.favourites = { "a/b/c.mid", "x/y.mid" };
    data.recent = { "x/y.mid" };
    const LibraryUserData back = parseLibraryUserData(serializeLibraryUserData(data));
    EXPECT_EQ(back.favourites, data.favourites);
    EXPECT_EQ(back.recent, data.recent);

    EXPECT_TRUE(parseLibraryUserData("not json").favourites.empty());
    EXPECT_TRUE(parseLibraryUserData(R"({"version": 2, "favourites": ["a"]})").favourites.empty());
    const auto mixed = parseLibraryUserData(R"({"version": 1, "favourites": ["a", 3, "", "a", "b"], "recent": "x"})");
    EXPECT_EQ(mixed.favourites, (std::vector<std::string> { "a", "b" }));
    EXPECT_TRUE(mixed.recent.empty());
}

TEST(LibraryUserData, RecentMovesToTheFrontAndIsCapped)
{
    std::vector<std::string> recent;
    pushRecent(recent, "a", 3);
    pushRecent(recent, "b", 3);
    pushRecent(recent, "c", 3);
    pushRecent(recent, "a", 3);
    EXPECT_EQ(recent, (std::vector<std::string> { "a", "c", "b" }));
    pushRecent(recent, "d", 3);
    EXPECT_EQ(recent, (std::vector<std::string> { "d", "a", "c" }));
    pushRecent(recent, "", 3);
    EXPECT_EQ(recent.size(), 3u);
}
