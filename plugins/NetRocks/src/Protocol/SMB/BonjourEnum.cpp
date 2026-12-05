#include "BonjourEnum.h"
#include <dns_sd.h>
#include <sys/select.h>
#include <sys/time.h>
#include <vector>
#include <utils.h>

namespace {

struct Found
{
	std::string name, regtype, domain;
	uint32_t iface;
};

long long NowMs()
{
	struct timeval tv;
	gettimeofday(&tv, nullptr);
	return (long long)tv.tv_sec * 1000 + tv.tv_usec / 1000;
}

// Process replies of `ref` until `deadline_ms` or until `done` becomes true.
void Pump(DNSServiceRef ref, long long deadline_ms, const bool *done = nullptr)
{
	const int fd = DNSServiceRefSockFD(ref);
	while (fd >= 0 && !(done && *done)) {
		const long long left = deadline_ms - NowMs();
		if (left <= 0)
			break;
		fd_set fds;
		FD_ZERO(&fds);
		FD_SET(fd, &fds);
		struct timeval tv = {(time_t)(left / 1000), (suseconds_t)((left % 1000) * 1000)};
		if (select(fd + 1, &fds, nullptr, nullptr, &tv) <= 0)
			break;
		if (DNSServiceProcessResult(ref) != kDNSServiceErr_NoError)
			break;
	}
}

void DNSSD_API OnBrowse(DNSServiceRef, DNSServiceFlags flags, uint32_t iface, DNSServiceErrorType err,
	const char *name, const char *regtype, const char *domain, void *ctx)
{
	if (err == kDNSServiceErr_NoError && (flags & kDNSServiceFlagsAdd))
		static_cast<std::vector<Found> *>(ctx)->push_back({name, regtype, domain, iface});
}

struct ResolveCtx
{
	std::string host;
	bool done = false;
};

void DNSSD_API OnResolve(DNSServiceRef, DNSServiceFlags, uint32_t, DNSServiceErrorType err,
	const char *, const char *hosttarget, uint16_t, uint16_t, const unsigned char *, void *ctx)
{
	auto *rc = static_cast<ResolveCtx *>(ctx);
	if (err == kDNSServiceErr_NoError && hosttarget) {
		rc->host = hosttarget;
		while (!rc->host.empty() && rc->host.back() == '.')
			rc->host.pop_back();
	}
	rc->done = true;
}

} // namespace

std::set<std::string> BonjourEnumSMBHosts(int timeout_ms)
{
	std::set<std::string> out;
	const long long deadline = NowMs() + timeout_ms;

	std::vector<Found> found;
	DNSServiceRef browse = nullptr;
	if (DNSServiceBrowse(&browse, 0, kDNSServiceInterfaceIndexAny, "_smb._tcp", "local.",
			OnBrowse, &found) != kDNSServiceErr_NoError) {
		fprintf(stderr, "BonjourEnumSMBHosts: DNSServiceBrowse failed\n");
		return out;
	}
	// Answers from the mDNS cache come at once, the rest within a second or so;
	// keep half of the time for resolving.
	Pump(browse, NowMs() + timeout_ms / 2);
	DNSServiceRefDeallocate(browse);

	std::set<std::string> seen;
	for (const auto &f : found) {
		if (!seen.insert(f.name).second)
			continue; // same server on several interfaces
		ResolveCtx rc;
		DNSServiceRef resolve = nullptr;
		if (DNSServiceResolve(&resolve, 0, f.iface, f.name.c_str(), f.regtype.c_str(), f.domain.c_str(),
				OnResolve, &rc) != kDNSServiceErr_NoError)
			continue;
		Pump(resolve, deadline, &rc.done);
		DNSServiceRefDeallocate(resolve);
		if (!rc.host.empty())
			out.insert(rc.host);
	}
	return out;
}
