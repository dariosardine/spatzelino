#pragma once

#include <juce_core/juce_core.h>

// Track-name keyword matching for the automatic instrument icon and the stage templates.
//
// Plain substring search collides ("bassoon" contains "bass", "chorus" contains "chor",
// "subgruppe" contains "sub", "organic" contains "organ"). Instead the name is split into
// lower-case words (at spaces / punctuation, camelCase and letter/digit boundaries) and:
//   - a keyword with several words ("gitarre l", "hi-hat") must appear as a phrase of whole words
//   - a keyword of 5+ letters may sit inside a word (German compounds: "akustikgitarre")
//   - a shorter keyword must START a word ("toms", "keys", "subbass"); a trailing '=' demands
//     the whole word ("alt=", "vc=")
//   - a word listed in the exclusions never matches ("bassoon" for "bass")
namespace Keywords
{
    inline bool isWordChar (juce::juce_wchar c)
    {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c >= 128;
    }
    inline bool isDigit (juce::juce_wchar c) { return c >= '0' && c <= '9'; }

    inline juce::StringArray tokens (const juce::String& text)
    {
        juce::StringArray out;
        juce::String cur;
        juce::juce_wchar prev = 0;
        auto flush = [&] { if (cur.isNotEmpty()) out.add (cur.toLowerCase()); cur.clear(); };
        for (auto p = text.getCharPointer(); ! p.isEmpty(); ++p)
        {
            const auto c = *p;
            if (! isWordChar (c)) { flush(); prev = 0; continue; }
            const bool camel = prev >= 'a' && prev <= 'z' && c >= 'A' && c <= 'Z';
            const bool digitEdge = prev != 0 && (isDigit (prev) != isDigit (c));
            if (camel || digitEdge) flush();
            cur += juce::String::charToString (c);
            prev = c;
        }
        flush();
        return out;
    }

    struct Name
    {
        explicit Name (const juce::String& n) : words (tokens (n)), joined (" " + words.joinIntoString (" ") + " ") {}
        juce::StringArray words;
        juce::String joined;
    };

    // words that must not match ONE particular key (the word stays matchable by all others:
    // "bassklarinette" is no "bass", but still a "klarinette")
    inline bool excluded (const juce::String& word, const juce::String& key)
    {
        static const char* const ex[][2] = { { "bassoon", "bass" }, { "basson", "bass" }, { "bassklarinette", "bass" }, { "bassetthorn", "bass" },
                                              { "kontrabass", "bass" }, { "contrabass", "bass" }, { "chorus", "chor" }, { "organic", "organ" },
                                              { "subgroup", "sub" }, { "subgruppe", "sub" }, { "submix", "sub" }, { "subkick", "sub" },
                                              { "harmonica", "harmon" }, { "harmonika", "harmon" }, { "mundharmonika", "harmon" },
                                              { "padding", "pad" }, { "tomate", "tom" }, { "alternative", "alt" },
                                              { "leadgtr", "lead" }, { "leadgitarre", "lead" }, { "leadguitar", "lead" }, { "leadsynth", "lead" } };
        for (auto& e : ex)
            if (key == e[1] && word == juce::String::fromUTF8 (e[0]))
                return true;
        return false;
    }
    // short keys that also END German / English compounds ("floortom", "altsax", "leadgtr", "subkick", "waldhorn")
    inline bool compoundSuffix (const juce::String& key)
    {
        return key == "tom" || key == "toms" || key == "sax" || key == "gtr" || key == "kick" || key == "horn" || key == "bass";
    }

    inline bool matches (const Name& name, const char* keywordUtf8)
    {
        juce::String k = juce::String::fromUTF8 (keywordUtf8);
        const bool whole = k.endsWithChar ('=');
        if (whole) k = k.dropLastCharacters (1);
        const auto kw = tokens (k);
        if (kw.isEmpty())
            return false;
        if (kw.size() > 1)
            return name.joined.contains (" " + kw.joinIntoString (" ") + " ");
        const auto& key = kw[0];
        for (auto& w : name.words)
        {
            if (whole) { if (w == key) return true; continue; }
            if (w == key) return true;
            if (excluded (w, key)) continue;
            if (key.length() >= 5 ? w.contains (key) : (w.startsWith (key) || (compoundSuffix (key) && w.endsWith (key))))
                return true;
        }
        return false;
    }

    inline bool any (const Name& name, std::initializer_list<const char*> keywords)
    {
        for (auto* k : keywords)
            if (matches (name, k))
                return true;
        return false;
    }
}
