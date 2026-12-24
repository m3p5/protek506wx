// ============================================================
//  Protek506Logger — CsvLogger.cpp
// ============================================================
#include "CsvLogger.h"

#include <exception>
#include <filesystem>
#include <system_error>

namespace fs = std::filesystem;

static fs::path Utf8Path(const std::string& utf8)
{
#if defined(_WIN32)
    return fs::u8path(utf8);
#else
    return fs::path(utf8);
#endif
}

CsvLogger::CsvLogger() : m_rowCount(0), m_writeOk(true) {}
CsvLogger::~CsvLogger() { Close(); }

bool CsvLogger::Open(const std::string& filePath)
{
    Close();
    m_filePath = filePath;
    m_rowCount = 0;
    m_writeOk  = true;
    m_lastError.clear();

    fs::path path;
    try
    {
        path = Utf8Path(filePath);
    }
    catch (const std::exception& ex)
    {
        m_lastError = std::string("Invalid log path: ") + ex.what();
        m_writeOk   = false;
        return false;
    }
    std::error_code ec;
    const bool exists = fs::exists(path, ec);
    const auto size   = exists ? fs::file_size(path, ec) : 0;
    const bool needHeader = !exists || ec || size == 0;

    bool needsLeadingNewline = false;
    if (!needHeader)
    {
        std::ifstream in(path, std::ios::binary);
        if (in)
        {
            in.seekg(-1, std::ios::end);
            char last = '\0';
            if (in.get(last) && last != '\n')
                needsLeadingNewline = true;
        }
    }

    m_file.open(path, std::ios::binary | std::ios::app);
    if (!m_file.is_open())
    {
        m_lastError = "Cannot open file: " + filePath;
        m_writeOk   = false;
        return false;
    }

    if (needHeader)
    {
        // UTF-8 BOM so Excel on Windows shows ° and Ω correctly.
        const unsigned char bom[] = { 0xEF, 0xBB, 0xBF };
        m_file.write(reinterpret_cast<const char*>(bom), 3);
        m_file << "date,time,mode,reading,units,raw\n";
    }
    else if (needsLeadingNewline)
    {
        m_file << "\n";
    }

    m_file.flush();
    if (m_file.fail())
    {
        m_lastError = "Write error on header flush (disk full?)";
        m_writeOk   = false;
        m_file.close();
        return false;
    }
    return true;
}

void CsvLogger::Close()
{
    if (m_file.is_open())
        m_file.close();
}

bool CsvLogger::IsOpen() const
{
    return m_file.is_open();
}

bool CsvLogger::Write(const std::string& date,
                      const std::string& time,
                      const std::string& mode,
                      const std::string& reading,
                      const std::string& units,
                      const std::string& rawLine)
{
    if (!m_file.is_open())
    {
        m_lastError = "Log file is not open";
        m_writeOk   = false;
        return false;
    }

    m_file << Escape(date)    << ","
           << Escape(time)    << ","
           << Escape(mode)    << ","
           << Escape(reading) << ","
           << Escape(units)   << ","
           << Escape(rawLine) << "\n";
    m_file.flush();

    if (m_file.fail())
    {
        m_lastError = "Write error (disk full or I/O error)";
        m_writeOk   = false;
        m_file.close();
        return false;
    }

    ++m_rowCount;
    return true;
}

std::string CsvLogger::Escape(const std::string& field)
{
    bool needsQuote = (field.find(',')  != std::string::npos ||
                       field.find('"')  != std::string::npos ||
                       field.find('\n') != std::string::npos ||
                       field.find('\r') != std::string::npos);
    if (!needsQuote) return field;

    std::string out = "\"";
    for (char c : field)
    {
        if (c == '"') out += "\"\"";
        else          out += c;
    }
    out += "\"";
    return out;
}
