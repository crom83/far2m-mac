#pragma once
// macOS: SMB passwords in the login keychain, shared with Finder.
// Finder keeps them as internet passwords of protocol "smb " with server
// "<name>._smb._tcp.local" for Bonjour hosts; both forms are looked up.
#include <string>

// account: in - login to look for (empty: any), out - login found
bool KeychainFindSMBPassword(const std::string &host, std::string &account, std::string &password);
void KeychainSaveSMBPassword(const std::string &host, const std::string &account, const std::string &password);
