// FAR3 SettingsControl: far2m has no settings API, so each FAR3 plugin gets
// an ini file of its own: <far config>/plugins/far3/<plugin GUID>.ini.
// The FAR3 key tree maps onto ini sections "settings", "settings/<sub>"...
// Values keep their FAR3 type in a prefix: "q:<number>", "s:<text>", "d:<hex>".

#include "common.h"
#include <KeyFileHelper.h>
#include <utils.h>
#include <set>

namespace f3c {

namespace {

const char *ROOT = "settings";

std::string Narrow(const wchar_t *s) { return s ? StrWide2MB(s) : std::string(); }
std::wstring Wide(const std::string &s) { return StrMB2Wide(s); }

std::string GuidStr(const UUID &g)
{
	char buf[40];
	snprintf(buf, sizeof(buf), "%08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X",
		(unsigned)g.Data1, g.Data2, g.Data3, g.Data4[0], g.Data4[1], g.Data4[2], g.Data4[3],
		g.Data4[4], g.Data4[5], g.Data4[6], g.Data4[7]);
	return buf;
}

struct Settings
{
	std::unique_ptr<KeyFileHelper> kf;
	std::vector<std::string> roots{ROOT};          // root id -> section
	std::set<std::string> created;                 // sections made in this session
	StringPool pool;                               // strings handed out by SCTL_GET/ENUM
	std::vector<std::vector<::FarSettingsName>> enums;
	std::vector<std::vector<unsigned char>> blobs;

	const std::string *Section(size_t root) const { return root < roots.size() ? &roots[root] : nullptr; }
	bool Exists(const std::string &sec) const
	{
		return created.count(sec) || kf->HasSection(sec) || !kf->EnumSectionsAt(sec).empty();
	}
	size_t AddRoot(const std::string &sec)
	{
		roots.push_back(sec);
		return roots.size() - 1;
	}
};

std::string Hex(const void *p, size_t n)
{
	static const char d[] = "0123456789abcdef";
	std::string s;
	for (size_t i = 0; i < n; ++i) {
		unsigned char c = ((const unsigned char *)p)[i];
		s += d[c >> 4];
		s += d[c & 15];
	}
	return s;
}

std::vector<unsigned char> Unhex(const std::string &s, size_t from)
{
	auto v = [](char c) { return c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10; };
	std::vector<unsigned char> out;
	for (size_t i = from; i + 1 < s.size(); i += 2) out.push_back((unsigned char)(v(s[i]) << 4 | v(s[i + 1])));
	return out;
}

FARSETTINGSTYPES TypeOf(const std::string &raw)
{
	if (raw.size() >= 2 && raw[1] == ':') {
		if (raw[0] == 'q') return FST_QWORD;
		if (raw[0] == 's') return FST_STRING;
		if (raw[0] == 'd') return FST_DATA;
	}
	return FST_STRING;
}

} // namespace

intptr_t WINAPI SettingsControl(HANDLE hHandle, enum FAR_SETTINGS_CONTROL_COMMANDS Command, intptr_t Param1, void *Param2)
{
	auto *s = (Settings *)hHandle;

	switch (Command) {
		case SCTL_CREATE: {
			auto *sc = (::FarSettingsCreate *)Param2;
			if (!sc) return FALSE;
			if (memcmp(&sc->Guid, &G().PluginGuid, sizeof(UUID))) {
				Unsupported("SettingsControl for a foreign GUID");
				return FALSE;
			}
			(void)Param1; // PSL_ROAMING / PSL_LOCAL: one file on macOS
			auto *n = new Settings;
			n->kf.reset(new KeyFileHelper(InMyConfig(("plugins/far3/" + GuidStr(sc->Guid) + ".ini").c_str())));
			sc->Handle = n;
			return TRUE;
		}

		case SCTL_FREE:
			if (s) {
				s->kf->Save();
				delete s;
			}
			return TRUE;

		case SCTL_SET: {
			auto *it = (const ::FarSettingsItem *)Param2;
			const std::string *sec = s && it ? s->Section(it->Root) : nullptr;
			if (!sec || !it->Name) return FALSE;
			std::string val;
			switch (it->Type) {
				case FST_QWORD: val = "q:" + std::to_string(it->Number); break;
				case FST_STRING: val = "s:" + Narrow(it->String); break;
				case FST_DATA: val = "d:" + Hex(it->Data.Data, it->Data.Size); break;
				default: return FALSE;
			}
			s->kf->SetString(*sec, Narrow(it->Name), val);
			return TRUE;
		}

		case SCTL_GET: {
			auto *it = (::FarSettingsItem *)Param2;
			const std::string *sec = s && it ? s->Section(it->Root) : nullptr;
			if (!sec || !it->Name) return FALSE;
			const std::string key = Narrow(it->Name);
			if (!s->kf->HasKey(*sec, key)) return FALSE;
			const std::string raw = s->kf->GetString(*sec, key);
			if (TypeOf(raw) != it->Type) return FALSE;
			switch (it->Type) {
				case FST_QWORD: it->Number = strtoull(raw.c_str() + 2, nullptr, 10); break;
				case FST_STRING: it->String = s->pool.Add(Wide(raw.substr(2)).c_str()); break;
				case FST_DATA:
					s->blobs.push_back(Unhex(raw, 2));
					it->Data.Size = s->blobs.back().size();
					it->Data.Data = s->blobs.back().data();
					break;
				default: return FALSE;
			}
			return TRUE;
		}

		case SCTL_CREATESUBKEY:
		case SCTL_OPENSUBKEY: {
			auto *v = (const ::FarSettingsValue *)Param2;
			const std::string *sec = s && v ? s->Section(v->Root) : nullptr;
			if (!sec || !v->Value) return 0;
			std::string sub = *sec + "/" + Narrow(v->Value);
			if (Command == SCTL_OPENSUBKEY && !s->Exists(sub)) return 0;
			s->created.insert(sub);
			return (intptr_t)s->AddRoot(sub);
		}

		case SCTL_DELETE: {
			auto *v = (const ::FarSettingsValue *)Param2;
			const std::string *sec = s && v ? s->Section(v->Root) : nullptr;
			if (!sec) return FALSE;
			if (!v->Value) {
				s->kf->RemoveSectionsAt(*sec);
				s->kf->RemoveSection(*sec);
				return TRUE;
			}
			const std::string name = Narrow(v->Value);
			const std::string sub = *sec + "/" + name;
			if (s->Exists(sub)) {
				s->kf->RemoveSectionsAt(sub);
				s->kf->RemoveSection(sub);
				s->created.erase(sub);
			}
			s->kf->RemoveKey(*sec, name);
			return TRUE;
		}

		case SCTL_ENUM: {
			auto *e = (::FarSettingsEnum *)Param2;
			const std::string *sec = s && e ? s->Section(e->Root) : nullptr;
			if (!sec) return FALSE;
			std::vector<::FarSettingsName> names;
			const std::string prefix = *sec + "/";
			std::set<std::string> subs;
			for (const auto &child : s->kf->EnumSectionsAt(*sec, true)) {
				if (child.compare(0, prefix.size(), prefix)) continue;
				subs.insert(child.substr(prefix.size(), child.find('/', prefix.size()) - prefix.size()));
			}
			for (const auto &c : s->created)
				if (!c.compare(0, prefix.size(), prefix))
					subs.insert(c.substr(prefix.size(), c.find('/', prefix.size()) - prefix.size()));
			for (const auto &n : subs)
				names.push_back({s->pool.Add(Wide(n).c_str()), FST_SUBKEY});
			for (const auto &k : s->kf->EnumKeys(*sec))
				names.push_back({s->pool.Add(Wide(k).c_str()), TypeOf(s->kf->GetString(*sec, k))});
			s->enums.push_back(std::move(names));
			e->Count = s->enums.back().size();
			e->Items = s->enums.back().data();
			return TRUE;
		}

		default:
			Unsupported("SettingsControl", Command);
			return 0;
	}
}

} // namespace f3c
