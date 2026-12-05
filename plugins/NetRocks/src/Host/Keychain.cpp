#include "Keychain.h"
#include <Security/Security.h>
#include <stdio.h>
#include <strings.h>
#include <vector>

namespace {

struct CFRef
{
	CFTypeRef ref;
	CFRef(CFTypeRef r = nullptr) : ref(r) {}
	~CFRef() { if (ref) CFRelease(ref); }
	CFRef(const CFRef &) = delete;
	CFRef &operator=(const CFRef &) = delete;
};

CFStringRef NewCFString(const std::string &s)
{
	return CFStringCreateWithBytes(nullptr, (const UInt8 *)s.data(), (CFIndex)s.size(), kCFStringEncodingUTF8, false);
}

std::string FromCFString(CFStringRef s)
{
	if (!s)
		return std::string();
	const CFIndex len = CFStringGetMaximumSizeForEncoding(CFStringGetLength(s), kCFStringEncodingUTF8) + 1;
	std::vector<char> buf(len);
	if (!CFStringGetCString(s, buf.data(), len, kCFStringEncodingUTF8))
		return std::string();
	return buf.data();
}

std::string ServerOnly(const std::string &host)
{
	return host.substr(0, host.find('/')); // "server/share" -> "server"
}

// "name.local" -> "name._smb._tcp.local", as Finder stores Bonjour servers
std::string BonjourServer(const std::string &server)
{
	const std::string local = ".local";
	if (server.size() > local.size()
	 && strcasecmp(server.c_str() + server.size() - local.size(), local.c_str()) == 0) {
		return server.substr(0, server.size() - local.size()) + "._smb._tcp.local";
	}
	return std::string();
}

CFMutableDictionaryRef NewQuery(const std::string &server, const std::string &account)
{
	CFMutableDictionaryRef q = CFDictionaryCreateMutable(nullptr, 0,
		&kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
	CFDictionarySetValue(q, kSecClass, kSecClassInternetPassword);
	CFDictionarySetValue(q, kSecAttrProtocol, kSecAttrProtocolSMB);
	CFRef cf_server(NewCFString(server));
	CFDictionarySetValue(q, kSecAttrServer, cf_server.ref);
	if (!account.empty()) {
		CFRef cf_account(NewCFString(account));
		CFDictionarySetValue(q, kSecAttrAccount, cf_account.ref);
	}
	return q;
}

bool Find(const std::string &server, std::string &account, std::string &password)
{
	CFRef q(NewQuery(server, account));
	auto *dict = (CFMutableDictionaryRef)q.ref;
	CFDictionarySetValue(dict, kSecReturnAttributes, kCFBooleanTrue);
	CFDictionarySetValue(dict, kSecReturnData, kCFBooleanTrue);
	CFDictionarySetValue(dict, kSecMatchLimit, kSecMatchLimitOne);

	CFTypeRef result = nullptr;
	const OSStatus status = SecItemCopyMatching(dict, &result);
	CFRef result_ref(result);
	if (status != errSecSuccess || !result || CFGetTypeID(result) != CFDictionaryGetTypeID()) {
		if (status != errSecItemNotFound)
			fprintf(stderr, "Keychain: lookup '%s' failed: %d\n", server.c_str(), (int)status);
		return false;
	}

	auto data = (CFDataRef)CFDictionaryGetValue((CFDictionaryRef)result, kSecValueData);
	if (!data || CFGetTypeID(data) != CFDataGetTypeID())
		return false;
	password.assign((const char *)CFDataGetBytePtr(data), (size_t)CFDataGetLength(data));

	auto acct = (CFStringRef)CFDictionaryGetValue((CFDictionaryRef)result, kSecAttrAccount);
	if (acct && CFGetTypeID(acct) == CFStringGetTypeID())
		account = FromCFString(acct);
	return true;
}

} // namespace

bool KeychainFindSMBPassword(const std::string &host, std::string &account, std::string &password)
{
	const std::string &server = ServerOnly(host);
	if (server.empty())
		return false;
	const std::string &bonjour = BonjourServer(server);
	return (!bonjour.empty() && Find(bonjour, account, password)) || Find(server, account, password);
}

void KeychainSaveSMBPassword(const std::string &host, const std::string &account, const std::string &password)
{
	std::string server = ServerOnly(host);
	if (server.empty() || account.empty())
		return;
	const std::string &bonjour = BonjourServer(server);
	if (!bonjour.empty())
		server = bonjour;

	CFRef data(CFDataCreate(nullptr, (const UInt8 *)password.data(), (CFIndex)password.size()));
	CFRef q(NewQuery(server, account));
	auto *dict = (CFMutableDictionaryRef)q.ref;

	CFRef update(CFDictionaryCreateMutable(nullptr, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks));
	CFDictionarySetValue((CFMutableDictionaryRef)update.ref, kSecValueData, data.ref);
	OSStatus status = SecItemUpdate(dict, (CFDictionaryRef)update.ref);
	if (status == errSecItemNotFound) {
		CFDictionarySetValue(dict, kSecValueData, data.ref);
		CFRef label(NewCFString(server.substr(0, server.find('.'))));
		CFDictionarySetValue(dict, kSecAttrLabel, label.ref);
		status = SecItemAdd(dict, nullptr);
	}
	if (status != errSecSuccess)
		fprintf(stderr, "Keychain: save '%s' failed: %d\n", server.c_str(), (int)status);
}
