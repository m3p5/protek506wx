#pragma once
// ============================================================
//  Protek506Logger — CsvLogger.h
//  Writes DMM readings to a CSV file.
//  Header is written only when the file is new/empty.
//  Columns: date, time, mode, reading, units, raw
// ============================================================
#include <fstream>
#include <string>

class CsvLogger
{
public:
    CsvLogger();
    ~CsvLogger();

    bool Open(const std::string& filePath);
    void Close();
    bool IsOpen() const;

    // Returns false if the row could not be written.
    bool Write(const std::string& date,
               const std::string& time,
               const std::string& mode,
               const std::string& reading,
               const std::string& units,
               const std::string& rawLine = "");

    bool WriteOk() const { return m_writeOk; }

    std::string FilePath()  const { return m_filePath; }
    std::string LastError() const { return m_lastError; }
    long        RowCount()  const { return m_rowCount; }

private:
    std::ofstream m_file;
    std::string   m_filePath;
    std::string   m_lastError;
    long          m_rowCount;
    bool          m_writeOk;

    static std::string Escape(const std::string& field);
};
