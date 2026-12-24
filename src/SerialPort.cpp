// ============================================================
//  Protek506Logger — SerialPort.cpp
//  Cross-platform RS-232 implementation.
//  Protek 506 spec:
//      1200 baud, 7 data bits, 2 stop bits, no parity
// ============================================================
#include "SerialPort.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <fstream>
#include <sstream>

namespace {

std::string TrimCopy(std::string s)
{
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ' || s.back() == '\t'))
        s.pop_back();
    size_t i = 0;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t'))
        ++i;
    return s.substr(i);
}

std::string ReadFileTrim(const std::string& path)
{
    std::ifstream f(path);
    if (!f) return "";
    std::string line;
    std::getline(f, line);
    return TrimCopy(line);
}

int RemainingMs(const std::chrono::steady_clock::time_point& deadline)
{
    const auto now = std::chrono::steady_clock::now();
    if (now >= deadline) return 0;
    return static_cast<int>(
        std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count());
}

} // namespace

#ifdef _WIN32
// ========================= WINDOWS ==============================
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <setupapi.h>
#include <devguid.h>
#pragma comment(lib, "setupapi.lib")

SerialPort::SerialPort()
    : m_timeoutMs(12000)
    , m_handle(INVALID_HANDLE_VALUE)
    , m_open(false)
    , m_timedOut(false)
    , m_interrupted(false)
{
}

SerialPort::~SerialPort() { Close(); }

std::vector<PortInfo> SerialPort::ListPorts()
{
    std::vector<PortInfo> result;

    HDEVINFO hDevInfo = SetupDiGetClassDevs(
        &GUID_DEVCLASS_PORTS, nullptr, nullptr, DIGCF_PRESENT);
    if (hDevInfo == INVALID_HANDLE_VALUE)
        return result;

    SP_DEVINFO_DATA devInfoData;
    devInfoData.cbSize = sizeof(SP_DEVINFO_DATA);

    for (DWORD i = 0; SetupDiEnumDeviceInfo(hDevInfo, i, &devInfoData); ++i)
    {
        char portName[256] = {};
        char desc[256] = {};
        char mfg[256] = {};

        SetupDiGetDeviceRegistryPropertyA(hDevInfo, &devInfoData,
            SPDRP_FRIENDLYNAME, nullptr, (PBYTE)desc, sizeof(desc), nullptr);
        SetupDiGetDeviceRegistryPropertyA(hDevInfo, &devInfoData,
            SPDRP_MFG, nullptr, (PBYTE)mfg, sizeof(mfg), nullptr);

        HKEY hKey = SetupDiOpenDevRegKey(hDevInfo, &devInfoData,
            DICS_FLAG_GLOBAL, 0, DIREG_DEV, KEY_READ);
        if (hKey != INVALID_HANDLE_VALUE)
        {
            DWORD size = sizeof(portName);
            RegQueryValueExA(hKey, "PortName", nullptr, nullptr,
                (LPBYTE)portName, &size);
            RegCloseKey(hKey);
        }

        // GUID_DEVCLASS_PORTS also enumerates LPT devices.
        if (portName[0] != '\0' &&
            (strncmp(portName, "COM", 3) == 0 || strncmp(portName, "com", 3) == 0))
        {
            PortInfo pi;
            pi.device = portName;
            pi.description = desc;
            pi.manufacturer = mfg;
            result.push_back(pi);
        }
    }
    SetupDiDestroyDeviceInfoList(hDevInfo);

    std::sort(result.begin(), result.end(),
        [](const PortInfo& a, const PortInfo& b){ return a.device < b.device; });
    return result;
}

bool SerialPort::Open(const std::string& device, int baudRate,
                      int dataBits, int stopBits, char parity, int timeoutMs)
{
    Close();
    m_timeoutMs = timeoutMs > 0 ? timeoutMs : 12000;

    std::string path = "\\\\.\\" + device;
    m_handle = CreateFileA(path.c_str(),
                           GENERIC_READ | GENERIC_WRITE,
                           0, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr);

    if (m_handle == INVALID_HANDLE_VALUE)
    {
        SetError("CreateFile failed: error " + std::to_string(GetLastError()));
        return false;
    }

    DCB dcb = {};
    dcb.DCBlength = sizeof(DCB);
    if (!GetCommState(m_handle, &dcb))
    {
        SetError("GetCommState failed");
        Close();
        return false;
    }

    dcb.BaudRate = baudRate;
    dcb.ByteSize = static_cast<BYTE>(dataBits);
    dcb.StopBits = (stopBits == 2) ? TWOSTOPBITS : ONESTOPBIT;
    dcb.Parity   = (parity == 'E') ? EVENPARITY :
                   (parity == 'O') ? ODDPARITY : NOPARITY;
    dcb.fParity  = (parity != 'N') ? TRUE : FALSE;
    dcb.fBinary  = TRUE;
    dcb.fOutxCtsFlow = FALSE;
    dcb.fOutxDsrFlow = FALSE;
    dcb.fDtrControl  = DTR_CONTROL_ENABLE;
    dcb.fRtsControl  = RTS_CONTROL_ENABLE;

    if (!SetCommState(m_handle, &dcb))
    {
        SetError("SetCommState failed");
        Close();
        return false;
    }

    // Short slice timeouts: ReadLine() enforces the overall frame deadline
    // itself so a slow byte cannot reset a fresh 1 s wait on every character.
    COMMTIMEOUTS ct = {};
    ct.ReadIntervalTimeout         = 50;
    ct.ReadTotalTimeoutMultiplier  = 0;
    ct.ReadTotalTimeoutConstant    = 50;
    ct.WriteTotalTimeoutMultiplier = 0;
    ct.WriteTotalTimeoutConstant   = timeoutMs > 0 ? timeoutMs : 12000;
    if (!SetCommTimeouts(m_handle, &ct))
    {
        SetError("SetCommTimeouts failed");
        Close();
        return false;
    }

    PurgeComm(m_handle, PURGE_RXCLEAR | PURGE_TXCLEAR);
    m_open = true;
    ResetIoState();
    return true;
}

void SerialPort::Close()
{
    // Close whenever the handle is valid.  A failed GetCommState/SetCommState
    // used to leak the handle because m_open was still false.
    if (m_handle != INVALID_HANDLE_VALUE)
    {
        CloseHandle(static_cast<HANDLE>(m_handle));
        m_handle = INVALID_HANDLE_VALUE;
    }
    m_open = false;
    m_rxBuffer.clear();
}

bool SerialPort::IsOpen() const { return m_open; }

void SerialPort::Interrupt()
{
    m_interrupted = true;
    if (m_handle != INVALID_HANDLE_VALUE)
        CancelIoEx(static_cast<HANDLE>(m_handle), nullptr);
}

int SerialPort::Write(const uint8_t* data, int len)
{
    if (!m_open) return -1;
    DWORD written = 0;
    if (!WriteFile(static_cast<HANDLE>(m_handle), data, static_cast<DWORD>(len),
                   &written, nullptr))
    {
        SetError("WriteFile failed");
        return -1;
    }
    return static_cast<int>(written);
}

int SerialPort::WriteByte(uint8_t b)
{
    return Write(&b, 1);
}

int SerialPort::Read(uint8_t* buf, int maxLen)
{
    if (!m_open) return -1;
    DWORD got = 0;
    if (!ReadFile(static_cast<HANDLE>(m_handle), buf, static_cast<DWORD>(maxLen),
                  &got, nullptr))
    {
        const DWORD err = GetLastError();
        if (err == ERROR_OPERATION_ABORTED)
        {
            m_interrupted = true;
            return 0;
        }
        SetError("ReadFile failed");
        return -1;
    }
    return static_cast<int>(got);
}

std::string SerialPort::ReadLine(uint8_t terminator, int maxBytes)
{
    ResetIoState();
    if (!m_open)
    {
        SetError("port is not open");
        return "";
    }

    const auto deadline = std::chrono::steady_clock::now() +
                          std::chrono::milliseconds(m_timeoutMs);

    while (static_cast<int>(m_rxBuffer.size()) < maxBytes)
    {
        const size_t termPos = m_rxBuffer.find(static_cast<char>(terminator));
        if (termPos != std::string::npos)
        {
            std::string line = m_rxBuffer.substr(0, termPos);
            m_rxBuffer.erase(0, termPos + 1);
            return line;
        }

        if (m_interrupted)
            return "";

        if (RemainingMs(deadline) <= 0)
        {
            m_timedOut = true;
            return "";
        }

        uint8_t ch = 0;
        int n = Read(&ch, 1);
        if (n < 0)
            return "";
        if (n == 0)
            continue;
        m_rxBuffer.push_back(static_cast<char>(ch));
    }

    SetError("serial frame exceeded maximum length");
    m_rxBuffer.clear();
    return "";
}

void SerialPort::SetError(const std::string& msg) { m_lastError = msg; }

void SerialPort::ResetIoState()
{
    m_lastError.clear();
    m_timedOut = false;
    m_interrupted = false;
}

#else
// ========================= POSIX (macOS / Linux) ================
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

#ifdef __APPLE__
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/serial/IOSerialKeys.h>
#include <sys/param.h>
#endif

#ifndef TIOCEXCL
#define TIOCEXCL 0x540C
#endif

SerialPort::SerialPort()
    : m_timeoutMs(12000)
    , m_fd(-1)
    , m_wakeRd(-1)
    , m_wakeWr(-1)
    , m_open(false)
    , m_timedOut(false)
    , m_interrupted(false)
{
}

SerialPort::~SerialPort() { Close(); }

static bool LinuxSerialPresent(const std::string& name)
{
    if (name.rfind("ttyS", 0) != 0)
        return true;

    // type 0 = PORT_UNKNOWN: the kernel created a placeholder node with no UART.
    const std::string typePath = std::string("/sys/class/tty/") + name + "/type";
    const std::string type = ReadFileTrim(typePath);
    if (type.empty())
        return false;
    return type != "0";
}

static void FillLinuxUsbIds(const std::string& name, PortInfo& pi)
{
    const std::string base = std::string("/sys/class/tty/") + name + "/device";
    const char* productRels[] = { "/../product", "/../../product", "/../../../product", nullptr };
    const char* mfgRels[]     = { "/../manufacturer", "/../../manufacturer", "/../../../manufacturer", nullptr };

    for (int i = 0; productRels[i]; ++i)
    {
        std::string product = ReadFileTrim(base + productRels[i]);
        if (!product.empty())
        {
            pi.description = product;
            break;
        }
    }
    for (int i = 0; mfgRels[i]; ++i)
    {
        std::string mfg = ReadFileTrim(base + mfgRels[i]);
        if (!mfg.empty())
        {
            pi.manufacturer = mfg;
            break;
        }
    }
    if (pi.description.empty())
        pi.description = name;
}

std::vector<PortInfo> SerialPort::ListPorts()
{
    std::vector<PortInfo> result;

#ifdef __APPLE__
    CFMutableDictionaryRef matchDict = IOServiceMatching(kIOSerialBSDServiceValue);
    if (!matchDict) return result;

    CFDictionarySetValue(matchDict, CFSTR(kIOSerialBSDTypeKey), CFSTR(kIOSerialBSDAllTypes));

    io_iterator_t iter = 0;
    kern_return_t kr = IOServiceGetMatchingServices(kIOMainPortDefault, matchDict, &iter);
    if (kr != KERN_SUCCESS) return result;

    io_object_t obj;
    while ((obj = IOIteratorNext(iter)) != 0)
    {
        auto getCFStr = [&](CFStringRef key) -> std::string {
            CFTypeRef val = IORegistryEntryCreateCFProperty(obj, key, kCFAllocatorDefault, 0);
            if (!val)
            {
                // Walk parents for USB product / vendor strings.
                io_registry_entry_t parent = 0;
                if (IORegistryEntryGetParentEntry(obj, kIOServicePlane, &parent) == KERN_SUCCESS)
                {
                    val = IORegistryEntrySearchCFProperty(
                        parent, kIOServicePlane, key,
                        kCFAllocatorDefault,
                        kIORegistryIterateRecursively | kIORegistryIterateParents);
                    IOObjectRelease(parent);
                }
            }
            if (!val) return "";
            char buf[512] = {};
            if (CFGetTypeID(val) == CFStringGetTypeID())
                CFStringGetCString((CFStringRef)val, buf, sizeof(buf), kCFStringEncodingUTF8);
            CFRelease(val);
            return buf;
        };

        PortInfo pi;
        pi.device = getCFStr(CFSTR(kIOCalloutDeviceKey));
        pi.description = getCFStr(CFSTR("USB Product Name"));
        if (pi.description.empty())
            pi.description = getCFStr(CFSTR(kIOTTYDeviceKey));
        pi.manufacturer = getCFStr(CFSTR("USB Vendor Name"));
        if (!pi.device.empty())
            result.push_back(pi);

        IOObjectRelease(obj);
    }
    IOObjectRelease(iter);

#else
    static const char* prefixes[] = { "ttyUSB", "ttyACM", "ttyS", nullptr };
    DIR* dir = opendir("/dev");
    if (!dir) return result;

    struct dirent* ent;
    while ((ent = readdir(dir)) != nullptr)
    {
        std::string name = ent->d_name;
        for (int i = 0; prefixes[i]; ++i)
        {
            const size_t plen = std::strlen(prefixes[i]);
            if (name.size() > plen && name.compare(0, plen, prefixes[i]) == 0)
            {
                if (!LinuxSerialPresent(name))
                    break;

                PortInfo pi;
                pi.device = std::string("/dev/") + name;
                FillLinuxUsbIds(name, pi);
                result.push_back(pi);
                break;
            }
        }
    }
    closedir(dir);
#endif

    std::sort(result.begin(), result.end(),
        [](const PortInfo& a, const PortInfo& b){ return a.device < b.device; });
    return result;
}

static speed_t BaudToSpeed(int baud)
{
    switch (baud)
    {
        case 1200:   return B1200;
        case 2400:   return B2400;
        case 4800:   return B4800;
        case 9600:   return B9600;
        case 19200:  return B19200;
        case 38400:  return B38400;
        case 57600:  return B57600;
        case 115200: return B115200;
        default:     return B1200;
    }
}

bool SerialPort::Open(const std::string& device, int baudRate,
                      int dataBits, int stopBits, char parity, int timeoutMs)
{
    Close();
    m_timeoutMs = timeoutMs > 0 ? timeoutMs : 12000;

    m_fd = ::open(device.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (m_fd < 0)
    {
        SetError(std::string("open() failed: ") + strerror(errno));
        return false;
    }

    if (::ioctl(m_fd, TIOCEXCL) != 0)
    {
        SetError(std::string("TIOCEXCL failed: ") + strerror(errno));
        Close();
        return false;
    }

    int flags = fcntl(m_fd, F_GETFL, 0);
    fcntl(m_fd, F_SETFL, flags & ~O_NONBLOCK);

    struct termios tty = {};
    if (tcgetattr(m_fd, &tty) != 0)
    {
        SetError(std::string("tcgetattr failed: ") + strerror(errno));
        Close();
        return false;
    }

    speed_t spd = BaudToSpeed(baudRate);
    cfsetispeed(&tty, spd);
    cfsetospeed(&tty, spd);

    tty.c_cflag |= (CLOCAL | CREAD);
    tty.c_cflag &= ~CSIZE;
    switch (dataBits)
    {
        case 5: tty.c_cflag |= CS5; break;
        case 6: tty.c_cflag |= CS6; break;
        case 7: tty.c_cflag |= CS7; break;
        default:tty.c_cflag |= CS8; break;
    }

    if (stopBits == 2) tty.c_cflag |= CSTOPB;
    else               tty.c_cflag &= ~CSTOPB;

    if (parity == 'E')
    {
        tty.c_cflag |= PARENB;
        tty.c_cflag &= ~PARODD;
        tty.c_iflag |= INPCK;
    }
    else if (parity == 'O')
    {
        tty.c_cflag |= PARENB;
        tty.c_cflag |= PARODD;
        tty.c_iflag |= INPCK;
    }
    else
    {
        tty.c_cflag &= ~PARENB;
        tty.c_iflag &= ~INPCK;
    }

    tty.c_lflag &= ~(ICANON | ECHO | ECHOE | ISIG);
    tty.c_iflag &= ~(IXON | IXOFF | IXANY);
    tty.c_iflag &= ~(IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR | ICRNL);
    tty.c_oflag &= ~OPOST;
    tty.c_cflag &= ~CRTSCTS;

    tty.c_cc[VMIN]  = 0;
    tty.c_cc[VTIME] = 0;

    if (tcsetattr(m_fd, TCSANOW, &tty) != 0)
    {
        SetError(std::string("tcsetattr failed: ") + strerror(errno));
        Close();
        return false;
    }

    int pipefd[2] = { -1, -1 };
    if (::pipe(pipefd) != 0)
    {
        SetError(std::string("pipe() failed: ") + strerror(errno));
        Close();
        return false;
    }
    m_wakeRd = pipefd[0];
    m_wakeWr = pipefd[1];
    fcntl(m_wakeRd, F_SETFL, O_NONBLOCK);
    fcntl(m_wakeWr, F_SETFL, O_NONBLOCK);

    tcflush(m_fd, TCIOFLUSH);
    m_open = true;
    ResetIoState();
    return true;
}

void SerialPort::Close()
{
    if (m_fd >= 0)
    {
        ::ioctl(m_fd, TIOCNXCL);
        ::close(m_fd);
        m_fd = -1;
    }
    if (m_wakeRd >= 0) { ::close(m_wakeRd); m_wakeRd = -1; }
    if (m_wakeWr >= 0) { ::close(m_wakeWr); m_wakeWr = -1; }
    m_open = false;
    m_rxBuffer.clear();
}

bool SerialPort::IsOpen() const { return m_open; }

void SerialPort::Interrupt()
{
    m_interrupted = true;
    if (m_wakeWr >= 0)
    {
        const char b = 1;
        const ssize_t n = ::write(m_wakeWr, &b, 1);
        (void)n;
    }
}

int SerialPort::Write(const uint8_t* data, int len)
{
    if (!m_open || m_fd < 0) return -1;

    ssize_t n = ::write(m_fd, data, static_cast<size_t>(len));
    if (n < 0)
    {
        SetError(std::string("write() failed: ") + strerror(errno));
        return -1;
    }
    return static_cast<int>(n);
}

int SerialPort::WriteByte(uint8_t b)
{
    return Write(&b, 1);
}

int SerialPort::Read(uint8_t* buf, int maxLen)
{
    if (!m_open || m_fd < 0) return -1;
    ssize_t n = ::read(m_fd, buf, static_cast<size_t>(maxLen));
    if (n < 0)
    {
        if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
            return 0;
        SetError(std::string("read() failed: ") + strerror(errno));
        return -1;
    }
    if (n == 0)
    {
        // VMIN=0 can return 0 without a hangup.  Callers that need a
        // disconnect decision should use ReadLine(), which checks poll().
        return 0;
    }
    return static_cast<int>(n);
}

std::string SerialPort::ReadLine(uint8_t terminator, int maxBytes)
{
    ResetIoState();
    if (!m_open || m_fd < 0)
    {
        SetError("port is not open");
        return "";
    }

    const auto deadline = std::chrono::steady_clock::now() +
                          std::chrono::milliseconds(m_timeoutMs);

    while (static_cast<int>(m_rxBuffer.size()) < maxBytes)
    {
        const size_t termPos = m_rxBuffer.find(static_cast<char>(terminator));
        if (termPos != std::string::npos)
        {
            std::string line = m_rxBuffer.substr(0, termPos);
            m_rxBuffer.erase(0, termPos + 1);
            // Drop a trailing LF if a USB adapter expanded CR.
            if (!line.empty() && line.back() == '\n')
                line.pop_back();
            return line;
        }

        const int remain = RemainingMs(deadline);
        if (remain <= 0)
        {
            m_timedOut = true;
            return "";
        }

        struct pollfd fds[2];
        fds[0].fd = m_fd;
        fds[0].events = POLLIN;
        fds[0].revents = 0;
        fds[1].fd = m_wakeRd;
        fds[1].events = POLLIN;
        fds[1].revents = 0;

        int ready = ::poll(fds, (m_wakeRd >= 0) ? 2 : 1, remain);
        if (ready < 0)
        {
            if (errno == EINTR) continue;
            SetError(std::string("poll() failed: ") + strerror(errno));
            return "";
        }
        if (ready == 0)
        {
            m_timedOut = true;
            return "";
        }

        if (m_wakeRd >= 0 && (fds[1].revents & POLLIN))
        {
            char drain[32];
            while (::read(m_wakeRd, drain, sizeof(drain)) > 0) {}
            m_interrupted = true;
            return "";
        }

        if (fds[0].revents & (POLLERR | POLLNVAL))
        {
            SetError("serial device disconnected");
            return "";
        }

        // POLLHUP can arrive with a last readable byte still queued.
        // Drain POLLIN first.  A hangup with no data is treated as a
        // timeout: some macOS USB-serial drivers report POLLHUP spuriously,
        // and a real unplug is caught on the next write() or POLLERR.
        if ((fds[0].revents & POLLHUP) && !(fds[0].revents & POLLIN))
        {
            m_timedOut = true;
            return "";
        }

        if (fds[0].revents & POLLIN)
        {
            uint8_t ch = 0;
            ssize_t n = ::read(m_fd, &ch, 1);
            if (n < 0)
            {
                if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)
                    continue;
                SetError(std::string("read() failed: ") + strerror(errno));
                return "";
            }
            if (n == 0)
            {
                // VMIN=0/VTIME=0 makes read() return 0 when no byte is ready.
                // That is not a disconnect by itself.  Only treat hangup/error
                // as a lost device; otherwise keep waiting until the deadline.
                struct pollfd check;
                check.fd = m_fd;
                check.events = POLLIN | POLLERR | POLLHUP;
                check.revents = 0;
                const int pr = ::poll(&check, 1, 0);
                if (pr > 0 && (check.revents & (POLLERR | POLLNVAL)))
                {
                    SetError("serial device disconnected");
                    return "";
                }
                if (pr > 0 && (check.revents & POLLHUP))
                {
                    m_timedOut = true;
                    return "";
                }
                continue;
            }
            if (ch == '\n' && terminator == '\r')
                continue;
            m_rxBuffer.push_back(static_cast<char>(ch));
        }
    }

    SetError("serial frame exceeded maximum length");
    m_rxBuffer.clear();
    return "";
}

void SerialPort::SetError(const std::string& msg) { m_lastError = msg; }

void SerialPort::ResetIoState()
{
    m_lastError.clear();
    m_timedOut = false;
    m_interrupted = false;
}

#endif // _WIN32
