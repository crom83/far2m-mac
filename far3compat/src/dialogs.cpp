// FAR3 dialogs on top of far2m's: item arrays, the dialog procedure and
// DM_*/DN_* messages are translated in both directions.

#include "common.h"

namespace f3c {

F3C_TABLE(DIF);
F3C_TABLE(DM);
F3C_TABLE(DN);
F3C_TABLE(FDLG);
F3C_TABLE(LIF);
F3C_TABLE(LINFO);
F3C_TABLE(LIFIND);

namespace {

struct ListStore
{
	f2::FarList List{};
	std::vector<f2::FarListItem> Items;
};

struct Ctx
{
	FARWINDOWPROC Proc = nullptr;
	void *Param = nullptr;
	std::vector<f2::FarDialogItem> Items2;
	std::vector<intptr_t> UserData;
	std::vector<std::unique_ptr<ListStore>> Lists;
	// the f2 message being handled by the FAR3 proc, for DefDlgProc pass-through
	struct Cur { intptr_t Msg3; intptr_t P1; int Msg2; LONG_PTR P2; };
	std::vector<Cur> Stack;
};

std::mutex g_mtx;
std::map<HANDLE, Ctx *> g_dlgs;

Ctx *Find(HANDLE h)
{
	std::lock_guard<std::mutex> lk(g_mtx);
	auto it = g_dlgs.find(h);
	return it == g_dlgs.end() ? nullptr : it->second;
}

void ListItem3to2(const ::FarListItem &s, f2::FarListItem &d)
{
	d = f2::FarListItem{};
	d.Flags = (DWORD)MapFlags3to2(LIF_tbl, s.Flags) | (DWORD)(s.Flags & 0xffff);
	d.Text = s.Text;
}

ListStore *MakeList(const ::FarList *l)
{
	auto *ls = new ListStore;
	if (l) {
		ls->Items.resize(l->ItemsNumber);
		for (size_t i = 0; i < l->ItemsNumber; ++i) ListItem3to2(l->Items[i], ls->Items[i]);
	}
	ls->List.ItemsNumber = (int)ls->Items.size();
	ls->List.Items = ls->Items.empty() ? nullptr : ls->Items.data();
	return ls;
}

bool HasListParam(int type) { return type == DI_LISTBOX || type == DI_COMBOBOX; }

void Item3to2(const ::FarDialogItem &s, f2::FarDialogItem &d, std::vector<std::unique_ptr<ListStore>> &lists)
{
	d = f2::FarDialogItem{};
	d.Type = s.Type;
	d.X1 = (int)s.X1; d.Y1 = (int)s.Y1; d.X2 = (int)s.X2; d.Y2 = (int)s.Y2;
	d.Flags = (DWORD)MapFlags3to2(DIF_tbl, s.Flags);
	d.Focus = (s.Flags & DIF_FOCUS) ? 1 : 0;
	d.DefaultButton = (s.Flags & DIF_DEFAULTBUTTON) ? 1 : 0;
	if (HasListParam(s.Type)) {
		lists.emplace_back(MakeList(s.ListItems));
		d.ListItems = &lists.back()->List;
	} else if (s.Type == DI_USERCONTROL) {
		d.VBuf = (CHAR_INFO *)s.VBuf; // TODO: FAR_CHAR_INFO -> CHAR_INFO
	} else if ((s.Type == DI_EDIT || s.Type == DI_FIXEDIT) && (s.Flags & DIF_HISTORY) && s.History) {
		d.History = s.History;
	} else if (s.Type == DI_FIXEDIT && (s.Flags & DIF_MASKEDIT) && s.Mask) {
		d.Mask = s.Mask;
	} else {
		d.Selected = (int)s.Selected;
	}
	d.PtrData = s.Data;
	d.MaxLen = s.MaxLength;
}

void Item2to3(const f2::FarDialogItem &s, ::FarDialogItem &d)
{
	d = ::FarDialogItem{};
	d.Type = (FARDIALOGITEMTYPES)s.Type;
	d.X1 = s.X1; d.Y1 = s.Y1; d.X2 = s.X2; d.Y2 = s.Y2;
	d.Flags = MapFlags2to3(DIF_tbl, s.Flags);
	if (s.Focus) d.Flags |= DIF_FOCUS;
	if (s.DefaultButton) d.Flags |= DIF_DEFAULTBUTTON;
	if ((s.Type == DI_EDIT || s.Type == DI_FIXEDIT) && (s.Flags & f2::DIF_HISTORY))
		d.History = s.History;
	else if (s.Type == DI_FIXEDIT && (s.Flags & f2::DIF_MASKEDIT))
		d.Mask = s.Mask;
	else if (!HasListParam(s.Type) && s.Type != DI_USERCONTROL)
		d.Selected = s.Selected;
	d.Data = s.PtrData;
	d.MaxLength = s.MaxLen;
}

// Bump allocator that measures when the buffer is too small (as far2m/FAR3 do).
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

bool KeyToInputRecord(int key, INPUT_RECORD &rec)
{
	auto &fsf = G().F2FSF;
	wchar_t name[64];
	if (!fsf.FarKeyToName || !fsf.FarNameToInputRecord) return false;
	if (!fsf.FarKeyToName(key, name, ARRAYSIZE(name))) return false;
	return fsf.FarNameToInputRecord(name, &rec) != 0;
}

intptr_t Msg2to3(int msg)
{
	if (msg == f2::DN_CLOSE) return DN_CLOSE;
	if (msg >= f2::DM_USER) return msg;
	long long r = MapEnum2to3(DN_tbl, msg, -1);
	if (r < 0) r = MapEnum2to3(DM_tbl, msg, -1);
	return r;
}

// ---- the proxy dialog procedure ---------------------------------------------------

LONG_PTR WINAPI ProxyProc(HANDLE hDlg, int Msg, int Param1, LONG_PTR Param2)
{
	Ctx *c = Find(hDlg);
	if (!c || !c->Proc) return G().F2Info.DefDlgProc(hDlg, Msg, Param1, Param2);

	intptr_t m3 = Msg2to3(Msg);
	void *p2 = (void *)Param2;
	INPUT_RECORD rec{};
	::FarDialogItem item3{};

	switch (Msg) {
		case f2::DN_INITDIALOG:
			p2 = c->Param;
			break;
		case f2::DN_KEY:
			if (!KeyToInputRecord((int)Param2, rec)) return G().F2Info.DefDlgProc(hDlg, Msg, Param1, Param2);
			m3 = DN_CONTROLINPUT;
			p2 = &rec;
			break;
		case f2::DN_MOUSECLICK:
		case f2::DN_MOUSEEVENT:
			if (!Param2) break;
			rec.EventType = MOUSE_EVENT;
			rec.Event.MouseEvent = *(const MOUSE_EVENT_RECORD *)Param2;
			m3 = (Msg == f2::DN_MOUSECLICK) ? DN_CONTROLINPUT : DN_INPUT;
			p2 = &rec;
			break;
		case f2::DN_EDITCHANGE:
		case f2::DN_DRAWDLGITEM:
			if (Param2) {
				Item2to3(*(const f2::FarDialogItem *)Param2, item3);
				p2 = &item3;
			}
			break;
		case f2::DN_CTLCOLORDIALOG:
		case f2::DN_CTLCOLORDLGITEM:
		case f2::DN_CTLCOLORDLGLIST:
			// TODO: far2m packs colors into integers, FAR3 uses FarDialogItemColors
			return G().F2Info.DefDlgProc(hDlg, Msg, Param1, Param2);
		default:
			break;
	}
	if (m3 < 0) return G().F2Info.DefDlgProc(hDlg, Msg, Param1, Param2);

	c->Stack.push_back({m3, Param1, Msg, Param2});
	intptr_t r = c->Proc(hDlg, m3, Param1, p2);
	c->Stack.pop_back();
	return (LONG_PTR)r;
}

} // namespace

// ---- PluginStartupInfo dialog functions ----------------------------------------------

HANDLE WINAPI DialogInit(const UUID *, const UUID *Id, intptr_t X1, intptr_t Y1, intptr_t X2, intptr_t Y2,
	const wchar_t *HelpTopic, const ::FarDialogItem *Item, size_t ItemsNumber, intptr_t,
	FARDIALOGFLAGS Flags, FARWINDOWPROC DlgProc, void *Param)
{
	auto *c = new Ctx;
	c->Proc = DlgProc;
	c->Param = Param;
	c->Items2.resize(ItemsNumber);
	c->UserData.resize(ItemsNumber);
	for (size_t i = 0; i < ItemsNumber; ++i) {
		Item3to2(Item[i], c->Items2[i], c->Lists);
		c->UserData[i] = Item[i].UserData;
	}
	HANDLE h = G().F2Info.DialogInitV3(G().F2Info.ModuleNumber, Id, (int)X1, (int)Y1, (int)X2, (int)Y2,
		HelpTopic, c->Items2.data(), (unsigned)ItemsNumber, 0, (DWORD)MapFlags3to2(FDLG_tbl, Flags),
		ProxyProc, (LONG_PTR)c);
	if (!h || h == INVALID_HANDLE_VALUE) {
		delete c;
		return INVALID_HANDLE_VALUE;
	}
	std::lock_guard<std::mutex> lk(g_mtx);
	g_dlgs[h] = c;
	return h;
}

intptr_t WINAPI DialogRun(HANDLE hDlg)
{
	return G().F2Info.DialogRun(hDlg);
}

void WINAPI DialogFree(HANDLE hDlg)
{
	G().F2Info.DialogFree(hDlg);
	Ctx *c = nullptr;
	{
		std::lock_guard<std::mutex> lk(g_mtx);
		auto it = g_dlgs.find(hDlg);
		if (it != g_dlgs.end()) { c = it->second; g_dlgs.erase(it); }
	}
	delete c;
}

intptr_t WINAPI DefDlgProc(HANDLE hDlg, intptr_t Msg, intptr_t Param1, void *Param2)
{
	Ctx *c = Find(hDlg);
	if (c && !c->Stack.empty() && c->Stack.back().Msg3 == Msg && c->Stack.back().P1 == Param1) {
		const auto &cur = c->Stack.back();
		return G().F2Info.DefDlgProc(hDlg, cur.Msg2, (int)Param1, cur.P2);
	}
	// A message the plugin made up itself: treat it like SendDlgMessage's mapping.
	int m2 = (Msg >= DM_USER) ? (int)Msg : (int)MapEnum3to2(DN_tbl, Msg, MapEnum3to2(DM_tbl, Msg, -1));
	if (m2 < 0) return 0;
	return G().F2Info.DefDlgProc(hDlg, m2, (int)Param1, (LONG_PTR)Param2);
}

intptr_t WINAPI SendDlgMessage(HANDLE hDlg, intptr_t Msg, intptr_t Param1, void *Param2)
{
	auto &fi = G().F2Info;
	Ctx *c = Find(hDlg);
	auto send = [&](int m, LONG_PTR p2) { return (intptr_t)fi.SendDlgMessage(hDlg, m, (int)Param1, p2); };

	if (Msg >= DM_USER) return send((int)Msg, (LONG_PTR)Param2);

	switch (Msg) {
		case DM_GETDLGDATA:
			return c ? (intptr_t)c->Param : 0;
		case DM_SETDLGDATA: {
			if (!c) return 0;
			void *old = c->Param;
			c->Param = Param2;
			return (intptr_t)old;
		}
		case DM_GETITEMDATA:
			return (c && Param1 >= 0 && (size_t)Param1 < c->UserData.size()) ? c->UserData[Param1] : 0;
		case DM_SETITEMDATA: {
			if (!c || Param1 < 0 || (size_t)Param1 >= c->UserData.size()) return 0;
			intptr_t old = c->UserData[Param1];
			c->UserData[Param1] = (intptr_t)Param2;
			return old;
		}

		case DM_GETDLGITEM: {
			int need = (int)send(f2::DM_GETDLGITEM, 0);
			if (need <= 0) return 0;
			std::vector<char> buf(need);
			send(f2::DM_GETDLGITEM, (LONG_PTR)buf.data());
			const auto &i2 = *(const f2::FarDialogItem *)buf.data();
			auto *gdi = (::FarGetDialogItem *)Param2;
			Sizer sz(gdi ? gdi->Item : nullptr, gdi ? gdi->Size : 0);
			auto *out = (::FarDialogItem *)sz.Alloc(sizeof(::FarDialogItem));
			::FarDialogItem tmp;
			Item2to3(i2, tmp);
			tmp.Data = sz.Str(i2.PtrData ? i2.PtrData : L"");
			tmp.History = sz.Str(tmp.History);
			tmp.Mask = sz.Str(tmp.Mask);
			if (HasListParam(i2.Type) && i2.ListItems) {
				const auto *l2 = i2.ListItems;
				auto *l3 = (::FarList *)sz.Alloc(sizeof(::FarList));
				auto *items = (::FarListItem *)sz.Alloc(sizeof(::FarListItem) * (l2->ItemsNumber > 0 ? l2->ItemsNumber : 0));
				for (int i = 0; i < l2->ItemsNumber; ++i) {
					const wchar_t *t = sz.Str(l2->Items[i].Text);
					if (items) {
						items[i] = ::FarListItem{};
						items[i].Flags = MapFlags2to3(LIF_tbl, l2->Items[i].Flags) | (l2->Items[i].Flags & 0xffff);
						items[i].Text = t;
					}
				}
				if (l3) {
					l3->StructSize = sizeof(*l3);
					l3->ItemsNumber = l2->ItemsNumber;
					l3->Items = items;
				}
				tmp.ListItems = l3;
			}
			if (c && Param1 >= 0 && (size_t)Param1 < c->UserData.size()) tmp.UserData = c->UserData[Param1];
			if (out) *out = tmp;
			return (intptr_t)sz.used;
		}

		case DM_SETDLGITEM: {
			auto *i3 = (const ::FarDialogItem *)Param2;
			if (!i3) return FALSE;
			std::vector<std::unique_ptr<ListStore>> lists;
			f2::FarDialogItem i2;
			Item3to2(*i3, i2, lists);
			if (c && Param1 >= 0 && (size_t)Param1 < c->UserData.size()) c->UserData[Param1] = i3->UserData;
			return send(f2::DM_SETDLGITEM, (LONG_PTR)&i2);
		}

		case DM_GETTEXT:
		case DM_SETTEXT: {
			auto *d3 = (::FarDialogItemData *)Param2;
			if (!d3) return send(Msg == DM_GETTEXT ? f2::DM_GETTEXT : f2::DM_SETTEXT, 0);
			f2::FarDialogItemData d2{d3->PtrLength, d3->PtrData};
			intptr_t r = send(Msg == DM_GETTEXT ? f2::DM_GETTEXT : f2::DM_SETTEXT, (LONG_PTR)&d2);
			d3->PtrLength = d2.PtrLength;
			return r;
		}

		case DM_KEY: {
			const auto *recs = (const INPUT_RECORD *)Param2;
			std::vector<int> keys;
			for (intptr_t i = 0; recs && i < Param1; ++i) keys.push_back(InputRecordToF2Key(recs[i]));
			return (intptr_t)fi.SendDlgMessage(hDlg, f2::DM_KEY, (int)keys.size(), (LONG_PTR)keys.data());
		}

		case DM_LISTADD:
		case DM_LISTSET: {
			std::unique_ptr<ListStore> ls(MakeList((const ::FarList *)Param2));
			return send(Msg == DM_LISTADD ? f2::DM_LISTADD : f2::DM_LISTSET, (LONG_PTR)&ls->List);
		}

		case DM_LISTGETITEM: {
			auto *g3 = (::FarListGetItem *)Param2;
			if (!g3) return FALSE;
			f2::FarListGetItem g2{};
			g2.ItemIndex = (int)g3->ItemIndex;
			intptr_t r = send(f2::DM_LISTGETITEM, (LONG_PTR)&g2);
			g3->Item = ::FarListItem{};
			g3->Item.Flags = MapFlags2to3(LIF_tbl, g2.Item.Flags) | (g2.Item.Flags & 0xffff);
			g3->Item.Text = g2.Item.Text;
			return r;
		}

		case DM_LISTUPDATE:
		case DM_LISTINSERT: {
			auto *u3 = (const ::FarListUpdate *)Param2; // same layout as FarListInsert
			if (!u3) return FALSE;
			f2::FarListUpdate u2{};
			u2.Index = (int)u3->Index;
			ListItem3to2(u3->Item, u2.Item);
			return send(Msg == DM_LISTUPDATE ? f2::DM_LISTUPDATE : f2::DM_LISTINSERT, (LONG_PTR)&u2);
		}

		case DM_LISTDELETE: {
			auto *d3 = (const ::FarListDelete *)Param2;
			if (!d3) return send(f2::DM_LISTDELETE, 0);
			f2::FarListDelete d2{(int)d3->StartIndex, (int)d3->Count};
			return send(f2::DM_LISTDELETE, (LONG_PTR)&d2);
		}

		case DM_LISTGETCURPOS:
		case DM_LISTSETCURPOS: {
			auto *p3 = (::FarListPos *)Param2;
			f2::FarListPos p2{};
			if (p3) { p2.SelectPos = (int)p3->SelectPos; p2.TopPos = (int)p3->TopPos; }
			intptr_t r = send(Msg == DM_LISTGETCURPOS ? f2::DM_LISTGETCURPOS : f2::DM_LISTSETCURPOS,
				p3 ? (LONG_PTR)&p2 : 0);
			if (p3) { p3->SelectPos = p2.SelectPos; p3->TopPos = p2.TopPos; }
			return r;
		}

		case DM_LISTINFO: {
			auto *i3 = (::FarListInfo *)Param2;
			if (!i3) return FALSE;
			f2::FarListInfo i2{};
			intptr_t r = send(f2::DM_LISTINFO, (LONG_PTR)&i2);
			i3->Flags = MapFlags2to3(LINFO_tbl, i2.Flags);
			i3->ItemsNumber = i2.ItemsNumber;
			i3->SelectPos = i2.SelectPos;
			i3->TopPos = i2.TopPos;
			i3->MaxHeight = i2.MaxHeight;
			i3->MaxLength = i2.MaxLength;
			return r;
		}

		case DM_LISTFINDSTRING: {
			auto *f3 = (const ::FarListFind *)Param2;
			if (!f3) return -1;
			f2::FarListFind f2l{};
			f2l.StartIndex = (int)f3->StartIndex;
			f2l.Pattern = f3->Pattern;
			f2l.Flags = (DWORD)MapFlags3to2(LIFIND_tbl, f3->Flags);
			return send(f2::DM_LISTFINDSTRING, (LONG_PTR)&f2l);
		}

		case DM_LISTSETTITLES:
		case DM_LISTGETTITLES: {
			auto *t3 = (::FarListTitles *)Param2;
			if (!t3) return FALSE;
			f2::FarListTitles t2{(int)t3->TitleSize, t3->Title, (int)t3->BottomSize, t3->Bottom};
			intptr_t r = send(Msg == DM_LISTSETTITLES ? f2::DM_LISTSETTITLES : f2::DM_LISTGETTITLES, (LONG_PTR)&t2);
			t3->TitleSize = t2.TitleLen;
			t3->BottomSize = t2.BottomLen;
			return r;
		}

		case DM_LISTSETDATA: {
			auto *d3 = (const ::FarListItemData *)Param2;
			if (!d3) return 0;
			f2::FarListItemData d2{};
			d2.Index = (int)d3->Index;
			d2.DataSize = (int)d3->DataSize;
			d2.Data = d3->Data;
			return send(f2::DM_LISTSETDATA, (LONG_PTR)&d2);
		}

		case DM_SETINPUTNOTIFY:
			return TRUE;

		case DM_GETDIALOGINFO:
		case DM_GETEDITPOSITION:
		case DM_SETEDITPOSITION:
		case DM_GETSELECTION:
		case DM_SETSELECTION:
			Unsupported("SendDlgMessage", Msg); // TODO: struct conversions
			return 0;

		default: {
			long long m2 = MapEnum3to2(DM_tbl, Msg, -1);
			if (m2 < 0) {
				Unsupported("SendDlgMessage", Msg);
				return 0;
			}
			// integer / string / SMALL_RECT / COORD parameters: same in both
			return send((int)m2, (LONG_PTR)Param2);
		}
	}
}

} // namespace f3c
