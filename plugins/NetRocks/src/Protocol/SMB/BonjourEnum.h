#pragma once
// macOS: SMB servers announced via Bonjour (mDNS, _smb._tcp) - the way Finder
// finds them. Macs and most NASes are visible only this way.
#include <set>
#include <string>

// Host names ("name.local") of SMB servers found within timeout_ms.
std::set<std::string> BonjourEnumSMBHosts(int timeout_ms);
