/*
* Audacity: A Digital Audio Editor
*
* daw/main: optional sound packs (ADR-0022)
*/
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>

#include <QFile>

#include "soundpacks/soundpackstypes.h"

using namespace au::soundpacks;

namespace {
const char* HASH = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";

QByteArray catalog(const std::string& packs)
{
    return QByteArray::fromStdString("{\"version\":1,\"packs\":[" + packs + "]}");
}

std::string pack(const std::string& id, const std::string& file, const std::string& url = "https://example.org/a.sf2",
                 const std::string& sha = HASH, const std::string& size = "1000")
{
    return "{\"id\":\"" + id + "\",\"name\":\"Pack " + id + "\",\"file\":\"" + file + "\",\"url\":\"" + url
           + "\",\"sha256\":\"" + sha + "\",\"size\":" + size + "}";
}
}

TEST(SoundPacks, CatalogueKeepsGoodEntriesInOrder)
{
    int skipped = -1;
    const auto packs = parseSoundPackCatalog(catalog(
        "{\"id\":\"a\",\"name\":\"A\",\"category\":\"Pianos\",\"description\":\"Felt\",\"license\":\"CC0 1.0\","
        "\"file\":\"A.sf3\",\"url\":\"https://x.org/A.sf3\",\"sha256\":\"" + std::string("0123456789ABCDEF0123456789abcdef0123456789abcdef0123456789abcdef")
        + "\",\"size\":123456789012,\"highlights\":[\"Grand\",\" \",\"Upright\"]}," + pack("b", "B.sf2")), &skipped);
    ASSERT_EQ(packs.size(), 2u);
    EXPECT_EQ(skipped, 0);
    EXPECT_EQ(packs[0].id, "a");
    EXPECT_EQ(packs[0].category, "Pianos");
    EXPECT_EQ(packs[0].size, 123456789012LL);
    EXPECT_EQ(packs[0].sha256, "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"); // lower case
    EXPECT_EQ(packs[0].highlights, (std::vector<std::string> { "Grand", "Upright" }));
    EXPECT_EQ(packs[1].category, "Other");
}

TEST(SoundPacks, CatalogueDropsUnsafeOrIncompleteEntries)
{
    int skipped = 0;
    const auto packs = parseSoundPackCatalog(catalog(
        pack("ok", "Ok.sf2") + ","
        + pack("http", "Http.sf2", "http://example.org/x.sf2") + ","   // not https
        + pack("path", "../evil.sf2") + ","                          // a folder
        + pack("dir", "sub/evil.sf2") + ","
        + pack("ext", "evil.exe") + ","                              // not a SoundFont
        + pack("hash", "Hash.sf2", "https://e.org/x", "abc") + ","   // bad hash
        + pack("size", "Size.sf2", "https://e.org/x", HASH, "0") + ","
        + pack("ok", "Again.sf2") + ","                              // repeated id
        + pack("file", "OK.SF2")                                     // repeated file (any case)
        ), &skipped);
    ASSERT_EQ(packs.size(), 1u);
    EXPECT_EQ(packs[0].id, "ok");
    EXPECT_EQ(skipped, 8);

    EXPECT_TRUE(parseSoundPackCatalog("not json").empty());
    EXPECT_TRUE(parseSoundPackCatalog("{\"version\":2,\"packs\":[" + QByteArray::fromStdString(pack("a", "A.sf2")) + "]}").empty());
}

TEST(SoundPacks, SafeFileNames)
{
    EXPECT_TRUE(isSafeSoundPackFileName("GeneralUser-GS.sf2"));
    EXPECT_TRUE(isSafeSoundPackFileName("Salamander Grand Piano (DAW).sf3"));
    EXPECT_FALSE(isSafeSoundPackFileName(".hidden.sf2"));
    EXPECT_FALSE(isSafeSoundPackFileName("a\\b.sf2"));
    EXPECT_FALSE(isSafeSoundPackFileName("C:x.sf2"));
    EXPECT_FALSE(isSafeSoundPackFileName("x.sf2.part"));
    EXPECT_FALSE(isSafeSoundPackFileName("a..b.sf2"));
}

TEST(SoundPacks, LicenseNoteNamesTheSourceAndLicence)
{
    SoundPack p;
    p.name = "Salamander Grand Piano";
    p.author = "Alexander Holm";
    p.license = "CC BY 3.0";
    p.licenseUrl = "https://creativecommons.org/licenses/by/3.0/";
    p.file = "Salamander.sf3";
    p.url = "https://example.org/Salamander.sf3";
    p.attribution = "Converted to SF3.";
    const std::string t = soundPackLicenseText(p);
    EXPECT_NE(t.find("By Alexander Holm"), std::string::npos);
    EXPECT_NE(t.find("CC BY 3.0 (https://creativecommons.org/licenses/by/3.0/)"), std::string::npos);
    EXPECT_NE(t.find("Converted to SF3."), std::string::npos);
    EXPECT_NE(t.find("https://example.org/Salamander.sf3"), std::string::npos);
}

TEST(SoundPacks, ShippedCatalogueIsValid)
{
    QFile f(QString::fromUtf8(DAW_SOUNDPACKS_CATALOG));
    ASSERT_TRUE(f.open(QIODevice::ReadOnly)) << DAW_SOUNDPACKS_CATALOG;
    int skipped = -1;
    const auto packs = parseSoundPackCatalog(f.readAll(), &skipped);
    EXPECT_EQ(skipped, 0);
    EXPECT_GE(packs.size(), 4u);
    for (const SoundPack& p : packs) {
        EXPECT_FALSE(p.license.empty()) << p.id;
        EXPECT_FALSE(p.description.empty()) << p.id;
    }
}
