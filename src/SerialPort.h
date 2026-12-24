#pragma once
// ============================================================
//  Protek506Logger — SerialPort.h
//  Thin cross-platform serial port wrapper (no external libs).
//  Windows  : Win32 HANDLE / CreateFile
//  POSIX    : POSIX termios (macOS + Linux)
// ============================================================
#include <cstdint>
#include <string>
#include <vector>

struct PortInfo
{
    std::string device;       // e.g. "COM3" or "/dev/ttyUSB0"
    std::string description;
    std::string manufacturer;
};

class SerialPort
{
public:
    SerialPort();
    ~SerialPort();

    SerialPort(const SerialPort&) = delete;
    SerialPort& operator=(const SerialPort&) = delete;

    static std::vector<PortInfo> ListPorts();

    bool Open(const std::string& device,
              int    baudRate    = 1200,
              int    dataBits    = 7,
              int    stopBits    = 2,
              char   parity      = 'N',
              int    timeoutMs   = 12000);
    void Close();
    bool IsOpen() const;

    int  Write(const uint8_t* data, int len);
    int  WriteByte(uint8_t b);

    int  Read(uint8_t* buf, int maxLen);

    // Read until terminator, frame timeout, disconnect, or interrupt.
    // Incomplete frames stay in an internal buffer so a timeout mid-line
    // cannot corrupt the next frame.  Returns the line without the
    // terminator, or empty on timeout / interrupt / error.
    std::string ReadLine(uint8_t terminator = '\r', int maxBytes = 256);

    // Unblock a thread waiting in ReadLine() so shutdown is prompt.
    void Interrupt();

    std::string LastError() const { return m_lastError; }
    void ClearError() { m_lastError.clear(); }

    bool TimedOut() const { return m_timedOut; }
    bool Interrupted() const { return m_interrupted; }
    bool HasPendingBytes() const { return !m_rxBuffer.empty(); }

private:
    void SetError(const std::string& msg);
    void ResetIoState();

    int   m_timeoutMs;
#ifdef _WIN32
    void* m_handle;
#else
    int   m_fd;
    int   m_wakeRd;
    int   m_wakeWr;
#endif
    std::string m_lastError;
    std::string m_rxBuffer;
    bool        m_open;
    bool        m_timedOut;
    bool        m_interrupted;
};
