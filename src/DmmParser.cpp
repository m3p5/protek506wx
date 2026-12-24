// ============================================================
//  Protek506Logger — DmmParser.cpp
//
//  Protek 506 DATA FORMAT (manual section 7, page 45).
//  Verified against References/Protek_506_Manual.pdf.
//
//  Representative rows (CR terminator omitted):
//    "DC 3.999 V"         mode=DC,   value=3.999,  units=V
//    "DC 0L"              mode=DC,   value=OL,     overload
//    "RES 3.999 MOHM"     mode=RES,  value=3.999,  units=MOHM
//    "RES 399.99 OHM"     mode=RES,  value=399.99, units=OHM
//    "BUZ SHORT"          mode=BUZ,  value=SHORT
//    "DIO OPEN"           mode=DIO,  value=OPEN
//    "LOG UNDET"          mode=LOG,  value=UNDET
//    "FR 9.9999 MHz"      mode=FR,   value=9.9999, units=MHz
//    "CAP 99.999 uF"      mode=CAP,  value=99.999, units=uF
//    "TEMP 0025 ^C"       mode=TEMP, value=0025,   units=^C
//    "TEMP -0025 ^C"      mode=TEMP, value=-0025,  units=^C
// ============================================================
#include "DmmParser.h"

#include <cctype>
#include <cmath>
#include <cstdlib>
#include <sstream>
#include <vector>

DmmParser::DmmParser() {}

static const struct { const char* word; const char* friendly; } s_modes[] =
{
    { "DC",   "DC"          },
    { "AC",   "AC"          },
    { "RES",  "RES"         },
    { "BUZ",  "CONT"        },
    { "DIO",  "DIODE"       },
    { "DIOD", "DIODE"       },
    { "LOG",  "LOGIC"       },
    { "FR",   "FREQ"        },
    { "CAP",  "CAP"         },
    { "IND",  "IND"         },
    { "TEMP", "TEMP"        },
};
static const int s_modeCount = static_cast<int>(sizeof(s_modes) / sizeof(s_modes[0]));

bool DmmParser::IsKnownModeCode(char c)
{
    static const char* firsts = "DARBLFCIT";
    unsigned char uc = static_cast<unsigned char>(c);
    for (const char* p = firsts; *p; ++p)
        if (static_cast<unsigned char>(*p) == uc)
            return true;
    return false;
}

static std::string Trim(const std::string& s)
{
    size_t start = s.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return "";
    size_t end = s.find_last_not_of(" \t\r\n");
    return s.substr(start, end - start + 1);
}

static std::string ToUpper(std::string s)
{
    for (char& c : s)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

static std::string ToLower(std::string s)
{
    for (char& c : s)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

static std::vector<std::string> SplitWs(const std::string& s)
{
    std::vector<std::string> out;
    std::istringstream iss(s);
    std::string tok;
    while (iss >> tok)
        out.push_back(tok);
    return out;
}

bool DmmParser::ParseStrictNumber(const std::string& text, double& out)
{
    const std::string s = Trim(text);
    if (s.empty()) return false;

    size_t i = 0;
    if (s[i] == '+' || s[i] == '-')
        ++i;
    if (i >= s.size()) return false;

    bool sawDigit = false;
    while (i < s.size() && std::isdigit(static_cast<unsigned char>(s[i])))
    {
        sawDigit = true;
        ++i;
    }
    if (i < s.size() && s[i] == '.')
    {
        ++i;
        while (i < s.size() && std::isdigit(static_cast<unsigned char>(s[i])))
        {
            sawDigit = true;
            ++i;
        }
    }
    if (!sawDigit || i != s.size())
        return false;

    char* end = nullptr;
    out = std::strtod(s.c_str(), &end);
    if (end != s.c_str() + static_cast<std::ptrdiff_t>(s.size()))
        return false;
    if (!std::isfinite(out))
        return false;
    return true;
}

static std::string MapUnits(const std::string& modeWord, const std::string& unitRaw)
{
    const std::string u = ToUpper(unitRaw);

    if (modeWord == "TEMP")
    {
        if (u == "^C" || u == "C" || unitRaw == "\xc2\xb0""C")
            return "\xc2\xb0""C";
        if (u == "^F" || u == "F" || unitRaw == "\xc2\xb0""F")
            return "\xc2\xb0""F";
    }

    // Manual table: OHM / MOHM.  Keep OH / KOH / MOH as fallbacks.
    if (u == "OHM" || u == "OH")   return "\xce\xa9";
    if (u == "KOHM" || u == "KOH") return "k\xce\xa9";
    if (u == "MOHM" || u == "MOH") return "M\xce\xa9";

    // 7-bit serial cannot carry U+00B5; the meter sends ASCII 'u'.
    if (u == "UA" || unitRaw == "\xc2\xb5""A" || unitRaw == "\xce\xbc""A")
        return "\xc2\xb5""A";
    if (u == "UF" || unitRaw == "\xc2\xb5""F" || unitRaw == "\xce\xbc""F")
        return "\xc2\xb5""F";

    return unitRaw;
}

static void ClassifySpecial(DmmReading& out)
{
    const std::string v = ToLower(out.rawValue);

    // Manual overload token is "0L" (digit zero + L).  Accept "OL" too.
    // Exact match only — a loose prefix would mis-classify unrelated text.
    if (v == "0l" || v == "ol")
    {
        out.valueKind  = DmmValueKind::Overload;
        out.isOverload = true;
        out.rawValue   = "OL";
        out.units.clear();
        return;
    }
    if (v == "open")
    {
        out.valueKind = DmmValueKind::Open;
        out.isOpen    = true;
        out.rawValue  = "OPEN";
        out.units.clear();
        return;
    }
    if (v == "short")
    {
        out.valueKind = DmmValueKind::Short;
        out.isShort   = true;
        out.rawValue  = "SHORT";
        out.units.clear();
        return;
    }
    if (v == "good")
    {
        out.valueKind = DmmValueKind::Good;
        out.rawValue  = "GOOD";
        out.units.clear();
        return;
    }
    if (v == "high" || v == "hi")
    {
        out.valueKind   = DmmValueKind::LogicHigh;
        out.isLogicHigh = true;
        out.rawValue    = "High";
        out.units.clear();
        return;
    }
    if (v == "low" || v == "lo")
    {
        out.valueKind  = DmmValueKind::LogicLow;
        out.isLogicLow = true;
        out.rawValue   = "Low";
        out.units.clear();
        return;
    }
    // Manual row 28 is "LOG UNDET".  Treat UNDEF / "----" the same way.
    if (v == "undet" || v == "undef" || v.find("----") != std::string::npos)
    {
        out.valueKind    = DmmValueKind::LogicUndef;
        out.isLogicUndef = true;
        out.rawValue     = "----";
        out.units.clear();
        return;
    }
}

void DmmParser::ParseValueAndUnits(const std::string& modeWord,
                                   const std::string& rest,
                                   DmmReading& out) const
{
    std::vector<std::string> tok = SplitWs(rest);
    if (tok.empty()) return;

    // Temperature: manual form is "0025 ^C" / "-0025 ^C".
    // Also accept a two-part tenths form "0802 5 C" if a meter emits it.
    if (modeWord == "TEMP" && tok.size() >= 2)
    {
        const std::string last = tok.back();
        const std::string lastU = ToUpper(last);
        const bool lastIsUnit = (lastU == "^C" || lastU == "C" || lastU == "^F" ||
                                 lastU == "F" || last == "\xc2\xb0""C" ||
                                 last == "\xc2\xb0""F");
        if (lastIsUnit)
        {
            if (tok.size() == 3 &&
                ParseStrictNumber(tok[0], out.numericValue) &&
                ParseStrictNumber(tok[1], out.numericValue))
            {
                // "0802 5 C" → 0802.5
                std::string combined = tok[0] + "." + tok[1];
                out.rawValue = combined;
                out.units    = MapUnits(modeWord, last);
                double v = 0.0;
                if (ParseStrictNumber(combined, v))
                {
                    out.hasNumericValue = true;
                    out.numericValue    = v;
                    out.valueKind       = DmmValueKind::Numeric;
                }
                return;
            }

            std::string value;
            for (size_t i = 0; i + 1 < tok.size(); ++i)
            {
                if (!value.empty()) value += " ";
                value += tok[i];
            }
            out.rawValue = value;
            out.units    = MapUnits(modeWord, last);
            ClassifySpecial(out);
            if (out.valueKind != DmmValueKind::Unknown)
                return;
            double v = 0.0;
            if (ParseStrictNumber(out.rawValue, v))
            {
                out.hasNumericValue = true;
                out.numericValue    = v;
                out.valueKind       = DmmValueKind::Numeric;
            }
            return;
        }
    }

    if (tok.size() == 1)
    {
        out.rawValue = tok[0];
        out.units.clear();
    }
    else
    {
        out.units = MapUnits(modeWord, tok.back());
        std::string value;
        for (size_t i = 0; i + 1 < tok.size(); ++i)
        {
            if (!value.empty()) value += " ";
            value += tok[i];
        }
        out.rawValue = value;
    }

    ClassifySpecial(out);
    if (out.valueKind != DmmValueKind::Unknown)
        return;

    double v = 0.0;
    if (ParseStrictNumber(out.rawValue, v))
    {
        out.hasNumericValue = true;
        out.numericValue    = v;
        out.valueKind       = DmmValueKind::Numeric;
    }
}

static bool LookupMode(const std::string& word, std::string& friendly)
{
    for (int i = 0; i < s_modeCount; ++i)
    {
        if (word == s_modes[i].word)
        {
            friendly = s_modes[i].friendly;
            return true;
        }
    }
    return false;
}

// If a 3-letter mode is glued to the value ("RES3.999"), split it.
static bool SplitGluedMode(const std::string& token,
                           std::string& modeWord,
                           std::string& gluedRest)
{
    static const char* kGlued[] = {
        "TEMP", "DIOD", "RES", "BUZ", "DIO", "LOG", "CAP", "IND", "DC", "AC", "FR", nullptr
    };
    const std::string up = ToUpper(token);
    for (int i = 0; kGlued[i]; ++i)
    {
        const std::string m = kGlued[i];
        if (up.size() > m.size() && up.compare(0, m.size(), m) == 0)
        {
            const char next = up[m.size()];
            if (std::isdigit(static_cast<unsigned char>(next)) || next == '-' || next == '+' ||
                next == 'O' || next == 'S' || next == 'G' || next == 'H' || next == 'L' ||
                next == 'U')
            {
                modeWord  = m;
                gluedRest = token.substr(m.size());
                return true;
            }
        }
    }
    return false;
}

DmmReading DmmParser::Parse(const std::string& line)
{
    DmmReading out;
    out.rawLine = line;

    std::string clean = Trim(line);
    if (clean.empty()) return out;
    if (!IsKnownModeCode(clean[0]) && !IsKnownModeCode(static_cast<char>(std::toupper(static_cast<unsigned char>(clean[0])))))
        return out;

    std::vector<std::string> tok = SplitWs(clean);
    if (tok.empty()) return out;

    std::string modeWord = ToUpper(tok[0]);
    std::string friendly;
    std::string rest;

    if (!LookupMode(modeWord, friendly))
    {
        std::string glued;
        if (!SplitGluedMode(tok[0], modeWord, glued) || !LookupMode(modeWord, friendly))
            return out;
        rest = glued;
        for (size_t i = 1; i < tok.size(); ++i)
        {
            if (!rest.empty()) rest += " ";
            rest += tok[i];
        }
    }
    else
    {
        if (tok.size() < 2)
            return out;   // mode word with no value
        for (size_t i = 1; i < tok.size(); ++i)
        {
            if (!rest.empty()) rest += " ";
            rest += tok[i];
        }
    }

    out.valid    = true;
    out.modeCode = modeWord;
    out.modeName = friendly;
    ParseValueAndUnits(modeWord, rest, out);
    return out;
}
