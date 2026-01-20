#pragma once
#include <string>


class HttpClient
{
public:
	HttpClient();
	~HttpClient();
	static std::string GET(const std::string& url, const std::string& token);
	static std::string POST(const std::string& url, const std::string& body, const std::string& token);
};

