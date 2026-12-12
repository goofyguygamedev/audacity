/*
* Audacity: A Digital Audio Editor
*
* daw/main: search and filters for the Library panel (ADR-0021)
*/
#include "librarysearch.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <numeric>
#include <utility>

namespace au::musiclibrary {
namespace {
std::string lower(std::string s)
{
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

void replaceAll(std::string& s, const std::string& from, const std::string& to)
{
    for (size_t at = s.find(from); at != std::string::npos; at = s.find(from, at + to.size())) {
        s.replace(at, from.size(), to);
    }
}

std::vector<std::string> words(const std::string& text)
{
    std::vector<std::string> result;
    std::string word;
    for (const char c : text) {
        if (std::isalnum(static_cast<unsigned char>(c))) {
            word += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        } else if (!word.empty()) {
            result.push_back(word);
            word.clear();
        }
    }
    if (!word.empty()) {
        result.push_back(word);
    }
    return result;
}

bool startsWith(const std::string& s, const std::string& prefix)
{
    return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0;
}

//! Extra words a genre is known by
const std::vector<std::pair<const char*, std::vector<const char*> > >& genreAliases()
{
    static const std::vector<std::pair<const char*, std::vector<const char*> > > aliases {
        { "drum & bass", { "dnb", "jungle", "liquid" } },
        { "r&b", { "rnb", "soul" } },
        { "lo-fi", { "lofi", "chillhop" } },
        { "hip-hop", { "hiphop", "rap" } },
        { "video game", { "game", "games", "videogame", "8bit", "retro", "rpg", "arcade" } },
        { "house & edm", { "dance", "club" } },
        { "classical", { "orchestral", "orchestra", "baroque" } },
        { "cinematic", { "film", "movie", "score", "trailer" } },
        { "new age", { "spa", "yoga", "zen" } },
        { "lullaby", { "baby", "sleep", "nursery" } },
        { "synthwave", { "outrun", "retro" } },
        { "funk & soul", { "motown" } },
        { "folk & celtic", { "irish", "acoustic" } },
        { "chill & downtempo", { "chillout", "downbeat" } },
        { "metal", { "heavy" } },
    };
    return aliases;
}

//! Search words that stand for a kind
const std::map<std::string, std::string>& kindAliases()
{
    static const std::map<std::string, std::string> aliases {
        { "melody", "melodies" }, { "lead", "melodies" }, { "tune", "melodies" },
        { "arpeggio", "arpeggios" }, { "arp", "arpeggios" }, { "arps", "arpeggios" },
        { "chord", "chords" }, { "keys", "chords" }, { "comp", "chords" },
        { "drum", "drums" }, { "beat", "drums" }, { "beats", "drums" }, { "groove", "drums" }, { "grooves", "drums" },
        { "pad", "pads" }, { "drone", "drones" }, { "bassline", "bass" },
    };
    return aliases;
}

//! Search words that stand for tags
const std::map<std::string, std::vector<const char*> >& tagAliases()
{
    static const std::map<std::string, std::vector<const char*> > aliases {
        { "mellow", { "relaxed" } }, { "calm", { "relaxed" } }, { "soft", { "relaxed" } }, { "gentle", { "relaxed" } },
        { "chill", { "relaxed" } }, { "quiet", { "relaxed" } }, { "relaxing", { "relaxed" } }, { "peaceful", { "relaxed" } },
        { "smooth", { "relaxed" } }, { "warm", { "relaxed", "sustained" } }, { "dreamy", { "relaxed", "sustained" } },
        { "energetic", { "intense" } }, { "hard", { "intense" } }, { "loud", { "intense" } }, { "aggressive", { "intense" } },
        { "driving", { "intense" } }, { "powerful", { "intense" } }, { "epic", { "intense" } },
        { "held", { "sustained" } }, { "long", { "sustained" } }, { "sustain", { "sustained" } }, { "legato", { "sustained" } },
        { "sustaining", { "sustained" } }, { "ambient", { "sustained" } }, { "swell", { "sustained" } },
        { "short", { "rhythmic" } }, { "staccato", { "rhythmic" } }, { "choppy", { "rhythmic" } }, { "punchy", { "rhythmic" } },
        { "plucky", { "rhythmic" } },
        { "happy", { "cheerful" } }, { "bright", { "cheerful" } }, { "uplifting", { "cheerful" } }, { "major", { "cheerful" } },
        { "joyful", { "cheerful" } }, { "sunny", { "cheerful" } },
        { "sad", { "dark" } }, { "moody", { "dark" } }, { "minor", { "dark" } }, { "melancholic", { "dark" } },
        { "melancholy", { "dark" } }, { "sombre", { "dark" } }, { "somber", { "dark" } }, { "spooky", { "dark" } },
        { "tense", { "dark" } },
        { "minimal", { "sparse" } }, { "simple", { "sparse" } }, { "dense", { "busy" } }, { "fast", { "busy" } },
        { "live", { "human" } }, { "real", { "human" } }, { "played", { "human" } }, { "recorded", { "human" } },
        { "humanized", { "human" } },
        { "break", { "fill" } }, { "fills", { "fill" } }, { "transition", { "fill" } },
        { "organic", { "acoustic" } }, { "synth", { "electronic" } }, { "digital", { "electronic" } },
        { "solo", { "single" } }, { "full", { "ensemble" } },
    };
    return aliases;
}

struct ItemWords {
    std::vector<std::string> name, genre, kind, tags;
};

ItemWords itemWords(const LibraryItem& item)
{
    ItemWords w;
    w.name = words(item.name);
    w.genre = words(item.genre);
    const std::string genre = lower(item.genre);
    for (const auto& [part, extra] : genreAliases()) {
        if (genre.find(part) != std::string::npos) {
            w.genre.insert(w.genre.end(), extra.begin(), extra.end());
        }
    }
    w.kind = words(item.kind);
    if (!item.role.empty()) {
        w.kind.push_back(lower(item.role));
    }
    for (const std::string& t : item.tags) {
        w.tags.push_back(lower(t));
    }
    return w;
}

//! exact > prefix (only for tokens of 2+ letters) > one typo (tokens of 5+ letters)
int bestIn(const std::vector<std::string>& pool, const std::string& token, int exact, int prefix)
{
    int best = 0;
    for (const std::string& w : pool) {
        if (w == token) {
            return exact;
        }
        if (token.size() >= 2 && startsWith(w, token)) {
            best = std::max(best, prefix);
        } else if (token.size() >= 5 && w.size() >= 4 && withinOneEdit(w, token)) {
            best = std::max(best, prefix / 2);
        }
    }
    return best;
}

int tokenScore(const ItemWords& w, const std::string& token)
{
    int score = std::max({ bestIn(w.name, token, 10, 7), bestIn(w.kind, token, 9, 6), bestIn(w.tags, token, 6, 5),
                           bestIn(w.genre, token, 5, 4) });
    if (const auto it = kindAliases().find(token); it != kindAliases().end()
        && std::find(w.kind.begin(), w.kind.end(), it->second) != w.kind.end()) {
        score = std::max(score, 8);
    }
    for (const std::string& tag : tagsForWord(token)) {
        if (std::find(w.tags.begin(), w.tags.end(), tag) != w.tags.end()) {
            score = std::max(score, 6);
        }
    }
    return score;
}

bool hasTag(const LibraryItem& item, const std::string& tag)
{
    const std::string t = lower(tag);
    return std::any_of(item.tags.begin(), item.tags.end(), [&t](const std::string& x) { return lower(x) == t; });
}
}

std::string libraryKey(const std::string& genre, const std::string& kind, const std::string& fileName)
{
    std::string key;
    for (const std::string& part : { genre, kind, fileName }) {
        if (part.empty()) {
            continue;
        }
        key += (key.empty() ? "" : "/") + lower(part);
    }
    std::replace(key.begin(), key.end(), '\\', '/');
    return key;
}

std::vector<std::string> searchTokens(const std::string& text)
{
    std::string s = " " + lower(text) + " ";
    static const std::vector<std::pair<const char*, const char*> > phrases {
        { "r&b", "rnb" }, { "r & b", "rnb" }, { "drum & bass", "dnb" }, { "drum and bass", "dnb" }, { "drum n bass", "dnb" },
        { "drum'n'bass", "dnb" }, { "lo-fi", "lofi" }, { "lo fi", "lofi" }, { "hip-hop", "hiphop" }, { "hip hop", "hiphop" },
        { "8-bit", "8bit" }, { "8 bit", "8bit" }, { "video game", "videogame" },
    };
    for (const auto& [from, to] : phrases) {
        replaceAll(s, from, to);
    }
    std::vector<std::string> tokens;
    for (std::string& w : words(s)) {
        if (std::find(tokens.begin(), tokens.end(), w) == tokens.end()) {
            tokens.push_back(std::move(w));
        }
    }
    return tokens;
}

bool withinOneEdit(const std::string& a, const std::string& b)
{
    if (a == b) {
        return true;
    }
    const size_t la = a.size(), lb = b.size();
    if (la + 1 < lb || lb + 1 < la) {
        return false;
    }
    if (la == lb) {
        std::vector<size_t> diff;
        for (size_t i = 0; i < la && diff.size() <= 2; ++i) {
            if (a[i] != b[i]) {
                diff.push_back(i);
            }
        }
        if (diff.size() == 1) {
            return true;
        }
        return diff.size() == 2 && diff[1] == diff[0] + 1 && a[diff[0]] == b[diff[1]] && a[diff[1]] == b[diff[0]];
    }
    const std::string& shorter = la < lb ? a : b;
    const std::string& longer = la < lb ? b : a;
    size_t i = 0;
    while (i < shorter.size() && shorter[i] == longer[i]) {
        ++i;
    }
    return shorter.compare(i, std::string::npos, longer, i + 1, std::string::npos) == 0;
}

std::vector<std::string> tagsForWord(const std::string& word)
{
    const auto it = tagAliases().find(lower(word));
    if (it == tagAliases().end()) {
        return {};
    }
    return { it->second.begin(), it->second.end() };
}

int matchScore(const LibraryItem& item, const std::vector<std::string>& tokens)
{
    const ItemWords w = itemWords(item);
    int total = 0;
    for (const std::string& token : tokens) {
        const int s = tokenScore(w, token);
        if (s == 0) {
            return 0;
        }
        total += s;
    }
    return std::max(total, 1);
}

std::vector<size_t> searchLibrary(const std::vector<LibraryItem>& items, const LibraryFilter& filter,
                                  const std::vector<size_t>& candidates)
{
    const std::string genre = lower(filter.genre);
    const std::string kind = lower(filter.kind);
    const std::vector<std::string> tokens = searchTokens(filter.text);

    std::vector<std::pair<int, size_t> > scored;
    for (const size_t i : candidates) {
        if (i >= items.size()) {
            continue;
        }
        const LibraryItem& item = items[i];
        if ((!genre.empty() && lower(item.genre) != genre) || (!kind.empty() && lower(item.kind) != kind)
            || (filter.beatsPerBar > 0 && item.beatsPerBar != filter.beatsPerBar)) {
            continue;
        }
        bool tagsOk = true;
        for (const std::string& tag : filter.tags) {
            const bool exclude = !tag.empty() && tag.front() == '-';
            if (hasTag(item, exclude ? tag.substr(1) : tag) == exclude) {
                tagsOk = false;
                break;
            }
        }
        if (!tagsOk) {
            continue;
        }
        const int score = tokens.empty() ? 1 : matchScore(item, tokens);
        if (score > 0) {
            scored.emplace_back(score, i);
        }
    }
    if (!tokens.empty()) {
        std::stable_sort(scored.begin(), scored.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    }
    std::vector<size_t> result;
    result.reserve(scored.size());
    for (const auto& [score, i] : scored) {
        result.push_back(i);
    }
    return result;
}

std::vector<size_t> allIndices(const std::vector<LibraryItem>& items)
{
    std::vector<size_t> all(items.size());
    std::iota(all.begin(), all.end(), size_t { 0 });
    return all;
}
}
