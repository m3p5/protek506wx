#pragma once
// ============================================================
//  Protek506Logger — DmmParser.h
//  Parses raw ASCII lines from the Protek 506.
//
//  Protocol (manual section 7, "DATA FORMAT", page 45):
//
//  The meter sends a plain ASCII line terminated by CR (0x0D)
//  in response to each LF (0x0A) trigger from the host.
//
//  Line format:
//    <MODE_WORD> <SP> <VALUE> [<SP> <UNITS>] <CR>
//
//  MODE_WORD is a multi-character ASCII token (always uppercase):
//    DC    DC voltage or current
//    AC    AC voltage or current
//    RES   Resistance
//    BUZ   Continuity (buzzer)
//    DIO   Diode test (manual table; some firmware reports "DIOD")
//    LOG   Logic level
//    FR    Frequency
//    CAP   Capacitance
//    IND   Inductance
//    TEMP  Temperature
//
//  VALUE is a numeric string (e.g. "3.999", "-0.001") or a
//  special token.  The manual documents overload as "0L"
//  (digit zero + L).  Other tokens: "SHORT", "OPEN", "HIGH",
//  "LOW", "GOOD", "UNDET".
//
//  UNITS examples from the table: "V", "mV", "uA", "mA", "A",
//  "OHM", "MOHM", "MHz", "kHz", "uF", "H", "^C".
//
//  Serial settings: 1200 baud, 7 data bits, 2 stop bits, no parity.
// ============================================================
#include <string>

enum class DmmValueKind
{
    Unknown = 0,
    Numeric,
    Overload,
    Open,
    Short,
    Good,
    LogicHigh,
    LogicLow,
    LogicUndef
};

struct DmmReading
{
    bool         valid          = false;
    std::string  modeCode;       // full mode word as sent, e.g. "DC", "RES", "TEMP"
    std::string  modeName;       // friendly display name, e.g. "DC", "FREQ", "TEMP"
    std::string  rawValue;       // e.g. "3.141", "OL", "High", "----"
    std::string  units;          // e.g. "V", "kΩ", "°C"  (UTF-8)
    std::string  rawLine;        // original line for logging/debug
    DmmValueKind valueKind      = DmmValueKind::Unknown;
    bool         hasNumericValue = false;
    double       numericValue   = 0.0;
    bool         isOverload     = false;
    bool         isOpen         = false;
    bool         isShort        = false;
    bool         isLogicHigh    = false;
    bool         isLogicLow     = false;
    bool         isLogicUndef   = false;

    bool IsSpecial() const
    {
        return valueKind != DmmValueKind::Numeric &&
               valueKind != DmmValueKind::Unknown;
    }
};

class DmmParser
{
public:
    DmmParser();

    // Parse a raw line (CR terminator already stripped) from the meter.
    // Returns a DmmReading; check .valid before using.
    DmmReading Parse(const std::string& line);

    // Returns true if the first byte of the line could begin a valid
    // mode word.  Used as a cheap pre-filter before full parsing.
    static bool IsKnownModeCode(char c);

    // Strict numeric parse: optional sign, digits, optional fractional part.
    // Rejects partial strings such as "12abc" or "1.2.3".
    static bool ParseStrictNumber(const std::string& text, double& out);

private:
    void ParseValueAndUnits(const std::string& modeWord,
                            const std::string& rest,
                            DmmReading& out) const;
};
