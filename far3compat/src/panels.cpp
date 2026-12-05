// FAR3 PanelControl on top of far2m's Control.

#include "common.h"

namespace f3c {

F3C_TABLE(FCTL);
F3C_TABLE(PFLAGS);
F3C_TABLE(SM);

static HANDLE PanelHandle3to2(HANDLE h)
{
	if (h == PANEL_ACTIVE) return F2_PANEL_ACTIVE;
	if (h == PANEL_PASSIVE) return F2_PANEL_PASSIVE;
	return h;
}

static int Ctl(HANDLE h, int cmd, int p1, LONG_PTR p2)
{
	return G().F2Info.Control(PanelHandle3to2(h), cmd, p1, p2);
}

// Bump allocator over a caller's buffer, measuring when it is too small.
struct Sizer
{
	char *buf;
	size_t cap, used = 0;
	Sizer(void *b, size_t c) : buf((char *)b), cap(b ? c : 0) {}
	void *Alloc(size_t n, size_t align = alignof(void *))
	{
		used = (used + align - 1) & ~(align - 1);
		void *p = (used + n <= cap) ? buf + used : nullptr;
		used += n;
		return p;
	}
	const wchar_t *Str(const wchar_t *s)
	{
		if (!s) return nullptr;
		size_t n = (wcslen(s) + 1) * sizeof(wchar_t);
		auto *p = (wchar_t *)Alloc(n, alignof(wchar_t));
		if (p) memcpy(p, s, n);
		return p;
	}
};

// far2m item (with its strings) -> FAR3 FarGetPluginPanelItem buffer. Returns the size needed.
static size_t PutItem(const f2::PluginPanelItem &src, ::FarGetPluginPanelItem *gpi)
{
	Sizer sz(gpi ? gpi->Item : nullptr, gpi ? gpi->Size : 0);
	auto *it = (::PluginPanelItem *)sz.Alloc(sizeof(::PluginPanelItem));
	::PluginPanelItem tmp;
	PanelItem2to3(src, tmp);
	const wchar_t *name = sz.Str(src.FindData.lpwszFileName);
	const wchar_t *descr = sz.Str(src.Description);
	const wchar_t *owner = sz.Str(src.Owner);
	const wchar_t **cols = nullptr;
	if (src.CustomColumnNumber > 0 && src.CustomColumnData) {
		cols = (const wchar_t **)sz.Alloc(sizeof(wchar_t *) * src.CustomColumnNumber);
		for (int i = 0; i < src.CustomColumnNumber; ++i) {
			const wchar_t *c = sz.Str(src.CustomColumnData[i]);
			if (cols) cols[i] = c;
		}
	}
	if (it) {
		*it = tmp;
		it->FileName = name;
		it->AlternateFileName = name;
		it->Description = descr;
		it->Owner = owner;
		it->CustomColumnData = cols;
		it->CustomColumnNumber = cols ? src.CustomColumnNumber : 0;
	}
	return sz.used;
}

static intptr_t GetItem(HANDLE h, int cmd, intptr_t index, ::FarGetPluginPanelItem *gpi)
{
	int need = Ctl(h, cmd, (int)index, 0);
	if (need <= 0) return 0;
	std::vector<char> buf(need);
	if (Ctl(h, cmd, (int)index, (LONG_PTR)buf.data()) <= 0) return 0;
	return (intptr_t)PutItem(*(f2::PluginPanelItem *)buf.data(), gpi);
}

intptr_t WINAPI PanelControl(HANDLE hPanel, enum FILE_CONTROL_COMMANDS Command, intptr_t Param1, void *Param2)
{
	const int cmd = (int)MapEnum3to2(FCTL_tbl, Command, -1);

	switch (Command) {
		case FCTL_CLOSEPANEL:
			return Ctl(hPanel, f2::FCTL_CLOSEPLUGIN, 0, (LONG_PTR)Param2);

		case FCTL_GETPANELINFO: {
			auto *pi = (::PanelInfo *)Param2;
			if (!pi) return FALSE;
			f2::PanelInfo i2{};
			if (!Ctl(hPanel, f2::FCTL_GETPANELINFO, 0, (LONG_PTR)&i2)) return FALSE;
			pi->PluginHandle = i2.PluginHandle;
			pi->OwnerGuid = (i2.Plugin && i2.OwnerID == G().SysID) ? G().PluginGuid : UUID{};
			pi->Flags = MapFlags2to3(PFLAGS_tbl, i2.Flags);
			if (i2.Plugin) pi->Flags |= PFLAGS_PLUGIN;
			if (i2.Visible) pi->Flags |= PFLAGS_VISIBLE;
			if (i2.Focus) pi->Flags |= PFLAGS_FOCUS;
			pi->ItemsNumber = i2.ItemsNumber;
			pi->SelectedItemsNumber = i2.SelectedItemsNumber;
			pi->PanelRect = i2.PanelRect;
			pi->CurrentItem = i2.CurrentItem;
			pi->TopPanelItem = i2.TopPanelItem;
			pi->ViewMode = i2.ViewMode;
			pi->PanelType = (PANELINFOTYPE)i2.PanelType;
			pi->SortMode = (OPENPANELINFO_SORTMODES)MapEnum2to3(SM_tbl, i2.SortMode, SM_DEFAULT);
			return TRUE;
		}

		case FCTL_REDRAWPANEL: {
			auto *r3 = (::PanelRedrawInfo *)Param2;
			if (!r3) return Ctl(hPanel, f2::FCTL_REDRAWPANEL, 0, 0);
			f2::PanelRedrawInfo r2{(int)r3->CurrentItem, (int)r3->TopPanelItem};
			return Ctl(hPanel, f2::FCTL_REDRAWPANEL, 0, (LONG_PTR)&r2);
		}

		case FCTL_GETPANELITEM:
			return GetItem(hPanel, f2::FCTL_GETPANELITEM, Param1, (::FarGetPluginPanelItem *)Param2);
		case FCTL_GETSELECTEDPANELITEM:
			return GetItem(hPanel, f2::FCTL_GETSELECTEDPANELITEM, Param1, (::FarGetPluginPanelItem *)Param2);
		case FCTL_GETCURRENTPANELITEM: {
			f2::PanelInfo i2{};
			if (!Ctl(hPanel, f2::FCTL_GETPANELINFO, 0, (LONG_PTR)&i2)) return 0;
			return GetItem(hPanel, f2::FCTL_GETPANELITEM, i2.CurrentItem, (::FarGetPluginPanelItem *)Param2);
		}

		case FCTL_GETPANELDIRECTORY: {
			int need = Ctl(hPanel, f2::FCTL_GETPANELDIR_V2, 0, 0);
			if (need <= 0) return 0;
			std::vector<char> buf(need);
			Ctl(hPanel, f2::FCTL_GETPANELDIR_V2, 0, (LONG_PTR)buf.data());
			const auto &d2 = *(f2::FarPanelDirectory *)buf.data();
			auto *d3 = (::FarPanelDirectory *)Param2;
			Sizer sz(d3, d3 ? (size_t)Param1 : 0);
			auto *out = (::FarPanelDirectory *)sz.Alloc(sizeof(::FarPanelDirectory));
			const wchar_t *name = sz.Str(d2.Name ? d2.Name : L"");
			const wchar_t *param = sz.Str(d2.Param ? d2.Param : L"");
			const wchar_t *file = sz.Str(d2.File ? d2.File : L"");
			if (out) {
				out->StructSize = sizeof(*out);
				out->Name = name;
				out->Param = param;
				out->File = file;
				out->PluginId = (d2.PluginId && d2.PluginId == G().SysID) ? G().PluginGuid : UUID{};
			}
			return (intptr_t)sz.used;
		}

		case FCTL_SETPANELDIRECTORY: {
			auto *d3 = (const ::FarPanelDirectory *)Param2;
			if (!d3) return FALSE;
			const UUID zero{};
			if (!memcmp(&d3->PluginId, &zero, sizeof(zero)))
				return Ctl(hPanel, f2::FCTL_SETPANELDIR, 0, (LONG_PTR)d3->Name);
			f2::FarPanelDirectory d2{};
			d2.StructSize = sizeof(d2);
			d2.Name = d3->Name;
			d2.Param = d3->Param;
			d2.File = d3->File;
			d2.PluginId = SysIDFromGuid(d3->PluginId);
			return Ctl(hPanel, f2::FCTL_SETPANELDIR_V2, 0, (LONG_PTR)&d2);
		}

		case FCTL_GETCMDLINEPOS: {
			int pos = 0;
			int r = Ctl(hPanel, f2::FCTL_GETCMDLINEPOS, 0, (LONG_PTR)&pos);
			if (Param2) *(intptr_t *)Param2 = pos;
			return r;
		}

		case FCTL_GETCMDLINESELECTION:
		case FCTL_SETCMDLINESELECTION: {
			auto *s3 = (::CmdLineSelect *)Param2;
			if (!s3) return FALSE;
			f2::CmdLineSelect s2{(int)s3->SelStart, (int)s3->SelEnd};
			int r = Ctl(hPanel, cmd, 0, (LONG_PTR)&s2);
			s3->SelStart = s2.SelStart;
			s3->SelEnd = s2.SelEnd;
			return r;
		}

		case FCTL_SETSORTMODE:
			return Ctl(hPanel, cmd, (int)MapEnum3to2(SM_tbl, Param1, 0), (LONG_PTR)Param2);

		default:
			if (cmd < 0) {
				Unsupported("PanelControl", Command);
				return 0;
			}
			// Commands whose parameters are plain integers / strings / buffers.
			return Ctl(hPanel, cmd, (int)Param1, (LONG_PTR)Param2);
	}
}

} // namespace f3c
