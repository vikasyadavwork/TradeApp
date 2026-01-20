#include "HttpClient.h"
#include <windows.h>
#include <winhttp.h>
#include <stdexcept>
#include <vector>

#pragma comment(lib, "winhttp.lib")

namespace
{
    std::wstring widen(const std::string& value)
    {
        if (value.empty()) return {};
        int size = MultiByteToWideChar(CP_UTF8, 0, value.c_str(),
            static_cast<int>(value.size()), nullptr, 0);
        std::wstring result(size, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, value.c_str(),
            static_cast<int>(value.size()), result.data(), size);
        return result;
    }

    std::string request(const std::string& method,
        const std::string& url,
        const std::string& body,
        const std::string& token)
    {
        const std::wstring wideUrl = widen(url);
        URL_COMPONENTS parts{};
        parts.dwStructSize = sizeof(parts);
        parts.dwSchemeLength = static_cast<DWORD>(-1);
        parts.dwHostNameLength = static_cast<DWORD>(-1);
        parts.dwUrlPathLength = static_cast<DWORD>(-1);
        parts.dwExtraInfoLength = static_cast<DWORD>(-1);

        if (!WinHttpCrackUrl(wideUrl.c_str(), 0, 0, &parts))
            throw std::runtime_error("Invalid API URL");

        std::wstring host(parts.lpszHostName, parts.dwHostNameLength);
        std::wstring path(parts.lpszUrlPath, parts.dwUrlPathLength);
        if (parts.dwExtraInfoLength)
            path.append(parts.lpszExtraInfo, parts.dwExtraInfoLength);

        HINTERNET session = WinHttpOpen(L"TradeApp/1.0",
            WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
            WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!session) throw std::runtime_error("Unable to open HTTPS session");

        WinHttpSetTimeouts(session, 5000, 5000, 10000, 15000);
        HINTERNET connection = WinHttpConnect(session, host.c_str(),
            parts.nPort, 0);
        if (!connection)
        {
            WinHttpCloseHandle(session);
            throw std::runtime_error("Unable to connect to API host");
        }

        const std::wstring wideMethod = widen(method);
        DWORD flags = parts.nScheme == INTERNET_SCHEME_HTTPS
            ? WINHTTP_FLAG_SECURE : 0;
        HINTERNET handle = WinHttpOpenRequest(connection, wideMethod.c_str(),
            path.c_str(), nullptr, WINHTTP_NO_REFERER,
            WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
        if (!handle)
        {
            WinHttpCloseHandle(connection);
            WinHttpCloseHandle(session);
            throw std::runtime_error("Unable to create API request");
        }

        std::wstring headers = L"Accept: application/json\r\n"
            L"X-API-VERSION: 1.0\r\nAuthorization: Bearer " + widen(token) + L"\r\n";
        if (method == "POST") headers += L"Content-Type: application/json\r\n";

        BOOL sent = WinHttpSendRequest(handle, headers.c_str(),
            static_cast<DWORD>(-1), body.empty() ? WINHTTP_NO_REQUEST_DATA
            : const_cast<char*>(body.data()), static_cast<DWORD>(body.size()),
            static_cast<DWORD>(body.size()), 0);
        if (!sent || !WinHttpReceiveResponse(handle, nullptr))
        {
            WinHttpCloseHandle(handle);
            WinHttpCloseHandle(connection);
            WinHttpCloseHandle(session);
            throw std::runtime_error("API request failed before receiving a response");
        }

        DWORD status = 0;
        DWORD statusSize = sizeof(status);
        WinHttpQueryHeaders(handle, WINHTTP_QUERY_STATUS_CODE |
            WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
            &status, &statusSize, WINHTTP_NO_HEADER_INDEX);

        std::string response;
        for (;;)
        {
            DWORD available = 0;
            if (!WinHttpQueryDataAvailable(handle, &available) || available == 0)
                break;
            std::vector<char> buffer(available);
            DWORD read = 0;
            if (!WinHttpReadData(handle, buffer.data(), available, &read))
                break;
            response.append(buffer.data(), read);
        }

        WinHttpCloseHandle(handle);
        WinHttpCloseHandle(connection);
        WinHttpCloseHandle(session);

        if (status < 200 || status >= 300)
            throw std::runtime_error("Groww API returned HTTP " +
                std::to_string(status));
        return response;
    }
}

std::string HttpClient::GET(const std::string& url, const std::string& token)
{
    return request("GET", url, "", token);
}

std::string HttpClient::POST(const std::string& url,
    const std::string& body,
    const std::string& token)
{
    return request("POST", url, body, token);
}
