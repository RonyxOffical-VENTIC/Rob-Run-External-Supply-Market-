#pragma once
#include <windows.h>
#include <wincrypt.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

// "Remember me" state, kept in the user's local app data. Line one is the login,
// line two is the password sealed with DPAPI (CryptProtectData), hex encoded. The
// blob only opens for the same Windows user on the same machine, so the file is
// useless when copied elsewhere and the password never sits on disk in plain text.
namespace session
{
	inline std::filesystem::path file_path()
	{
		const wchar_t* base = _wgetenv(L"LOCALAPPDATA");

		std::error_code ec;
		std::filesystem::path dir = base ? std::filesystem::path(base) : std::filesystem::temp_directory_path(ec);

		return dir / L"RobRun" / L"session.txt";
	}

	namespace detail
	{
		inline constexpr size_t k_max_blob = 4096;

		inline std::string to_hex(const BYTE* data, DWORD size)
		{
			static const char digits[] = "0123456789ABCDEF";

			std::string out;
			out.reserve((size_t)size * 2);

			for (DWORD i = 0; i < size; i++)
			{
				out.push_back(digits[data[i] >> 4]);
				out.push_back(digits[data[i] & 0xF]);
			}

			return out;
		}

		inline int hex_value(char c)
		{
			if (c >= '0' && c <= '9') return c - '0';
			if (c >= 'A' && c <= 'F') return c - 'A' + 10;
			if (c >= 'a' && c <= 'f') return c - 'a' + 10;
			return -1;
		}

		inline bool from_hex(const std::string& text, std::vector<BYTE>& out)
		{
			out.clear();

			if (text.empty() || (text.size() % 2) != 0 || text.size() > k_max_blob * 2)
				return false;

			for (size_t i = 0; i < text.size(); i += 2)
			{
				const int hi = hex_value(text[i]);
				const int lo = hex_value(text[i + 1]);

				if (hi < 0 || lo < 0)
					return false;

				out.push_back((BYTE)((hi << 4) | lo));
			}

			return true;
		}

		inline bool seal(const char* plain, std::string& hex)
		{
			DATA_BLOB in{ (DWORD)std::strlen(plain), (BYTE*)plain };
			DATA_BLOB out{};

			if (!CryptProtectData(&in, L"RobRun", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out))
				return false;

			hex = to_hex(out.pbData, out.cbData);
			LocalFree(out.pbData);
			return true;
		}

		inline bool unseal(const std::string& hex, char* buffer, size_t capacity)
		{
			std::vector<BYTE> blob;
			if (!from_hex(hex, blob))
				return false;

			DATA_BLOB in{ (DWORD)blob.size(), blob.data() };
			DATA_BLOB out{};

			if (!CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out))
				return false;

			const bool fits = out.cbData < capacity;

			if (fits)
			{
				std::memcpy(buffer, out.pbData, out.cbData);
				buffer[out.cbData] = '\0';
			}

			SecureZeroMemory(out.pbData, out.cbData);
			LocalFree(out.pbData);
			return fits;
		}
	}

	inline void load(char* login, size_t login_capacity, char* password, size_t password_capacity, bool& remember)
	{
		remember = false;

		if (!login || login_capacity == 0 || !password || password_capacity == 0)
			return;

		std::ifstream file(file_path());
		if (!file)
			return;

		std::string line;
		if (!std::getline(file, line) || line.empty())
			return;

		if (line.size() >= login_capacity)
			line.resize(login_capacity - 1);

		std::memcpy(login, line.c_str(), line.size() + 1);
		remember = true;

		std::string sealed;
		if (std::getline(file, sealed) && !sealed.empty())
			detail::unseal(sealed, password, password_capacity);
	}

	inline void save(const char* login, const char* password)
	{
		if (!login || !password)
			return;

		std::string sealed;
		if (password[0] != '\0' && !detail::seal(password, sealed))
			return;

		const std::filesystem::path path = file_path();

		std::error_code ec;
		std::filesystem::create_directories(path.parent_path(), ec);
		if (ec)
			return;

		std::ofstream file(path, std::ios::trunc);
		if (!file)
			return;

		file << login << '\n' << sealed << '\n';
	}

	inline void clear()
	{
		std::error_code ec;
		std::filesystem::remove(file_path(), ec);
	}

	inline std::filesystem::path accounts_path()
	{
		return file_path().parent_path() / L"accounts.txt";
	}

	inline std::filesystem::path license_path()
	{
		return file_path().parent_path() / L"license.txt";
	}

	inline bool iequals(const std::string& a, const std::string& b)
	{
		if (a.size() != b.size())
			return false;
		for (size_t i = 0; i < a.size(); ++i)
			if (std::tolower((unsigned char)a[i]) != std::tolower((unsigned char)b[i]))
				return false;
		return true;
	}

	inline bool register_account(const char* login, const char* password, const char* repeat_password, std::string& error_out)
	{
		if (!login || !password || !repeat_password || !login[0] || !password[0] || !repeat_password[0])
		{
			error_out = "Please fill in all fields";
			return false;
		}
		std::string u(login);
		std::string p(password);
		if (u.size() < 3 || u.find('\t') != std::string::npos || u.find('\n') != std::string::npos || u.find('\r') != std::string::npos)
		{
			error_out = "Login must be at least 3 characters";
			return false;
		}
		if (p.size() < 4)
		{
			error_out = "Password must be at least 4 characters";
			return false;
		}
		if (std::strcmp(password, repeat_password) != 0)
		{
			error_out = "Passwords do not match";
			return false;
		}

		const std::filesystem::path path = accounts_path();
		{
			std::ifstream in(path);
			std::string line;
			while (std::getline(in, line))
			{
				size_t tab = line.find('\t');
				if (tab == std::string::npos)
					continue;
				if (iequals(line.substr(0, tab), u))
				{
					error_out = "Account already exists";
					return false;
				}
			}
		}

		std::string sealed;
		if (!detail::seal(password, sealed))
		{
			error_out = "Could not secure account locally";
			return false;
		}

		std::error_code ec;
		std::filesystem::create_directories(path.parent_path(), ec);
		if (ec)
		{
			error_out = "Could not access local profile";
			return false;
		}

		std::ofstream out(path, std::ios::app);
		if (!out)
		{
			error_out = "Could not save account";
			return false;
		}
		out << u << '\t' << sealed << '\n';
		return true;
	}

	inline bool verify_account(const char* login, const char* password, const std::string& default_login, const std::string& default_password)
	{
		if (!login || !password || !login[0] || !password[0])
			return false;

		if (default_login == login && default_password == password)
			return true;

		std::ifstream in(accounts_path());
		if (!in)
			return false;

		std::string line;
		char stored_pw[256]{};
		while (std::getline(in, line))
		{
			size_t tab = line.find('\t');
			if (tab == std::string::npos)
				continue;
			if (!iequals(line.substr(0, tab), login))
				continue;
			std::string sealed = line.substr(tab + 1);
			if (detail::unseal(sealed, stored_pw, sizeof(stored_pw)))
			{
				bool match = (std::strcmp(stored_pw, password) == 0);
				SecureZeroMemory(stored_pw, sizeof(stored_pw));
				if (match)
					return true;
			}
		}
		return false;
	}

	inline void load_license(char* buf, size_t cap)
	{
		if (!buf || cap == 0)
			return;
		buf[0] = '\0';
		std::ifstream in(license_path());
		if (!in)
			return;
		std::string line;
		if (!std::getline(in, line) || line.empty())
			return;
		if (line.size() >= cap)
			line.resize(cap - 1);
		std::memcpy(buf, line.c_str(), line.size() + 1);
	}

	inline void save_license(const char* key)
	{
		if (!key || !key[0])
			return;
		const std::filesystem::path path = license_path();
		std::error_code ec;
		std::filesystem::create_directories(path.parent_path(), ec);
		if (ec)
			return;
		std::ofstream out(path, std::ios::trunc);
		if (out)
			out << key << '\n';
	}
}
